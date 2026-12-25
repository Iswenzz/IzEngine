#include "Builder.hpp"

#include "Engine/Renderer/Scene/DrawScene.hpp"

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace IzEngine::GLTF
{
	using nlohmann::json;

	// A few bytes of text can name the same accessor any number of times, so the sum is limited, not the parts.
	constexpr uint64_t MostVertices = 1ull << 26;
	constexpr uint64_t MostTriangles = 1ull << 26;
	constexpr float CurveSteps = 30.0f;

	const Table& Builder::Numbers(int64_t accessor, int width)
	{
		auto it = Tables.find(accessor);
		if (it == Tables.end() || it->second.Width != width)
			it = Tables.insert_or_assign(accessor, File.Numbers(accessor, width)).first;
		return it->second;
	}

	static std::vector<uint32_t> ToTriangles(std::vector<uint32_t> corners, int64_t mode)
	{
		if (mode == 4)
		{
			corners.resize(corners.size() / 3 * 3);
			return corners;
		}
		std::vector<uint32_t> list;
		for (size_t i = 0; (mode == 5 || mode == 6) && i + 2 < corners.size(); i++)
		{
			const size_t odd = i & 1;
			if (mode == 5)
				list.insert(list.end(), { corners[i], corners[i + 1 + odd], corners[i + 2 - odd] });
			else
				list.insert(list.end(), { corners[i + 1], corners[i + 2], corners[0] });
		}
		return list;
	}

	static uint32_t PackColor(const vec4& linear)
	{
		uint32_t color = 0;
		for (int i = 0; i < 4; i++)
		{
			const float value = std::clamp(linear[i], 0.0f, 1.0f);
			color |= static_cast<uint32_t>((i < 3 ? std::pow(value, 1.0f / 2.2f) : value) * 255.0f + 0.5f) << (i * 8);
		}
		return color;
	}

	void Builder::AddPrimitive(Assets::Mesh& mesh, const json& primitive, std::span<const float> weights,
		const Placement& place)
	{
		const int64_t mode = Read::Whole(primitive, "mode", 4);
		if (mode < 4 || mode > 6)
			return File.Warn("Points and lines were left out");

		const json& attributes = Read::Object(primitive, "attributes");
		const int64_t positions = Read::Whole(attributes, "POSITION", -1);

		if (positions < 0)
			return;

		const Surface& surface = Material(Read::Whole(primitive, "material", -1));

		const size_t count = Numbers(positions, 3).Count;
		std::vector<uint32_t> corners;

		if (const int64_t accessor = Read::Whole(primitive, "indices", -1); accessor >= 0)
			corners = File.Indices(accessor);
		else
		{
			corners.resize(count);
			std::iota(corners.begin(), corners.end(), 0u);
		}
		for (const uint32_t corner : corners)
		{
			if (corner >= count)
				throw std::runtime_error(
					std::format("the glTF file is damaged: index {} of {} vertices", corner, count));
		}
		corners = ToTriangles(std::move(corners), mode);
		if (corners.empty())
			return;

		Triangles += corners.size() / 3;

		const auto column = [&](const std::string& name, int width) -> const Table*
		{
			const int64_t accessor = Read::Whole(attributes, name.c_str(), -1);
			if (accessor < 0)
				return nullptr;

			const Table& table = Numbers(accessor, width);
			if (table.Count < count)
				throw std::runtime_error("the glTF file is damaged: " + name + " is shorter than POSITION");
			return &table;
		};

		constexpr uint32_t None = UINT32_MAX;
		const bool flat = !attributes.contains("NORMAL");
		std::vector<uint32_t> rows;
		std::vector<uint32_t> numbers(flat ? 0 : count, None);
		std::vector<uint32_t> indices(corners.size());

		for (size_t i = 0; i < corners.size(); i++)
		{
			if (flat || numbers[corners[i]] == None)
			{
				if (!flat)
					numbers[corners[i]] = static_cast<uint32_t>(rows.size());

				indices[i] = static_cast<uint32_t>(rows.size());
				rows.push_back(corners[i]);
			}
			else
				indices[i] = numbers[corners[i]];
		}
		Vertices += rows.size();
		if (Vertices > MostVertices || Triangles > MostTriangles)
			throw std::runtime_error("the glTF file has more geometry than fits");

		std::vector<Assets::Vertex> vertices(rows.size());
		std::vector<vec3> normals(rows.size(), vec3(0.0f));
		const Table& at = *column("POSITION", 3);

		for (size_t i = 0; i < rows.size(); i++)
			vertices[i].Position = glm::make_vec3(at.Row(rows[i]));
		if (const Table* table = column("NORMAL", 3))
		{
			for (size_t i = 0; i < rows.size(); i++)
				normals[i] = glm::make_vec3(table->Row(rows[i]));
		}
		// Shape keys do not move in the engine; the shape they rest in is kept.
		const json& targets = Read::List(primitive, "targets");
		for (size_t t = 0; t < std::min(targets.size(), weights.size()); t++)
		{
			if (weights[t] == 0.0f)
				continue;

			for (const bool turn : { false, true })
			{
				const int64_t accessor = Read::Whole(targets[t], turn ? "NORMAL" : "POSITION", -1);
				if (accessor < 0)
					continue;

				const Table& table = Numbers(accessor, 3);
				if (table.Count < count)
					throw std::runtime_error("the glTF file is damaged: a shape key is shorter than its mesh");

				for (size_t i = 0; i < rows.size(); i++)
					(turn ? normals[i] : vertices[i].Position) += glm::make_vec3(table.Row(rows[i])) * weights[t];
			}
		}
		if (flat)
		{
			for (size_t i = 0; i + 2 < rows.size(); i += 3)
			{
				const vec3 normal = glm::cross(vertices[i + 1].Position - vertices[i].Position,
					vertices[i + 2].Position - vertices[i].Position);
				normals[i] = normals[i + 1] = normals[i + 2] = normal;
			}
		}
		const float s = std::sin(surface.Layout.Rotation);
		const float c = std::cos(surface.Layout.Rotation);

		for (const bool second : { false, true })
		{
			// The engine's second set is for baked light, which glTF has none of; the unused set is kept there.
			const int64_t set = second ? (surface.Layout.Set ? 0 : 1) : surface.Layout.Set;
			const Table* table = column(std::format("TEXCOORD_{}", set), 2);

			if (!table)
				continue;

			for (size_t i = 0; i < rows.size(); i++)
			{
				vec2 uv = glm::make_vec2(table->Row(rows[i]));
				if (second)
				{
					vertices[i].UV2 = uv;
					continue;
				}
				uv *= surface.Layout.Scale;
				vertices[i].UV = vec2(c * uv.x + s * uv.y, c * uv.y - s * uv.x) + surface.Layout.Offset;
			}
		}
		if (const int64_t accessor = Read::Whole(attributes, "COLOR_0", -1); accessor >= 0)
		{
			const int width = Read::Text(File.Item("accessors", accessor), "type") == "VEC3" ? 3 : 4;
			const Table* table = column("COLOR_0", width);

			for (size_t i = 0; i < rows.size(); i++)
			{
				const float* row = table->Row(rows[i]);
				vertices[i].Color = PackColor(vec4(row[0], row[1], row[2], width == 4 ? row[3] : 1.0f));
			}
		}
		const mat3 turned = glm::inverseTranspose(mat3(place.Matrix));
		for (size_t i = 0; i < rows.size(); i++)
		{
			vertices[i].Position = vec3(place.Matrix * vec4(vertices[i].Position, 1.0f));
			const vec3 normal = turned * normals[i];
			const float length = glm::length(normal);
			vertices[i].Normal = length > 1e-20f && std::isfinite(length) ? normal / length : vec3(0.0f, 1.0f, 0.0f);
		}
		if (glm::determinant(mat3(place.Matrix)) < 0.0f)
		{
			for (size_t i = 0; i + 2 < indices.size(); i += 3)
				std::swap(indices[i + 1], indices[i + 2]);
		}
		const auto first = static_cast<uint32_t>(mesh.Vertices.size());
		if (!place.Joints.empty())
		{
			mesh.Skin.resize(first + rows.size());
			std::vector<std::array<std::pair<float, uint16_t>, 8>> bindings(rows.size());
			for (int set = 0; set < 2; set++)
			{
				const Table* joints = column(std::format("JOINTS_{}", set), 4);
				const Table* pull = column(std::format("WEIGHTS_{}", set), 4);

				if (!joints || !pull)
					continue;

				for (size_t i = 0; i < rows.size(); i++)
				{
					for (int k = 0; k < 4; k++)
					{
						const float weight = pull->Row(rows[i])[k];
						const float joint = joints->Row(rows[i])[k];

						if (weight <= 0.0f)
							continue;
						if (joint < 0.0f || joint >= static_cast<float>(place.Joints.size()))
							throw std::runtime_error(
								std::format("the glTF file is damaged: joint {} of {}", joint, place.Joints.size()));

						bindings[i][static_cast<size_t>(set * 4 + k)] = { weight,
							static_cast<uint16_t>(place.Joints[static_cast<size_t>(joint)]) };
					}
				}
			}
			for (size_t i = 0; i < rows.size(); i++)
			{
				std::ranges::sort(bindings[i], std::greater<>());
				for (size_t k = 0; k < 4; k++)
				{
					mesh.Skin[first + i].Weights[k] = bindings[i][k].first;
					mesh.Skin[first + i].Nodes[k] = bindings[i][k].second;
				}
			}
		}
		Assets::SubMesh part;
		part.FirstIndex = static_cast<uint32_t>(mesh.Indices.size());
		part.IndexCount = static_cast<uint32_t>(indices.size());
		part.FirstVertex = first;
		part.VertexCount = static_cast<uint32_t>(vertices.size());
		part.Material = surface.Material;
		part.Node = place.Joints.empty() ? place.Node : -1;
		part.Skinned = !place.Joints.empty();
		mesh.Vertices.insert(mesh.Vertices.end(), vertices.begin(), vertices.end());

		for (const uint32_t index : indices)
			mesh.Indices.push_back(first + index);
		mesh.Parts.push_back(std::move(part));
	}

	void Builder::AddMesh(Assets::Mesh& mesh, int64_t index, const json& node, const Placement& place)
	{
		const json& item = File.Item("meshes", index);
		const json& given = node.contains("weights") ? Read::List(node, "weights") : Read::List(item, "weights");
		std::vector<float> weights;

		for (const json& weight : given)
			weights.push_back(weight.is_number() ? weight.get<float>() : 0.0f);

		for (const json& primitive : Read::List(item, "primitives"))
			AddPrimitive(mesh, primitive, weights, place);
		Tables.clear();
	}

	static void Rest(Assets::Mesh& mesh)
	{
		std::vector<Assets::Vertex> vertices;
		Render::Animator::Rest(mesh, vertices);
		if (mesh.Animations.empty())
		{
			mesh.Vertices = std::move(vertices);
			mesh.Skin.clear();
			mesh.Nodes.clear();

			for (Assets::SubMesh& part : mesh.Parts)
			{
				part.Node = -1;
				part.Skinned = false;
			}
			mesh.ComputeBounds();
			return;
		}
		mesh.Box = {};
		for (const Assets::Vertex& vertex : vertices)
			Assets::BoundsMath::Add(mesh.Box, vertex.Position);
	}

	void Builder::Finish(const Ref<Assets::Mesh>& mesh)
	{
		std::string error;
		if (!mesh->Skin.empty())
			mesh->Skin.resize(mesh->Vertices.size());

		mesh->Source = Request.Path;
		mesh->ComputeBounds();

		if (!mesh->Validate(error))
			throw std::runtime_error("the glTF file is damaged: " + error);
		if (!mesh->Skin.empty())
			Rest(*mesh);
		Scene.Library.Add(mesh);
	}

	std::string Builder::StaticMesh(int64_t index, const json& node)
	{
		const bool own = node.contains("weights");
		if (const auto it = Meshes.find(index); it != Meshes.end() && !own)
			return it->second;

		const Ref<Assets::Mesh> mesh = Assets::Mesh::Create();
		mesh->Name = Read::Text(File.Item("meshes", index), "name", std::format("Mesh {}", index));
		AddMesh(*mesh, index, node, {});

		if (!mesh->Parts.empty())
		{
			mesh->Id = Unique("mesh", mesh->Name, index);
			Finish(mesh);
		}
		if (!own)
			Meshes[index] = mesh->Id;
		return mesh->Id;
	}

	// Still means its entity already stands where its only top does.
	std::string Builder::RigMesh(const Rig& rig, bool still)
	{
		const Ref<Assets::Mesh> mesh = Assets::Mesh::Create();
		std::vector<int> numbers(Parents.size(), -1);
		std::vector<mat4> rest(rig.Nodes.size());
		std::vector<bool> bound(rig.Nodes.size(), false);

		if (rig.Nodes.size() > UINT16_MAX)
			throw std::runtime_error("the glTF file moves more nodes than fit");

		for (size_t i = 0; i < rig.Nodes.size(); i++)
		{
			const int node = rig.Nodes[i];
			numbers[node] = static_cast<int>(i);
			Assets::Node& made = mesh->Nodes.emplace_back();
			made.Name = Read::Text(File.Item("nodes", node), "name", std::format("Node {}", node));
			const bool top = std::ranges::find(rig.Tops, node) != rig.Tops.end();
			made.Parent = top ? -1 : numbers[Parents[node]];
			if (!top || !still)
				made.Bind = Poses[node];

			const World::Transform pose = { made.Bind.Position, made.Bind.Rotation, made.Bind.Scale };
			rest[i] = made.Parent >= 0 ? rest[made.Parent] * pose.Matrix() : pose.Matrix();
			made.Inverse = std::abs(glm::determinant(rest[i])) > 1e-20f ? glm::inverse(rest[i]) : mat4(1.0f);
		}
		std::map<int64_t, std::vector<int>> skins;
		for (const int node : rig.Nodes)
		{
			const json& item = File.Item("nodes", node);
			const int64_t skin = Read::Whole(item, "skin", -1);

			if (skin < 0 || !item.contains("mesh") || skins.contains(skin))
				continue;

			const json& source = File.Item("skins", skin);
			const json& joints = Read::List(source, "joints");
			std::vector<int>& list = skins[skin];
			const int64_t accessor = Read::Whole(source, "inverseBindMatrices", -1);
			const Table matrices = accessor >= 0 ? File.Numbers(accessor, 16) : Table();

			if (accessor >= 0 && matrices.Count < joints.size())
				throw std::runtime_error("the glTF file is damaged: a skin has fewer matrices than joints");

			for (size_t i = 0; i < joints.size(); i++)
			{
				int joint = numbers[joints[i].get<int>()];
				const mat4 inverse = accessor >= 0 ? glm::make_mat4(matrices.Row(i)) : mat4(1.0f);

				// A joint two skins hold differently gets a second node on top of it.
				if (bound[joint] && mesh->Nodes[joint].Inverse != inverse)
				{
					mesh->Nodes.push_back({ .Name = mesh->Nodes[joint].Name, .Parent = joint });
					joint = static_cast<int>(mesh->Nodes.size()) - 1;
					bound.push_back(false);
				}
				mesh->Nodes[joint].Inverse = inverse;
				bound[joint] = true;
				list.push_back(joint);
			}
		}
		for (size_t i = 0; i < rig.Nodes.size(); i++)
		{
			const json& item = File.Item("nodes", rig.Nodes[i]);
			const int64_t index = Read::Whole(item, "mesh", -1);

			if (index < 0)
				continue;

			const int64_t skin = Read::Whole(item, "skin", -1);
			Placement place;

			if (skin >= 0)
				place.Joints = skins[skin];
			else
			{
				place.Node = static_cast<int>(i);
				const mat4& inverse = mesh->Nodes[i].Inverse;
				place.Matrix = std::abs(glm::determinant(inverse)) > 1e-20f ? glm::inverse(inverse) : mat4(1.0f);
			}
			AddMesh(*mesh, index, item, place);
		}
		if (mesh->Parts.empty())
			return {};

		AddAnimations(*mesh, rig, numbers);
		mesh->Name = mesh->Nodes.front().Name;
		mesh->Id = Unique("mesh", mesh->Name, rig.Nodes.front());
		Finish(mesh);
		return mesh->Id;
	}

	static vec4 Curve(const vec4& a, const vec4& leave, const vec4& arrive, const vec4& b, float t, float span)
	{
		const float t2 = t * t;
		const float t3 = t2 * t;
		return a * (2.0f * t3 - 3.0f * t2 + 1.0f) + leave * (span * (t3 - 2.0f * t2 + t)) + b * (3.0f * t2 - 2.0f * t3)
			+ arrive * (span * (t3 - t2));
	}

	void Builder::AddAnimations(Assets::Mesh& mesh, const Rig& rig, const std::vector<int>& numbers)
	{
		const std::set<int> members(rig.Nodes.begin(), rig.Nodes.end());
		for (size_t a = 0; a < File.Count("animations"); a++)
		{
			const json& item = File.Item("animations", static_cast<int64_t>(a));
			const json& samplers = Read::List(item, "samplers");
			Assets::Animation animation;

			animation.Name = Read::Text(item, "name", std::format("Animation {}", a));
			for (const json& source : Read::List(item, "channels"))
			{
				const json& target = Read::Object(source, "target");
				const int64_t node = Read::Whole(target, "node", -1);
				const auto sampler = static_cast<size_t>(Read::Whole(source, "sampler", 0));

				if (sampler >= samplers.size())
					throw std::runtime_error("the glTF file is damaged: an animation without its numbers");

				const Table times = File.Numbers(Read::Whole(samplers[sampler], "input", -1), 1);
				if (!times.Count)
					continue;

				// Every part keeps the length of the whole, so what moved together still does.
				animation.Duration = std::max(animation.Duration, times.Values.back());
				const std::string path = Read::Text(target, "path");
				if (node < 0 || !members.contains(static_cast<int>(node)) || path == "weights")
					continue;

				Assets::Channel channel;
				channel.Node = numbers[static_cast<size_t>(node)];
				channel.Track = path == "rotation" ? Assets::Track::Rotation
					: path == "scale"			   ? Assets::Track::Scale
												   : Assets::Track::Position;

				const int width = channel.Track == Assets::Track::Rotation ? 4 : 3;
				const Table values = File.Numbers(Read::Whole(samplers[sampler], "output", -1), width);
				const std::string kind = Read::Text(samplers[sampler], "interpolation", "LINEAR");

				channel.Step = kind == "STEP";
				const bool curved = kind == "CUBICSPLINE";
				if (values.Count < times.Count * (curved ? 3 : 1) || times.Values.front() < 0.0f
					|| std::ranges::adjacent_find(times.Values, std::greater_equal<>()) != times.Values.end())
					throw std::runtime_error("the glTF file is damaged: an animation whose keys do not line up");

				const auto value = [&](size_t row)
				{
					const float* at = values.Row(row);
					return vec4(at[0], at[1], at[2], width == 4 ? at[3] : 0.0f);
				};
				for (size_t i = 0; i < times.Count; i++)
				{
					channel.Times.push_back(times.Values[i]);
					channel.Values.push_back(value(curved ? i * 3 + 1 : i));

					if (!curved || i + 1 == times.Count)
						continue;

					// The engine knows straight lines only, so a curve becomes many of them.
					const float span = times.Values[i + 1] - times.Values[i];
					const int steps = static_cast<int>(std::clamp(std::ceil(span * CurveSteps), 1.0f, 64.0f));

					for (int k = 1; k < steps; k++)
					{
						const float t = static_cast<float>(k) / static_cast<float>(steps);
						channel.Times.push_back(times.Values[i] + span * t);
						channel.Values.push_back(
							Curve(value(i * 3 + 1), value(i * 3 + 2), value(i * 3 + 3), value(i * 3 + 4), t, span));
					}
				}
				animation.Channels.push_back(std::move(channel));
			}
			if (!animation.Channels.empty())
				mesh.Animations.push_back(std::move(animation));
		}
	}
}
