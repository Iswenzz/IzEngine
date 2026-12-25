#pragma once
#include "Resources.hpp"

#include "Engine/Scene/Scene.hpp"

namespace IzEngine::Render
{
	struct Drawable
	{
		World::EntityId Id = 0;
		World::Entity* Entity = nullptr;
		World::MeshComponent* Component = nullptr;
		Ref<Assets::Mesh> Mesh;
		Ref<Assets::Bake> Bake;
		mat4 World = mat4(1.0f);
		mat4 Before = mat4(1.0f);
		Assets::Bounds Box;
		bool Shown = true;
		bool Sky = false;
		bool Collision = false;
		bool CastShadow = true;
		bool Mirrored = false;
		bool Visible = false;
		// From rest to now for each node, empty while nothing plays.
		std::vector<mat4> Pose;
		std::vector<mat4> PoseBefore;
		std::vector<Assets::Vertex> Bent;
		Ref<RHI::Buffer> BentBuffer;
		float PosedAt = -1.0f;
	};

	struct BatchTraits
	{
		bool Cutout = false;
		bool Terrain = false;
		bool Transparent = false;
		bool Lit = false;
		bool Decal = false;
		bool CastShadow = true;
		// Of a decal, among those on the same wall.
		int Sort = 0;

		bool operator==(const BatchTraits&) const = default;
	};

	struct Batch : BatchTraits
	{
		Ref<Assets::Mesh> Mesh;
		Ref<Assets::Material> Material;
		uint32_t Part = 0;
		bool Mirrored = false;
		bool Sky = false;
		bool Collision = false;
		uint32_t Order = 0;
		uint32_t Look = 0;
		int Layer = 0;
		std::vector<uint32_t> Drawables;
	};

	struct Frustum
	{
		vec4 Planes[6];
		int Count = 6;

		static Frustum FromMatrix(const mat4& viewProjection);
		bool Holds(const Assets::Bounds& box) const;
	};

	class API Animator
	{
	public:
		static void Advance(World::Scene& scene, float seconds);
		static void Pose(const Assets::Mesh& mesh, int animation, float time, std::vector<mat4>& pose);
		static void Bend(const Assets::Mesh& mesh, const std::vector<mat4>& pose,
			std::vector<Assets::Vertex>& vertices);
		static void Rest(const Assets::Mesh& mesh, std::vector<Assets::Vertex>& vertices);
	};

	class API DrawScene
	{
	public:
		std::vector<Drawable> Drawables;
		std::vector<Batch> Batches;
		Assets::Bounds Box;
		bool AnyLit = false;
		uint32_t Revision = 0;

		void Sync(World::Scene& scene);
		void Clear();
		const Drawable* Find(World::EntityId id) const;

	private:
		const World::Scene* Source = nullptr;
		uint32_t Structure = 0;
		uint32_t Movement = 0;
		uint32_t LibraryVersion = 0;
		uint32_t Values = 0;
		std::unordered_map<World::EntityId, uint32_t> ByEntity;

		void Rebuild(World::Scene& scene);
		bool IsRegrouped() const;
		void Place(Drawable& drawable) const;
		void Animate();
	};
}
