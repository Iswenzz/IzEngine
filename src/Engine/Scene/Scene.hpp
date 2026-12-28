#pragma once
#include "Component.hpp"

#include "Engine/Assets/Library.hpp"

namespace IzEngine::World
{
	using EntityId = uint64_t;

	struct API Transform
	{
		vec3 Position = vec3(0.0f);
		glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		vec3 Scale = vec3(1.0f);

		mat4 Matrix() const;
		static Transform FromMatrix(const mat4& matrix);
		bool operator==(const Transform&) const = default;
	};

	class Scene;

	class API Entity
	{
	public:
		EntityId Id = 0;
		std::string Name;
		bool Visible = true;
		bool Locked = false;

		Entity() = default;
		Entity(const Entity&) = delete;
		Entity& operator=(const Entity&) = delete;

		const World::Transform& Local() const;
		void SetLocal(const World::Transform& transform);
		const mat4& World() const;
		void SetWorld(const mat4& matrix);
		bool IsShown() const;

		World::Scene* Scene() const;
		Entity* Parent() const;
		const std::vector<Entity*>& Children() const;
		std::span<const ComponentPtr> Components() const;
		Component* Add(const std::string& type);
		Component* Add(ComponentPtr component);
		bool Remove(Component* component);
		Component* Find(const std::string& type) const;

		template <typename T>
		T* Get() const
		{
			Component* component = Find(T::TypeName);
			return component ? static_cast<T*>(component->Object()) : nullptr;
		}

		template <typename T>
		T* Add()
		{
			Component* component = Add(std::string(T::TypeName));
			return component ? static_cast<T*>(component->Object()) : nullptr;
		}

	private:
		friend class World::Scene;

		World::Scene* Owner = nullptr;
		Entity* Above = nullptr;
		std::vector<Entity*> Below;
		std::vector<ComponentPtr> Parts;
		World::Transform Placed;
		mutable mat4 Cached = mat4(1.0f);
		mutable bool Stale = true;

		void Touch();
	};

	struct SceneSource
	{
		std::string Id;
		std::string Importer;
		std::string Path;
		nlohmann::json Options = nlohmann::json::object();

		bool operator==(const SceneSource&) const = default;
	};

	class API Scene
	{
	public:
		const uint64_t Serial; // No other scene has had it.
		std::string Name = "Untitled";
		Assets::Library Library;
		std::vector<SceneSource> Sources;
		static constexpr const char* OwnPrefix = "scene/"; // Materials made in the scene, existing only as their edits.
		std::map<std::string, nlohmann::json> MaterialEdits; // By asset id, put back over the import when it opens.

		Scene();
		~Scene();
		Scene(const Scene&) = delete;
		Scene& operator=(const Scene&) = delete;

		Entity& Create(const std::string& name = "Entity", Entity* parent = nullptr, EntityId id = 0);
		Entity& Plant(const Entity& from, Entity* parent = nullptr);
		void Destroy(EntityId id);
		void Clear();
		bool Reparent(Entity& entity, Entity* parent, Entity* before = nullptr);
		Entity* Find(EntityId id) const;
		Entity* FindByName(const std::string& name) const;
		const std::vector<Entity*>& Roots() const;
		size_t Count() const;
		void Each(const std::function<void(Entity&)>& visit) const;
		const std::vector<Component*>& Of(const std::string& type) const;
		EnvironmentComponent* Environment() const;
		Assets::Bounds Bounds() const;
		Assets::Bounds BoundsOf(const Entity& entity) const;

		uint32_t Structure() const;
		uint32_t Movement() const;
		uint32_t Values() const;
		void Moved();
		void Changed(Component& component);

		void Rename(const std::string& from, const std::string& to);
		bool Uses(const std::string& prefix) const;
		void Absorb(Scene& other);
		Scope<Scene> Copy() const;
		void ApplyMaterialEdits();
		void EditMaterial(const std::string& id, const nlohmann::json& values);

		void Shelve(const std::string& plugin);
		void Unshelve();

	private:
		friend class Entity;

		std::unordered_map<EntityId, Scope<Entity>> Entities;
		std::vector<Entity*> Top;
		mutable std::unordered_map<std::string, std::vector<Component*>> ByType;
		EntityId NextId = 1;
		uint32_t StructureVersion = 1;
		uint32_t MovementVersion = 1;
		uint32_t ValuesVersion = 1;
		std::map<std::string, nlohmann::json> MaterialsBefore;

		void DestroyTree(Entity& entity);
		void Enlist(Component& component);
		void Delist(Component& component);
	};

	class API SceneFile
	{
	public:
		static constexpr int Version = 1;

		static nlohmann::json SaveEntities(std::span<Entity* const> entities, bool children);
		static std::vector<Entity*> LoadEntities(Scene& scene, const nlohmann::json& list, Entity* parent, bool keepIds,
			std::vector<std::string>& problems);
		static void ApplyEntity(Entity& entity, const nlohmann::json& item, std::vector<std::string>& problems);
		static bool IsScene(const std::filesystem::path& path);
		static std::string Save(const Scene& scene, const std::filesystem::path& folder = {});
		static bool Load(Scene& scene, const std::string& text, std::string& error, std::vector<std::string>& problems);
		static bool SaveTo(const Scene& scene, const std::filesystem::path& path, std::string& error);
		static bool LoadFrom(Scene& scene, const std::filesystem::path& path, std::string& error,
			std::vector<std::string>& problems);
	};
}
