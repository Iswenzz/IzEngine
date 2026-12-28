#pragma once
#include "Engine/Assets/Library.hpp"
#include "Engine/Physics/Physics.hpp"
#include "Engine/Scene/Component.hpp"

namespace IzEngine::Play
{
	// A shape for a mesh, or for no mesh at all when its size is given.
	struct ShapeWish
	{
		Ref<Assets::Mesh> Mesh;
		std::string Material; // Instead of the mesh's own.
		World::BodyShape Shape = World::BodyShape::Auto;
		vec3 Size = vec3(0.0f);
		vec3 Scale = vec3(1.0f);
		bool Falls = false; // Triangles cannot.
	};

	struct StoredShape
	{
		Ref<Assets::Mesh> Mesh;
		Ref<Physics::Shape> Shape;
		uint32_t Round = 0; // The last one it was wanted in.
	};

	// The shapes made of a scene's meshes, kept from one game to the next.
	class API ShapeStore
	{
	public:
		void Prepare(std::span<const ShapeWish> wishes, const Assets::Library& library, const Physics::Solver& solver);
		Ref<Physics::Shape> Find(const ShapeWish& wish, const Physics::Solver& solver) const;
		static vec3 ScaleOf(const ShapeWish& wish);
		size_t Count() const;
		void Trim();
		void Clear();

	private:
		std::unordered_map<std::string, StoredShape> Stored;
		uint32_t Round = 0;

		static std::string KeyOf(const ShapeWish& wish, const Physics::Solver& solver);
	};
}
