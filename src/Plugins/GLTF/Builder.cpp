#include "Builder.hpp"

#include "Importer.hpp"

#include <glm/gtc/type_ptr.hpp>

namespace IzEngine::GLTF
{
	using nlohmann::json;

	constexpr int DeepestNode = 512;
	// The engine's light leaves out the 1/pi of a matt surface, so a lamp is that much weaker here.
	constexpr float PerLamp = 0.31830989f;

	Builder::Builder(Document& file, const ImportRequest& request, World::Scene& scene, JobContext& job)
		: File(file), Request(request), Scene(scene), Job(job)
	{
		LightScale = Read::Number(request.Options, "LightScale", 1.0f);
	}

	void Builder::Build()
	{
		Job.Progress(0.1f, "Reading the nodes");
		ReadNodes();
		FindRigs();

		const size_t materials = File.Count("materials");
		for (size_t i = 0; i < materials; i++)
		{
			Job.Progress(0.1f + 0.5f * static_cast<float>(i) / static_cast<float>(materials),
				std::format("Material {} of {}", i + 1, materials));
			Material(static_cast<int64_t>(i));
		}
		const std::vector<int> roots = Roots();
		PlaceRigs(-1, nullptr);
		for (size_t i = 0; i < roots.size(); i++)
		{
			Job.Progress(0.6f + 0.4f * static_cast<float>(i) / static_cast<float>(roots.size()), "Building the meshes");
			Place(roots[i], nullptr);
		}
		if (Read::Flag(Request.Options, "Environment", true))
			PlaceEnvironment();
		Report();
	}

	// By name rather than number where possible, so edits of a material still find it after the file was
	// written again.
	std::string Builder::Unique(const std::string& kind, const std::string& name, int64_t index)
	{
		std::string id = std::format("{}/{}/{}", Request.Prefix, kind, name.empty() ? std::to_string(index) : name);
		if (Taken.contains(id))
			id += std::format("#{}", index);

		while (!Taken.insert(id).second)
			id += "+";
		return id;
	}

	void Builder::ReadNodes()
	{
		const size_t count = File.Count("nodes");
		Parents.assign(count, -1);
		Poses.resize(count);

		for (size_t i = 0; i < count; i++)
		{
			const json& node = File.Item("nodes", static_cast<int64_t>(i));
			for (const json& child : Read::List(node, "children"))
			{
				const int64_t index = child.is_number_integer() ? child.get<int64_t>() : -1;
				File.Item("nodes", index);
				if (Parents[static_cast<size_t>(index)] != -1)
					throw std::runtime_error(std::format("the glTF file is damaged: node {} has two parents", index));

				Parents[static_cast<size_t>(index)] = static_cast<int>(i);
			}
			Assets::Pose& pose = Poses[i];
			mat4 matrix(1.0f);

			if (Read::Numbers(node, "matrix", { &matrix[0].x, 16 }))
			{
				const World::Transform place = World::Transform::FromMatrix(matrix);
				pose = { place.Position, place.Rotation, place.Scale };
				continue;
			}
			vec4 turn(0.0f, 0.0f, 0.0f, 1.0f);
			Read::Numbers(node, "translation", { &pose.Position.x, 3 });
			Read::Numbers(node, "scale", { &pose.Scale.x, 3 });
			Read::Numbers(node, "rotation", { &turn.x, 4 });

			if (glm::dot(turn, turn) > 1e-12f)
				pose.Rotation = glm::normalize(glm::quat(turn.w, turn.x, turn.y, turn.z));
		}
		for (size_t i = 0; i < count; i++)
		{
			int depth = 0;
			for (int at = Parents[i]; at >= 0; at = Parents[static_cast<size_t>(at)])
			{
				if (++depth > DeepestNode)
					throw std::runtime_error("the glTF file is damaged: its nodes lie in a circle, or too deep");
			}
		}
	}

	std::vector<int> Builder::Roots()
	{
		std::vector<int> roots;
		if (File.Count("scenes"))
		{
			const int64_t wanted = Read::Whole(Request.Options, "Scene", Read::Whole(File.Root, "scene", 0));
			for (const json& node : Read::List(File.Item("scenes", wanted), "nodes"))
			{
				const int64_t index = node.is_number_integer() ? node.get<int64_t>() : -1;
				File.Item("nodes", index);
				if (Parents[static_cast<size_t>(index)] == -1 && std::ranges::find(roots, index) == roots.end())
					roots.push_back(static_cast<int>(index));
			}
			return roots;
		}
		for (size_t i = 0; i < Parents.size(); i++)
		{
			if (Parents[i] == -1)
				roots.push_back(static_cast<int>(i));
		}
		return roots;
	}

	// Each animated node starts a rig, a skin joins its joints into one, and rigs inside each other become one.
	void Builder::FindRigs()
	{
		const size_t count = Parents.size();
		Animated.assign(count, false);
		RigOf.assign(count, -1);

		std::vector<int> above(count, -1);
		const auto top = [&](int node)
		{
			while (above[node] >= 0 && above[node] != node)
				node = above[node] = above[above[node]];
			return node;
		};
		const auto join = [&](int a, int b)
		{
			if (above[a] < 0)
				above[a] = a;
			if (above[b] < 0)
				above[b] = b;
			above[top(a)] = top(b);
		};

		for (size_t a = 0; a < File.Count("animations"); a++)
		{
			for (const json& channel : Read::List(File.Item("animations", static_cast<int64_t>(a)), "channels"))
			{
				const json& target = Read::Object(channel, "target");
				const int64_t node = Read::Whole(target, "node", -1);
				const std::string path = Read::Text(target, "path");

				if (path == "weights")
					File.Warn("Moving shape keys were left out");
				if (node < 0 || (path != "translation" && path != "rotation" && path != "scale"))
					continue;

				File.Item("nodes", node);
				Animated[static_cast<size_t>(node)] = true;
				join(static_cast<int>(node), static_cast<int>(node));
			}
		}
		for (size_t i = 0; i < count; i++)
		{
			const json& node = File.Item("nodes", static_cast<int64_t>(i));
			const int64_t skin = Read::Whole(node, "skin", -1);

			if (skin < 0 || !node.contains("mesh"))
				continue;

			const json& joints = Read::List(File.Item("skins", skin), "joints");
			if (joints.empty())
				throw std::runtime_error("the glTF file is damaged: a skin without joints");

			join(static_cast<int>(i), static_cast<int>(i));
			for (const json& joint : joints)
			{
				const int64_t index = joint.is_number_integer() ? joint.get<int64_t>() : -1;
				File.Item("nodes", index);
				join(static_cast<int>(index), static_cast<int>(i));
			}
		}
		const auto depth = [&](int node)
		{
			int steps = 0;
			for (; node >= 0; node = Parents[node])
				steps++;
			return steps;
		};
		std::map<int, Rig> groups;

		for (bool again = true; again;)
		{
			again = false;
			groups.clear();

			std::map<int, std::vector<int>> members;
			for (size_t i = 0; i < count; i++)
			{
				if (above[i] >= 0)
					members[top(static_cast<int>(i))].push_back(static_cast<int>(i));
			}
			std::vector<int> claimed(count, -1);
			for (const auto& [group, nodes] : members)
			{
				Rig& rig = groups[group];
				int common = nodes.front();

				for (const int node : nodes)
				{
					int a = common;
					int b = node;
					int deepA = depth(a);
					int deepB = depth(b);

					while (a != b)
					{
						if (deepA >= deepB)
						{
							a = Parents[a];
							deepA--;
						}
						else
						{
							b = Parents[b];
							deepB--;
						}
					}
					common = a;
					if (common < 0)
						break;
				}
				if (common >= 0 && std::ranges::find(nodes, common) != nodes.end())
				{
					rig.Tops = { common };
					rig.Parent = Parents[common];
				}
				else
				{
					rig.Parent = common;
					for (int node : nodes)
					{
						while (Parents[node] != common)
							node = Parents[node];
						if (std::ranges::find(rig.Tops, node) == rig.Tops.end())
							rig.Tops.push_back(node);
					}
				}
				for (const int node : rig.Tops)
				{
					if (claimed[node] >= 0)
					{
						join(claimed[node], group);
						again = true;
					}
					claimed[node] = group;
				}
			}
			for (const auto& [group, rig] : groups)
			{
				for (int at = rig.Parent; at >= 0; at = Parents[at])
				{
					if (claimed[at] < 0)
						continue;

					join(group, claimed[at]);
					again = true;
					break;
				}
			}
		}
		std::vector<std::vector<int>> children(count);
		for (size_t i = 0; i < count; i++)
		{
			if (Parents[i] >= 0)
				children[Parents[i]].push_back(static_cast<int>(i));
		}
		for (auto& [group, rig] : groups)
		{
			std::vector<int> open(rig.Tops.rbegin(), rig.Tops.rend());
			while (!open.empty())
			{
				const int node = open.back();
				open.pop_back();
				rig.Nodes.push_back(node);
				RigOf[node] = static_cast<int>(Rigs.size());
				open.insert(open.end(), children[node].rbegin(), children[node].rend());
			}
			Rigs.push_back(std::move(rig));
		}
	}

	static World::Transform ToTransform(const Assets::Pose& pose)
	{
		return { pose.Position, pose.Rotation, pose.Scale };
	}

	void Builder::Place(int node, World::Entity* parent)
	{
		if (RigOf[node] >= 0)
			return;

		const json& item = File.Item("nodes", node);
		World::Entity& entity = Scene.Create(Read::Text(item, "name", std::format("Node {}", node)), parent);

		entity.SetLocal(ToTransform(Poses[node]));
		if (const int64_t mesh = Read::Whole(item, "mesh", -1); mesh >= 0)
		{
			if (const std::string id = StaticMesh(mesh, item); !id.empty())
				entity.Add<World::MeshComponent>()->Mesh = id;
		}
		PlaceExtras(node, entity);
		PlaceRigs(node, &entity);

		for (const json& child : Read::List(item, "children"))
			Place(child.get<int>(), &entity);
	}

	void Builder::PlaceRigs(int node, World::Entity* parent)
	{
		const std::vector<int> roots = node < 0 ? Roots() : std::vector<int>();
		for (const Rig& rig : Rigs)
		{
			if (rig.Parent != node || (node < 0 && std::ranges::find(roots, rig.Tops.front()) == roots.end()))
				continue;

			const int first = rig.Tops.front();
			const bool still = rig.Tops.size() == 1 && !Animated[first];
			const std::string fallback = parent ? parent->Name + " (moving)" : "Moving";
			World::Entity& entity = Scene.Create(
				rig.Tops.size() == 1 ? Read::Text(File.Item("nodes", first), "name", fallback) : fallback, parent);

			if (still)
				entity.SetLocal(ToTransform(Poses[first]));
			if (const std::string id = RigMesh(rig, still); !id.empty())
				entity.Add<World::MeshComponent>()->Mesh = id;

			std::vector<mat4> rest(Parents.size(), mat4(1.0f));
			for (const int inner : rig.Nodes)
			{
				const bool top = std::ranges::find(rig.Tops, inner) != rig.Tops.end();
				const mat4 local = top && still ? mat4(1.0f) : ToTransform(Poses[inner]).Matrix();

				rest[inner] = top ? local : rest[Parents[inner]] * local;
				const json& item = File.Item("nodes", inner);
				if (!item.contains("camera") && Read::Extension(item, "KHR_lights_punctual").empty())
					continue;

				World::Entity& extra = Scene.Create(Read::Text(item, "name", std::format("Node {}", inner)), &entity);
				extra.SetLocal(World::Transform::FromMatrix(rest[inner]));
				PlaceExtras(inner, extra);
				File.Warn("A lamp or camera on a moving part stays where it starts");
			}
		}
	}

	void Builder::PlaceExtras(int node, World::Entity& entity)
	{
		const json& item = File.Item("nodes", node);
		if (const int64_t camera = Read::Whole(item, "camera", -1); camera >= 0)
			PlaceCamera(camera, entity);
		if (const int64_t light = Read::Whole(Read::Extension(item, "KHR_lights_punctual"), "light", -1); light >= 0)
			PlaceLight(light, entity);

		const json& extras = Read::Object(item, "extras");
		if (extras.empty())
			return;

		auto* data = entity.Add<World::DataComponent>();
		data->Class = Read::Text(extras, "class");
		for (const auto& [key, value] : extras.items())
			data->Values[key] = value.is_string() ? value.get<std::string>() : value.dump();
	}

	void Builder::PlaceCamera(int64_t index, World::Entity& entity)
	{
		const json& camera = File.Item("cameras", index);
		if (Read::Text(camera, "type") != "perspective")
			return File.Warn("Cameras without perspective were left out");

		const json& view = Read::Object(camera, "perspective");
		auto* component = entity.Add<World::CameraComponent>();

		component->FieldOfView = std::clamp(glm::degrees(Read::Number(view, "yfov", 1.0f)), 5.0f, 170.0f);
		component->Near = std::max(Read::Number(view, "znear", 0.1f), 0.001f);
		component->Far = std::max(Read::Number(view, "zfar", component->Far), component->Near * 2.0f);
		component->Start = !HasCamera;
		HasCamera = true;
	}

	void Builder::PlaceLight(int64_t index, World::Entity& entity)
	{
		const json& lights = Read::List(Read::Extension(File.Root, "KHR_lights_punctual"), "lights");
		if (index >= static_cast<int64_t>(lights.size()))
			throw std::runtime_error(std::format("the glTF file is damaged: lamp {} is missing", index));

		const json& light = lights[static_cast<size_t>(index)];
		const std::string kind = Read::Text(light, "type");
		vec3 color(1.0f);

		Read::Numbers(light, "color", { &color.x, 3 });
		HasLamp = true;

		auto* component = entity.Add<World::LightComponent>();
		component->Kind = static_cast<int>(kind == "directional" ? World::LightKind::Directional
				: kind == "spot"								 ? World::LightKind::Spot
																 : World::LightKind::Point);
		component->Color = glm::pow(glm::max(color, vec3(0.0f)), vec3(1.0f / 2.2f));
		component->Intensity = Read::Number(light, "intensity", 1.0f) * PerLamp * LightScale;
		component->CastShadow = true;

		// A glTF lamp without a range never ends; here it does where nobody would see it any more.
		component->Windowed = light.contains("range");
		component->Range = component->Windowed ? std::max(Read::Number(light, "range", 1.0f), 0.01f)
											   : std::clamp(std::sqrt(component->Intensity * 1000.0f), 1.0f, 1000.0f);

		if (kind == "spot")
		{
			const json& cone = Read::Object(light, "spot");
			const float outer = std::clamp(Read::Number(cone, "outerConeAngle", 0.7853982f), 0.001f, 1.5707f);
			const float inner = std::clamp(Read::Number(cone, "innerConeAngle", 0.0f), 0.0f, outer);

			// glTF measures from the middle, the engine from side to side.
			component->OuterAngle = glm::degrees(outer) * 2.0f;
			component->InnerAngle = glm::degrees(inner) * 2.0f;
		}
	}

	// glTF knows no sky, so the scene gets the engine's own. The strongest directional light becomes its sun.
	void Builder::PlaceEnvironment()
	{
		World::Entity* strongest = nullptr;
		float most = 0.0f;
		size_t suns = 0;

		for (World::Component* component : Scene.Of(World::LightComponent::TypeName))
		{
			const auto* light = static_cast<World::LightComponent*>(component->Object());
			if (light->Kind != static_cast<int>(World::LightKind::Directional) || light->Intensity <= 0.0f)
				continue;

			suns++;
			if (light->Intensity <= most)
				continue;

			most = light->Intensity;
			strongest = component->Owner;
		}
		if (suns > 1)
			File.Warn("Only the strongest directional light casts shadows");

		World::Entity& entity = Scene.Create("Environment");
		auto* environment = entity.Add<World::EnvironmentComponent>();

		if (!HasLamp)
			return;

		environment->SunIntensity = 0.0f;
		if (!strongest)
			return;

		auto* light = strongest->Get<World::LightComponent>();
		environment->SunIntensity = light->Intensity;
		environment->SunColor = glm::pow(light->Color, vec3(2.2f));
		environment->SunDirection = glm::normalize(vec3(strongest->World()[2]));
		strongest->Remove(strongest->Find(World::LightComponent::TypeName));
	}

	void Builder::Report()
	{
		const json& asset = Read::Object(File.Root, "asset");
		const Ref<Assets::Attachment> report = Assets::Attachment::Create();

		report->Id = Unique("report", "", 0);
		report->Name = std::filesystem::path(Request.Path).filename().string();
		report->Source = Request.Path;
		report->Type = GLTFImporter::ReportType;
		report->Info = {
			{ "Source", Request.Prefix },
			{ "Generator", Read::Text(asset, "generator") },
			{ "Version", Read::Text(asset, "version") },
			{ "Copyright", Read::Text(asset, "copyright") },
			{ "Extensions", Read::List(File.Root, "extensionsUsed") },
			{ "Warnings", File.Warnings },
			{ "Vertices", Vertices },
			{ "Triangles", Triangles },
		};
		for (const auto& [label, list] : { std::pair("Nodes", "nodes"), { "Meshes", "meshes" },
				 { "Materials", "materials" }, { "Pictures", "images" }, { "Animations", "animations" },
				 { "Skins", "skins" }, { "Cameras", "cameras" } })
			report->Info["Counts"][label] = File.Count(list);

		report->Info["Counts"]["Lamps"] =
			Read::List(Read::Extension(File.Root, "KHR_lights_punctual"), "lights").size();
		Scene.Library.Add(report);
	}
}
