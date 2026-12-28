#include "Scene.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/matrix_decompose.hpp>

namespace IzEngine::World
{
	using nlohmann::json;

	mat4 Transform::Matrix() const
	{
		mat4 matrix = glm::mat4_cast(Rotation);
		matrix[0] *= Scale.x;
		matrix[1] *= Scale.y;
		matrix[2] *= Scale.z;
		matrix[3] = vec4(Position, 1.0f);
		return matrix;
	}

	Transform Transform::FromMatrix(const mat4& matrix)
	{
		Transform out;
		out.Position = vec3(matrix[3]);
		vec3 axes[3] = { vec3(matrix[0]), vec3(matrix[1]), vec3(matrix[2]) };
		out.Scale = vec3(glm::length(axes[0]), glm::length(axes[1]), glm::length(axes[2]));
		if (glm::dot(glm::cross(axes[0], axes[1]), axes[2]) < 0.0f)
			out.Scale.x = -out.Scale.x;

		mat3 rotation(1.0f);
		for (int i = 0; i < 3; i++)
		{
			if (std::abs(out.Scale[i]) < 1e-12f)
				return out;

			rotation[i] = axes[i] / out.Scale[i];
		}
		out.Rotation = glm::normalize(glm::quat_cast(rotation));
		return out;
	}

	const Transform& Entity::Local() const
	{
		return Placed;
	}

	void Entity::SetLocal(const World::Transform& transform)
	{
		Placed = transform;
		Touch();

		if (Owner)
			Owner->Moved();
	}

	void Entity::Touch()
	{
		// A stale entity's children are stale already.
		if (Stale)
			return;

		Stale = true;
		for (Entity* child : Below)
			child->Touch();
	}

	const mat4& Entity::World() const
	{
		if (Stale)
		{
			Cached = Above ? Above->World() * Placed.Matrix() : Placed.Matrix();
			Stale = false;
		}
		return Cached;
	}

	void Entity::SetWorld(const mat4& matrix)
	{
		SetLocal(Transform::FromMatrix(Above ? glm::inverse(Above->World()) * matrix : matrix));
	}

	bool Entity::IsShown() const
	{
		for (const Entity* at = this; at; at = at->Above)
		{
			if (!at->Visible)
				return false;
		}
		return true;
	}

	Scene* Entity::Scene() const
	{
		return Owner;
	}

	Entity* Entity::Parent() const
	{
		return Above;
	}

	const std::vector<Entity*>& Entity::Children() const
	{
		return Below;
	}

	std::span<const ComponentPtr> Entity::Components() const
	{
		return Parts;
	}

	Component* Entity::Add(const std::string& type)
	{
		return Add(ComponentTypes::Create(type));
	}

	Component* Entity::Add(ComponentPtr component)
	{
		if (!component)
			return nullptr;

		component->Owner = this;
		Component* added = Parts.emplace_back(std::move(component)).get();
		if (Owner)
			Owner->Enlist(*added);
		return added;
	}

	bool Entity::Remove(Component* component)
	{
		const auto it = std::ranges::find_if(Parts, [&](const ComponentPtr& part) { return part.get() == component; });
		if (it == Parts.end())
			return false;
		if (Owner)
			Owner->Delist(*component);

		Parts.erase(it);
		return true;
	}

	Component* Entity::Find(const std::string& type) const
	{
		for (const ComponentPtr& part : Parts)
		{
			if (part->Type() == type)
				return part.get();
		}
		return nullptr;
	}

	static uint64_t NextSerial()
	{
		static std::atomic<uint64_t> last = 0;
		return ++last;
	}

	Scene::Scene() : Serial(NextSerial()) { }

	Scene::~Scene() = default;

	Entity& Scene::Create(const std::string& name, Entity* parent, EntityId id)
	{
		if (!id || Entities.contains(id))
		{
			while (Entities.contains(NextId))
				NextId++;
			id = NextId++;
		}
		auto entity = CreateScope<Entity>();
		entity->Id = id;
		entity->Name = name;
		entity->Owner = this;
		entity->Above = parent;

		Entity& created = *entity;
		Entities.emplace(id, std::move(entity));
		(parent ? parent->Below : Top).push_back(&created);
		StructureVersion++;
		return created;
	}

	void Scene::DestroyTree(Entity& entity)
	{
		// A list instead of recursion: how deep a file nests its entities is up to the file.
		std::vector<Entity*> pending = { &entity };
		for (size_t i = 0; i < pending.size(); i++)
			pending.insert(pending.end(), pending[i]->Below.begin(), pending[i]->Below.end());

		for (Entity* gone : pending)
		{
			for (const ComponentPtr& part : gone->Parts)
				Delist(*part);
		}
		for (Entity* gone : pending)
			Entities.erase(gone->Id);
	}

	void Scene::Destroy(EntityId id)
	{
		Entity* entity = Find(id);
		if (!entity)
			return;

		std::erase(entity->Above ? entity->Above->Below : Top, entity);
		DestroyTree(*entity);
		StructureVersion++;
	}

	void Scene::Clear()
	{
		Top.clear();
		ByType.clear();
		Entities.clear();
		Library.Clear();
		Sources.clear();
		MaterialEdits.clear();
		MaterialsBefore.clear();
		NextId = 1;
		StructureVersion++;
	}

	// False when it would make an entity its own ancestor. Before is the sibling to stand in front of.
	bool Scene::Reparent(Entity& entity, Entity* parent, Entity* before)
	{
		for (const Entity* at = parent; at; at = at->Above)
		{
			if (at == &entity)
				return false;
		}
		const mat4 world = entity.World();
		std::erase(entity.Above ? entity.Above->Below : Top, &entity);
		const bool moved = entity.Above != parent;
		entity.Above = parent;
		std::vector<Entity*>& siblings = parent ? parent->Below : Top;
		siblings.insert(before ? std::ranges::find(siblings, before) : siblings.end(), &entity);
		if (moved)
			entity.SetWorld(world);

		StructureVersion++;
		return true;
	}

	Entity* Scene::Find(EntityId id) const
	{
		const auto it = Entities.find(id);
		return it != Entities.end() ? it->second.get() : nullptr;
	}

	Entity* Scene::FindByName(const std::string& name) const
	{
		Entity* found = nullptr;
		Each(
			[&](Entity& entity)
			{
				if (!found && entity.Name == name)
					found = &entity;
			});
		return found;
	}

	const std::vector<Entity*>& Scene::Roots() const
	{
		return Top;
	}

	size_t Scene::Count() const
	{
		return Entities.size();
	}

	// Parents before their children, siblings in their order.
	void Scene::Each(const std::function<void(Entity&)>& visit) const
	{
		std::vector<Entity*> pending(Top.rbegin(), Top.rend());
		while (!pending.empty())
		{
			Entity* entity = pending.back();
			pending.pop_back();
			pending.insert(pending.end(), entity->Below.rbegin(), entity->Below.rend());
			visit(*entity);
		}
	}

	const std::vector<Component*>& Scene::Of(const std::string& type) const
	{
		return ByType[type];
	}

	EnvironmentComponent* Scene::Environment() const
	{
		const std::vector<Component*>& found = Of(EnvironmentComponent::TypeName);
		return found.empty() ? nullptr : static_cast<EnvironmentComponent*>(found.front()->Object());
	}

	Assets::Bounds Scene::BoundsOf(const Entity& entity) const
	{
		Assets::Bounds bounds;
		for (const ComponentPtr& part : entity.Components())
		{
			std::string id;
			if (const auto* mesh = dynamic_cast<const MeshComponent*>(part.get()); mesh && !mesh->Sky)
				id = mesh->Mesh;
			else if (const auto* terrain = dynamic_cast<const TerrainComponent*>(part.get()))
				id = terrain->Mesh;
			else if (const auto* collision = dynamic_cast<const CollisionComponent*>(part.get()))
				id = collision->Mesh;

			const Ref<Assets::Mesh> asset = id.empty() ? nullptr : Library.FindMesh(id);
			if (asset && Assets::BoundsMath::Valid(asset->Box))
				Assets::BoundsMath::Add(bounds, Assets::BoundsMath::Transform(asset->Box, entity.World()));
		}
		return bounds;
	}

	Assets::Bounds Scene::Bounds() const
	{
		Assets::Bounds bounds;
		Each([&](Entity& entity) { Assets::BoundsMath::Add(bounds, BoundsOf(entity)); });
		return bounds;
	}

	// Raised when entities, parents or components come and go.
	uint32_t Scene::Structure() const
	{
		return StructureVersion;
	}

	// Raised when anything moves or is shown or hidden.
	uint32_t Scene::Movement() const
	{
		return MovementVersion;
	}

	void Scene::Moved()
	{
		MovementVersion++;
	}

	// Raised by every other change of a component's values.
	uint32_t Scene::Values() const
	{
		return ValuesVersion;
	}

	void Scene::Changed(Component& component)
	{
		component.Version++;
		ValuesVersion++;

		// What is drawn is grouped by mesh and material, so a change of those regroups it.
		const std::string type = component.Type();
		if (type == MeshComponent::TypeName || type == TerrainComponent::TypeName
			|| type == CollisionComponent::TypeName)
			StructureVersion++;
	}

	void Scene::Enlist(Component& component)
	{
		ByType[component.Type()].push_back(&component);
		StructureVersion++;
	}

	void Scene::Delist(Component& component)
	{
		std::vector<Component*>& list = ByType[component.Type()];
		const auto it = std::ranges::find(list, &component);

		if (it != list.end())
		{
			*it = list.back();
			list.pop_back();
		}
		StructureVersion++;
	}

	// With a "/" at the end it renames everything below that folder, and the source it came from.
	// The library stays as it is: this is for a scene whose assets are still to come.
	void Scene::Rename(const std::string& from, const std::string& to)
	{
		const auto rename = [&](std::string& id)
		{
			if (from.ends_with('/') ? id.starts_with(from) : id == from)
				id.replace(0, from.size(), to);
		};
		const auto renameSource = [&](std::string& id)
		{
			if (id + "/" == from)
				id = to.substr(0, to.size() - 1);
		};
		const std::function<void(json&)> renameAll = [&](json& values)
		{
			for (json& value : values)
			{
				if (value.is_string())
					rename(value.get_ref<std::string&>());
				else if (value.is_structured())
					renameAll(value);
			}
		};
		for (auto& [type, components] : ByType)
		{
			const ComponentType* known = ComponentTypes::Find(type);
			for (Component* component : components)
			{
				if (auto* unknown = dynamic_cast<UnknownComponent*>(component))
				{
					renameAll(unknown->Values);

					// Which of its texts name a source is not known; one that reads the same does.
					for (json& value : unknown->Values)
					{
						if (value.is_string())
							renameSource(value.get_ref<std::string&>());
					}
				}
				else if (known)
				{
					for (const Property& property : known->Properties)
					{
						if (property.Type == PropertyType::Asset)
							rename(*static_cast<std::string*>(property.Access(component->Object())));
						else if (property.Type == PropertyType::Pick || property.Type == PropertyType::Picks)
						{
							json values = Properties::Read(property, component->Object());
							renameAll(values);
							Properties::Write(property, component->Object(), values);
						}
						else if (property.NamesSource)
							renameSource(*static_cast<std::string*>(property.Access(component->Object())));
					}
				}
			}
		}
		std::map<std::string, json> edits;
		for (auto& [id, values] : MaterialEdits)
		{
			std::string name = id;
			rename(name);
			renameAll(values);
			edits[name] = std::move(values);
		}
		MaterialEdits = std::move(edits);
		for (SceneSource& source : Sources)
			renameSource(source.Id);
		ValuesVersion++;
	}

	bool Scene::Uses(const std::string& prefix) const
	{
		const auto within = [&](const std::string& text) { return text.starts_with(prefix) || text + "/" == prefix; };
		const std::function<bool(const json&)> names = [&](const json& values)
		{
			return std::ranges::any_of(values,
				[&](const json& value) {
					return value.is_string() ? within(value.get_ref<const std::string&>())
											 : value.is_structured() && names(value);
				});
		};
		for (const auto& [type, components] : ByType)
		{
			const ComponentType* known = ComponentTypes::Find(type);
			for (Component* component : components)
			{
				if (const auto* unknown = dynamic_cast<const UnknownComponent*>(component))
				{
					if (names(unknown->Values))
						return true;
				}
				else if (known
					&& std::ranges::any_of(known->Properties,
						[&](const Property& property)
						{
							if (property.Type == PropertyType::Pick || property.Type == PropertyType::Picks)
								return names(Properties::Read(property, component->Object()));
							return (property.Type == PropertyType::Asset || property.NamesSource)
								&& within(*static_cast<const std::string*>(property.Access(component->Object())));
						}))
					return true;
			}
		}
		return std::ranges::any_of(MaterialEdits,
			[&](const auto& edit) { return edit.first.starts_with(prefix) || names(edit.second); });
	}

	void Scene::Absorb(Scene& other)
	{
		for (const std::string& id : other.Library.Ids("Material"))
			MaterialsBefore.erase(id);

		Library.Merge(std::move(other.Library));
		Sources.insert(Sources.end(), other.Sources.begin(), other.Sources.end());
		MaterialEdits.insert(other.MaterialEdits.begin(), other.MaterialEdits.end());

		for (auto& [id, entity] : other.Entities)
		{
			entity->Owner = this;
			if (Entities.contains(id))
			{
				while (Entities.contains(NextId) || other.Entities.contains(NextId))
					NextId++;
				entity->Id = NextId++;
			}
			const EntityId kept = entity->Id;
			Entities.emplace(kept, std::move(entity));
		}
		Top.insert(Top.end(), other.Top.begin(), other.Top.end());
		for (auto& [type, components] : other.ByType)
		{
			if (const ComponentType* known = ComponentTypes::Find(type))
			{
				for (Component* component : components)
					Properties::Limit(known->Properties, component->Object());
			}
			std::vector<Component*>& list = ByType[type];
			list.insert(list.end(), components.begin(), components.end());
		}
		other.Entities.clear();
		other.Top.clear();
		other.ByType.clear();
		other.Sources.clear();
		other.MaterialEdits.clear();
		StructureVersion++;
		MovementVersion++;
	}

	static ComponentPtr CopyOf(const Component& part)
	{
		if (const auto* unknown = dynamic_cast<const UnknownComponent*>(&part))
			return ComponentPtr(new UnknownComponent(*unknown),
				ComponentDeleter{ [](Component* component) { delete component; } });

		const ComponentType* type = ComponentTypes::Find(part.Type());
		if (type && type->Copy)
			return ComponentPtr(type->Copy(part), ComponentDeleter{ type->Destroy });

		ComponentPtr copy = ComponentTypes::Create(part.Type());
		if (copy)
		{
			Properties::WriteAll(type->Properties, copy->Object(),
				Properties::ReadAll(type->Properties, part.Object()));
			copy->Enabled = part.Enabled;
		}
		return copy;
	}

	// The same entities under the same ids, with the same assets.
	Scope<Scene> Scene::Copy() const
	{
		auto copy = CreateScope<Scene>();
		copy->Name = Name;
		copy->Library.Share(Library);
		copy->Sources = Sources;
		copy->MaterialEdits = MaterialEdits;
		copy->MaterialsBefore = MaterialsBefore;

		Each(
			[&](Entity& entity)
			{
				Entity& made =
					copy->Create(entity.Name, entity.Above ? copy->Find(entity.Above->Id) : nullptr, entity.Id);
				made.Visible = entity.Visible;
				made.Locked = entity.Locked;
				made.Placed = entity.Placed;
				for (const ComponentPtr& part : entity.Parts)
					made.Add(CopyOf(*part));
			});
		copy->NextId = NextId;
		return copy;
	}

	// A copy of an entity, which may be of another scene, with everything below it.
	Entity& Scene::Plant(const Entity& from, Entity* parent)
	{
		Entity& made = Create(from.Name, parent);
		made.Visible = from.Visible;
		made.Locked = from.Locked;
		made.Placed = from.Placed;
		for (const ComponentPtr& part : from.Parts)
			made.Add(CopyOf(*part));
		for (const Entity* child : from.Below)
			Plant(*child, &made);
		return made;
	}

	void Scene::ApplyMaterialEdits()
	{
		const std::map<std::string, json> edits = MaterialEdits;
		for (const auto& [id, values] : edits)
			EditMaterial(id, values);
	}

	// Null or nothing takes the changes back.
	void Scene::EditMaterial(const std::string& id, const json& values)
	{
		const bool any = values.is_object() && (!values.empty() || id.starts_with(OwnPrefix));
		if (!any && id.starts_with(OwnPrefix))
		{
			Library.Remove(id);
			MaterialsBefore.erase(id);
			MaterialEdits.erase(id);
			ValuesVersion++;
			return;
		}
		Ref<Assets::Material> material = Library.FindMaterial(id);
		if (!material && any && id.starts_with(OwnPrefix))
		{
			material = Assets::Material::Create();
			material->Id = id;
			material->Name = id.substr(std::string_view(OwnPrefix).size());
			Library.Add(material);
		}
		if (material)
		{
			const std::span<const Property> properties = Assets::Material::Describe();
			const auto [before, first] = MaterialsBefore.try_emplace(id);

			if (first)
				before->second = Properties::ReadAll(properties, material.get());

			Properties::WriteAll(properties, material.get(), before->second);
			if (any)
				Properties::WriteAll(properties, material.get(), values);
			material->Version++;
		}
		if (any)
			MaterialEdits[id] = values;
		else
			MaterialEdits.erase(id);
		ValuesVersion++;
	}

	void Scene::Shelve(const std::string& plugin)
	{
		for (const auto& [id, entity] : Entities)
		{
			for (ComponentPtr& part : entity->Parts)
			{
				const ComponentType* type = ComponentTypes::Find(part->Type());
				if (!type || type->Plugin != plugin)
					continue;

				auto* kept = new UnknownComponent();
				kept->Name = type->Name;
				kept->Values = Properties::ReadChanged(type->Properties, part->Object(), type->Defaults->Object());
				kept->Enabled = part->Enabled;
				kept->Owner = entity.get();
				Delist(*part);
				part = ComponentPtr(kept, ComponentDeleter{ [](Component* component) { delete component; } });
				Enlist(*part);
			}
		}
	}

	void Scene::Unshelve()
	{
		for (const auto& [id, entity] : Entities)
		{
			for (ComponentPtr& part : entity->Parts)
			{
				const auto* kept = dynamic_cast<const UnknownComponent*>(part.get());
				const ComponentType* type = kept ? ComponentTypes::Find(kept->Name) : nullptr;

				if (!type)
					continue;

				ComponentPtr restored = ComponentTypes::Create(kept->Name);
				Properties::WriteAll(type->Properties, restored->Object(), kept->Values);
				restored->Enabled = kept->Enabled;
				restored->Owner = entity.get();
				Delist(*part);
				part = std::move(restored);
				Enlist(*part);
			}
		}
	}
}
