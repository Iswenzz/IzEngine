#include "Session.hpp"

#include "Engine/Assets/Shapes.hpp"

namespace IzEngine::Editor
{
	using nlohmann::json;
	using World::Entity;
	using World::EntityId;

	Entity& Session::Create(const std::string& name, const std::string& component)
	{
		BeginEdit(std::format("Add {}", name), {});
		Entity& entity = Current.Create(name);
		World::Transform place;

		place.Position = View.Position + View.Forward() * 5.0f;
		entity.SetLocal(place);

		if (!component.empty())
			entity.Add(component);

		Select({ entity.Id });
		EndEdit();
		return entity;
	}

	Entity& Session::CreateShape(const std::string& shape)
	{
		BeginEdit(std::format("Add {}", shape), {});
		Entity& entity = Create(shape, World::MeshComponent::TypeName);
		entity.Get<World::MeshComponent>()->Mesh = Assets::Shapes::Prefix + shape;
		Current.Changed(*entity.Find(World::MeshComponent::TypeName));
		EndEdit();
		return entity;
	}

	std::vector<EntityId> Session::TopSelected() const
	{
		return Topmost(Chosen);
	}

	std::vector<EntityId> Session::Topmost(const std::vector<EntityId>& entities) const
	{
		const std::unordered_set<EntityId> chosen(entities.begin(), entities.end());
		std::vector<EntityId> top;

		for (const EntityId id : entities)
		{
			bool below = false;
			for (const Entity* at = Current.Find(id); at && at->Parent() && !below; at = at->Parent())
				below = chosen.contains(at->Parent()->Id);
			if (!below)
				top.push_back(id);
		}
		return top;
	}

	std::vector<EntityId> Session::WithChildren(const std::vector<EntityId>& entities) const
	{
		std::vector<EntityId> all;
		std::unordered_set<EntityId> seen;
		std::vector<const Entity*> pending;

		for (const EntityId id : entities)
		{
			pending.push_back(Current.Find(id));
			while (!pending.empty())
			{
				const Entity* entity = pending.back();
				pending.pop_back();
				if (!entity || !seen.insert(entity->Id).second)
					continue;

				all.push_back(entity->Id);
				pending.insert(pending.end(), entity->Children().begin(), entity->Children().end());
			}
		}
		return all;
	}

	void Session::DeleteSelected()
	{
		const std::vector<EntityId> top = TopSelected();
		if (top.empty())
			return;

		BeginEdit("Delete", WithChildren(top));
		for (const EntityId id : top)
			Current.Destroy(id);

		Select({});
		EndEdit();
	}

	void Session::DuplicateSelected()
	{
		const std::vector<EntityId> top = TopSelected();
		if (top.empty())
			return;

		BeginEdit("Duplicate", {});
		std::vector<EntityId> fresh;
		std::vector<std::string> problems;

		for (const EntityId id : top)
		{
			Entity* source = Current.Find(id);
			const json saved = World::SceneFile::SaveEntities({ &source, 1 }, true);

			for (const Entity* entity :
				World::SceneFile::LoadEntities(Current, saved, source->Parent(), false, problems))
				fresh.push_back(entity->Id);
		}
		Select(fresh);
		EndEdit();
	}

	void Session::CopySelected()
	{
		const std::vector<EntityId> top = TopSelected();
		if (top.empty())
			return;

		std::vector<Entity*> entities;
		for (const EntityId id : top)
			entities.push_back(Current.Find(id));

		json saved = World::SceneFile::SaveEntities(entities, true);
		const std::unordered_set<EntityId> upper(top.begin(), top.end());

		for (json& item : saved)
		{
			const EntityId id = item["Id"].get<EntityId>();
			const Entity* entity = upper.contains(id) ? Current.Find(id) : nullptr;

			if (!entity || !entity->Parent())
				continue;

			const World::Transform place = World::Transform::FromMatrix(entity->World());
			item.erase("Parent");
			item["Position"] = { place.Position.x, place.Position.y, place.Position.z };
			item["Rotation"] = { place.Rotation.x, place.Rotation.y, place.Rotation.z, place.Rotation.w };
			item["Scale"] = { place.Scale.x, place.Scale.y, place.Scale.z };
		}
		Clipboard = saved.dump();
	}

	bool Session::CanPaste() const
	{
		return !Clipboard.empty();
	}

	void Session::Paste()
	{
		const json saved = json::parse(Clipboard, nullptr, false);
		if (!saved.is_array())
			return;

		BeginEdit("Paste", {});
		std::vector<EntityId> fresh;
		std::vector<std::string> problems;

		for (const Entity* entity : World::SceneFile::LoadEntities(Current, saved, nullptr, false, problems))
			fresh.push_back(entity->Id);

		Select(fresh);
		EndEdit();

		const std::vector<EntityId> all = WithChildren(fresh);
		const auto bare = std::ranges::count_if(all,
			[this](EntityId id)
			{
				const auto* shown = Current.Find(id)->Get<World::MeshComponent>();
				return shown && !shown->Mesh.empty() && !Current.Library.Contains(shown->Mesh);
			});
		if (bare)
			Notify(std::format("{} of the pasted entities show nothing: their mesh is not in this scene", bare), true);
	}

	void Session::GroupSelected()
	{
		const std::vector<EntityId> top = TopSelected();
		if (top.empty())
			return;

		BeginEdit("Group", top);
		Entity* above = Current.Find(top.front())->Parent();
		vec3 middle(0.0f);

		for (const EntityId id : top)
			middle += vec3(Current.Find(id)->World()[3]) / static_cast<float>(top.size());

		Entity& group = Current.Create("Group", above);
		group.SetWorld(glm::translate(mat4(1.0f), middle));
		for (const EntityId id : top)
			Current.Reparent(*Current.Find(id), &group);

		Select({ group.Id });
		EndEdit();
	}

	bool Session::Move(const std::vector<EntityId>& entities, EntityId parent, EntityId before)
	{
		BeginEdit("Move in the tree", entities);
		bool good = true;
		for (const EntityId id : entities)
		{
			Entity* entity = Current.Find(id);
			if (entity && id != before)
				good &= Current.Reparent(*entity, Current.Find(parent), Current.Find(before));
		}
		EndEdit();
		return good;
	}

	void Session::SetVisible(const std::vector<EntityId>& entities, bool visible)
	{
		BeginEdit(visible ? "Show" : "Hide", entities);
		for (const EntityId id : entities)
		{
			if (Entity* entity = Current.Find(id))
				entity->Visible = visible;
		}
		Current.Moved();
		EndEdit();
	}

	void Session::SetLocked(const std::vector<EntityId>& entities, bool locked)
	{
		BeginEdit(locked ? "Lock" : "Unlock", entities);
		for (const EntityId id : entities)
		{
			if (Entity* entity = Current.Find(id))
				entity->Locked = locked;
		}
		EndEdit();
	}

	void Session::Rename(EntityId id, const std::string& name)
	{
		Entity* entity = Current.Find(id);
		if (!entity || name.empty())
			return;

		BeginEdit("Rename", { id });
		entity->Name = name;
		EndEdit();
	}

	std::optional<Hit> Session::Trace(const vec3& from, const vec3& direction,
		const std::unordered_set<EntityId>& ignored) const
	{
		std::optional<Hit> nearest;
		const auto test = [&](const World::Component& component, const std::string& id)
		{
			const Entity& entity = *component.Owner;
			const Ref<Assets::Mesh> mesh = Current.Library.FindMesh(id);

			if (!mesh || !component.Enabled || ignored.contains(entity.Id) || !entity.IsShown())
				return;

			// In the mesh's own space, where a distance along the ray stays what it is in the world.
			const mat4 inverse = glm::inverse(entity.World());
			const vec3 o = inverse * vec4(from, 1.0f);
			const vec3 d = inverse * vec4(direction, 0.0f);
			const vec3 to = 1.0f / d;
			const vec3 low = (mesh->Box.Min - o) * to;
			const vec3 high = (mesh->Box.Max - o) * to;
			const vec3 first = glm::min(low, high);
			const vec3 last = glm::max(low, high);
			const float enter = std::max({ first.x, first.y, first.z, 0.0f });
			const float leave = std::min({ last.x, last.y, last.z });

			if (enter > leave * 1.0001f + 1e-4f || (nearest && enter > nearest->Distance))
				return;

			for (size_t i = 0; i + 2 < mesh->Indices.size(); i += 3)
			{
				const vec3& a = mesh->Vertices[mesh->Indices[i]].Position;
				const vec3 ab = mesh->Vertices[mesh->Indices[i + 1]].Position - a;
				const vec3 ac = mesh->Vertices[mesh->Indices[i + 2]].Position - a;
				const vec3 p = glm::cross(d, ac);
				const float area = glm::dot(ab, p);

				if (std::abs(area) < 1e-12f)
					continue;

				const vec3 s = o - a;
				const float u = glm::dot(s, p) / area;
				const vec3 q = glm::cross(s, ab);
				const float v = glm::dot(d, q) / area;

				if (u < 0.0f || v < 0.0f || u + v > 1.0f)
					continue;

				const float distance = glm::dot(ac, q) / area;
				if (distance > -1e-3f && (!nearest || distance < nearest->Distance))
					nearest = Hit{ entity.Id, distance };
			}
		};
		for (const World::Component* component : Current.Of(World::MeshComponent::TypeName))
		{
			const auto& shown = *static_cast<const World::MeshComponent*>(component->Object());
			if (!shown.Sky)
				test(*component, shown.Mesh);
		}
		for (const World::Component* component : Current.Of(World::TerrainComponent::TypeName))
			test(*component, static_cast<const World::TerrainComponent*>(component->Object())->Mesh);
		return nearest;
	}

	void Session::DropToFloor()
	{
		const std::vector<EntityId> top = TopSelected();
		const std::vector<EntityId> all = WithChildren(top);
		const std::unordered_set<EntityId> ignored(all.begin(), all.end());

		BeginEdit("Drop to floor", top);
		for (const EntityId id : top)
		{
			Entity& entity = *Current.Find(id);
			if (entity.Locked)
				continue;

			const Assets::Bounds box = Extent(id);
			mat4 world = entity.World();
			const vec3 foot = Assets::BoundsMath::Valid(box)
				? vec3((box.Min.x + box.Max.x) * 0.5f, box.Min.y, (box.Min.z + box.Max.z) * 0.5f)
				: vec3(world[3]);
			const std::optional<Hit> floor = Trace(foot, vec3(0.0f, -1.0f, 0.0f), ignored);

			if (!floor)
				continue;

			world[3].y -= floor->Distance;
			entity.SetWorld(world);
		}
		EndEdit();
	}

	void Session::EditMaterial(const std::string& id, const std::string& property, const json& value)
	{
		const auto it = Current.MaterialEdits.find(id);
		json values = it != Current.MaterialEdits.end() ? it->second : json::object();

		if (value.is_null())
			values.erase(property);
		else
			values[property] = value;

		BeginMaterialEdit(std::format("Edit {}", property), id);
		Current.EditMaterial(id, values);
		EndEdit();
	}

	std::string Session::NewMaterial(const std::string& base)
	{
		const Ref<Assets::Material> source = Current.Library.FindMaterial(base);
		const std::string stem = std::string(World::Scene::OwnPrefix) + (source ? source->Name : "Material");
		std::string id = stem;

		for (int i = 2; Current.Library.Contains(id); i++)
			id = std::format("{} {}", stem, i);

		json values = json::object();
		if (source)
		{
			const Ref<Assets::Material> plain = Assets::Material::Create();
			values = Properties::ReadChanged(Assets::Material::Describe(), source.get(), plain.get());
		}
		BeginMaterialEdit("New material", id);
		Current.EditMaterial(id, values);
		EndEdit();
		return id;
	}
}
