#include "ShapeStore.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Renderer/3D/DrawScene.hpp"

#include <glm/gtc/constants.hpp>

namespace IzEngine::Play
{
	using Physics::ShapeKind;
	using World::BodyShape;

	constexpr size_t MostHullPoints = 128;

	struct Triangles
	{
		std::vector<vec3> Points;
		std::vector<uint32_t> Indices;
	};

	static bool IsMesh(const ShapeWish& wish)
	{
		return wish.Mesh && !wish.Falls && (wish.Shape == BodyShape::Auto || wish.Shape == BodyShape::Mesh);
	}

	// What a body of it has to be scaled by. Only triangles can be: the others are made in their size.
	vec3 ShapeStore::ScaleOf(const ShapeWish& wish)
	{
		return IsMesh(wish) ? wish.Scale : vec3(1.0f);
	}

	std::string ShapeStore::KeyOf(const ShapeWish& wish, const Physics::Solver& solver)
	{
		const vec3 scale = IsMesh(wish) ? vec3(1.0f) : wish.Scale;
		return std::format("{}|{}|{}|{}|{}|{} {} {}|{} {} {}", solver.Name, static_cast<const void*>(wish.Mesh.get()),
			wish.Mesh ? wish.Mesh->Version : 0, wish.Material, IsMesh(wish) ? -1 : static_cast<int>(wish.Shape),
			wish.Size.x, wish.Size.y, wish.Size.z, scale.x, scale.y, scale.z);
	}

	// Leaves, glows and what is painted onto a wall stop nobody.
	static bool IsSolid(const Assets::SubMesh& part, const std::string& instead, const Assets::Library& library)
	{
		if (!part.Solid)
			return false;

		const Ref<Assets::Material> look = library.FindMaterial(instead.empty() ? part.Material : instead);
		return !look
			|| (!look->Decal && look->Shading != static_cast<int>(Assets::Shading::Foliage)
				&& look->Blending != static_cast<int>(Assets::Blending::Additive)
				&& look->Blending != static_cast<int>(Assets::Blending::Multiply));
	}

	struct PointHash
	{
		size_t operator()(const vec3& point) const
		{
			size_t hash = 0;
			for (int i = 0; i < 3; i++)
				hash = hash * 0x9E3779B97F4A7C15ull + std::bit_cast<uint32_t>(point[i] + 0.0f);
			return hash ^ hash >> 29;
		}
	};

	// Corners in the same place become one: neighbours have to know each other, or feet catch on the seams.
	static Triangles Gather(const ShapeWish& wish, const Assets::Library& library)
	{
		Triangles out;
		std::vector<Assets::Vertex> rest;
		const Assets::Mesh& mesh = *wish.Mesh;

		if (!mesh.Nodes.empty())
			Render::Animator::Rest(mesh, rest);
		const std::vector<Assets::Vertex>& vertices = rest.empty() ? mesh.Vertices : rest;
		std::unordered_map<vec3, uint32_t, PointHash> known;
		known.reserve(vertices.size());

		for (const Assets::SubMesh& part : mesh.Parts)
		{
			if (!IsSolid(part, wish.Material, library))
				continue;

			for (uint32_t i = part.FirstIndex; i + 2 < part.FirstIndex + part.IndexCount; i += 3)
			{
				uint32_t corners[3];
				for (int c = 0; c < 3; c++)
				{
					const vec3& point = vertices[mesh.Indices[i + c]].Position;
					const auto [it, fresh] = known.try_emplace(point, static_cast<uint32_t>(out.Points.size()));
					if (fresh)
						out.Points.push_back(point);
					corners[c] = it->second;
				}
				if (corners[0] != corners[1] && corners[1] != corners[2] && corners[2] != corners[0])
					out.Indices.insert(out.Indices.end(), corners, corners + 3);
			}
		}
		return out;
	}

	// The points that lie furthest out, seen from all around.
	static std::vector<vec3> Outermost(const std::vector<vec3>& points)
	{
		if (points.size() <= MostHullPoints)
			return points;

		std::set<size_t> kept;
		for (size_t i = 0; i < MostHullPoints; i++)
		{
			const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / MostHullPoints;
			const float around = glm::pi<float>() * (3.0f - std::sqrt(5.0f)) * static_cast<float>(i);
			const float level = std::sqrt(1.0f - y * y);
			const vec3 way(std::cos(around) * level, y, std::sin(around) * level);

			kept.insert(static_cast<size_t>(std::ranges::distance(points.begin(),
				std::ranges::max_element(points, {}, [&](const vec3& point) { return glm::dot(point, way); }))));
		}
		std::vector<vec3> outer;
		for (const size_t index : kept)
			outer.push_back(points[index]);
		return outer;
	}

	static bool IsRound(const std::vector<vec3>& points, const Assets::Bounds& box)
	{
		if (points.size() < 32)
			return false;

		const vec3 center = Assets::BoundsMath::Center(box);
		const float radius = (box.Max.x - box.Min.x) * 0.5f;
		return std::ranges::all_of(points,
			[&](const vec3& point) { return std::abs(glm::distance(point, center) - radius) < radius * 0.01f; });
	}

	static Ref<Physics::Shape> Build(const ShapeWish& wish, const Assets::Library& library,
		const Physics::Solver& solver, std::string& error)
	{
		Physics::ShapeDesc desc;
		Triangles made;
		if (wish.Mesh)
			made = Gather(wish, library);

		if (IsMesh(wish))
		{
			if (made.Indices.empty())
				return nullptr;

			desc.Kind = ShapeKind::Mesh;
			desc.Points = made.Points;
			desc.Indices = made.Indices;
			return solver.Build(desc, error);
		}
		if (made.Points.empty() && wish.Size == vec3(0.0f))
			return nullptr;

		Assets::Bounds box;
		for (vec3& point : made.Points)
		{
			point *= wish.Scale;
			Assets::BoundsMath::Add(box, point);
		}
		const bool sized = wish.Size != vec3(0.0f);
		desc.Center = made.Points.empty() ? vec3(0.0f) : Assets::BoundsMath::Center(box);
		desc.Size = sized ? wish.Size * glm::abs(wish.Scale) : box.Max - box.Min;

		if (wish.Shape == BodyShape::Auto || wish.Shape == BodyShape::Mesh || wish.Shape == BodyShape::Hull)
		{
			if (made.Points.empty() || sized)
				desc.Kind = ShapeKind::Box;
			else if (IsRound(made.Points, box))
				desc.Kind = ShapeKind::Sphere;
			else
			{
				desc.Kind = ShapeKind::Hull;
				desc.Center = vec3(0.0f);
				made.Points = Outermost(made.Points);
				desc.Points = made.Points;
			}
		}
		else
			desc.Kind = wish.Shape == BodyShape::Box ? ShapeKind::Box
				: wish.Shape == BodyShape::Sphere	 ? ShapeKind::Sphere
				: wish.Shape == BodyShape::Capsule	 ? ShapeKind::Capsule
													 : ShapeKind::Cylinder;
		return solver.Build(desc, error);
	}

	// Makes what is not here yet, on several threads.
	void ShapeStore::Prepare(std::span<const ShapeWish> wishes, const Assets::Library& library,
		const Physics::Solver& solver)
	{
		std::vector<std::pair<const ShapeWish*, StoredShape*>> open;
		for (const ShapeWish& wish : wishes)
		{
			const auto [it, fresh] = Stored.try_emplace(KeyOf(wish, solver));
			it->second.Round = Round;
			if (fresh)
				open.emplace_back(&wish, &it->second);
		}
		std::atomic<size_t> next = 0;
		const auto work = [&]
		{
			for (size_t at = next++; at < open.size(); at = next++)
			{
				const auto& [wish, stored] = open[at];
				std::string error;

				stored->Mesh = wish->Mesh;
				stored->Shape = Build(*wish, library, solver, error);
				if (!error.empty())
					Log::WriteLine(Channel::Warning, "{} is not solid: {}", wish->Mesh ? wish->Mesh->Id : "A body",
						error);
			}
		};
		std::vector<std::jthread> threads;
		const size_t most = std::clamp(std::thread::hardware_concurrency() / 2, 1u, 12u);
		for (size_t i = 1; i < std::min(most, open.size()); i++)
			threads.emplace_back(work);
		work();
	}

	Ref<Physics::Shape> ShapeStore::Find(const ShapeWish& wish, const Physics::Solver& solver) const
	{
		const auto it = Stored.find(KeyOf(wish, solver));
		return it != Stored.end() ? it->second.Shape : nullptr;
	}

	size_t ShapeStore::Count() const
	{
		return Stored.size();
	}

	// Lets go of what nothing has asked for since the last time.
	void ShapeStore::Trim()
	{
		std::erase_if(Stored, [this](const auto& entry) { return entry.second.Round != Round; });
		Round++;
	}

	void ShapeStore::Clear()
	{
		Stored.clear();
	}
}
