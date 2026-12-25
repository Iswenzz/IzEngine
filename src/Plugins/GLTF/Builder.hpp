#pragma once
#include "Document.hpp"

#include "Engine/Plugins/Scene.hpp"

namespace IzEngine::GLTF
{
	enum class PictureUse : int
	{
		Color,
		Values,
		Bumps,
	};

	struct Mapping
	{
		int64_t Set = 0;
		vec2 Offset = vec2(0.0f);
		vec2 Scale = vec2(1.0f);
		float Rotation = 0.0f;

		bool operator==(const Mapping&) const = default;
	};

	struct Sampling
	{
		int WrapU = static_cast<int>(Assets::Wrap::Repeat);
		int WrapV = static_cast<int>(Assets::Wrap::Repeat);
		bool PointSampled = false;

		bool operator==(const Sampling&) const = default;
	};

	struct Surface
	{
		std::string Material;
		Mapping Layout;
	};

	// Nodes that move against each other. The engine animates only the nodes inside one mesh, so they become one.
	struct Rig
	{
		// The highest nodes that move, all below Parent (-1 for the scene itself).
		std::vector<int> Tops;
		int Parent = -1;
		// Parents first.
		std::vector<int> Nodes;
	};

	struct Placement
	{
		int Node = -1;
		mat4 Matrix = mat4(1.0f);
		std::vector<int> Joints;
	};

	// Used once.
	class Builder
	{
	public:
		Builder(Document& file, const ImportRequest& request, World::Scene& scene, JobContext& job);
		void Build();

	private:
		Document& File;
		const ImportRequest& Request;
		World::Scene& Scene;
		JobContext& Job;

		std::vector<int> Parents;
		std::vector<Assets::Pose> Poses;
		std::vector<bool> Animated;
		std::vector<Rig> Rigs;
		std::vector<int> RigOf;

		std::set<std::string> Taken;
		std::map<int64_t, Surface> Surfaces;
		std::map<std::string, std::string> Pictures;
		std::map<int64_t, std::string> Meshes;
		std::map<int64_t, Table> Tables;
		float LightScale = 1.0f;
		int64_t Sun = -1;
		bool HasLamp = false;
		bool HasCamera = false;
		uint64_t Vertices = 0;
		uint64_t Triangles = 0;

		void ReadNodes();
		void FindRigs();
		std::vector<int> Roots();
		void Place(int node, World::Entity* parent);
		void PlaceRigs(int node, World::Entity* parent);
		void PlaceExtras(int node, World::Entity& entity);
		void PlaceLight(int64_t light, World::Entity& entity);
		void PlaceCamera(int64_t camera, World::Entity& entity);
		void PlaceEnvironment();
		void Report();

		std::string Unique(const std::string& kind, const std::string& name, int64_t index);
		std::string StaticMesh(int64_t mesh, const nlohmann::json& node);
		std::string RigMesh(const Rig& rig, bool still);
		void AddMesh(Assets::Mesh& mesh, int64_t index, const nlohmann::json& node, const Placement& place);
		void AddPrimitive(Assets::Mesh& mesh, const nlohmann::json& primitive, std::span<const float> weights,
			const Placement& place);
		void AddAnimations(Assets::Mesh& mesh, const Rig& rig, const std::vector<int>& numbers);
		void Finish(const Ref<Assets::Mesh>& mesh);
		const Table& Numbers(int64_t accessor, int width);

		const Surface& Material(int64_t index);
		Mapping Layout(const nlohmann::json& texture);
		Sampling Sampler(int64_t texture);
		std::string Picture(int64_t texture, PictureUse use);
		std::string SurfacePicture(int64_t occlusion, int64_t metal, Assets::Material& material);
	};
}
