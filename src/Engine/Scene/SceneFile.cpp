#include "Scene.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::World
{
	using nlohmann::json;

	constexpr size_t MaxFileBytes = size_t(1) << 30;
	constexpr int MaxDepth = 32;
	constexpr size_t MaxNameLength = 4096;

	static json ToJson(const vec3& value)
	{
		return { value.x, value.y, value.z };
	}

	static bool ReadNumbers(const json& object, const char* key, float* out, size_t count)
	{
		const auto it = object.find(key);
		if (it == object.end())
			return true;
		if (!it->is_array() || it->size() != count)
			return false;

		float numbers[4] = {};
		for (size_t i = 0; i < count; i++)
		{
			if (!(*it)[i].is_number())
				return false;

			numbers[i] = (*it)[i].get<float>();
			if (!std::isfinite(numbers[i]))
				return false;
		}
		std::copy_n(numbers, count, out);
		return true;
	}

	static std::string ReadText(const json& object, const char* key, const std::string& fallback = {})
	{
		const auto it = object.find(key);
		if (it == object.end() || !it->is_string())
			return fallback;

		std::string text = it->get<std::string>();
		if (text.size() > MaxNameLength)
			text.resize(MaxNameLength);
		return text;
	}

	static bool ReadBool(const json& object, const char* key, bool fallback)
	{
		const auto it = object.find(key);
		return it != object.end() && it->is_boolean() ? it->get<bool>() : fallback;
	}

	static uint64_t ReadId(const json& object, const char* key)
	{
		const auto it = object.find(key);
		return it != object.end() && it->is_number_unsigned() ? it->get<uint64_t>() : 0;
	}

	static json SaveComponent(const Component& component)
	{
		json out = { { "Type", component.Type() } };
		if (!component.Enabled)
			out["Enabled"] = false;
		if (const auto* unknown = dynamic_cast<const UnknownComponent*>(&component))
		{
			out["Values"] = unknown->Values;
			return out;
		}
		if (const ComponentType* type = ComponentTypes::Find(component.Type()))
			out["Values"] = Properties::ReadChanged(type->Properties, component.Object(), type->Defaults->Object());
		return out;
	}

	static json SaveOne(const Entity& entity)
	{
		json out = { { "Id", entity.Id }, { "Name", entity.Name } };
		if (entity.Parent())
			out["Parent"] = entity.Parent()->Id;
		if (!entity.Visible)
			out["Visible"] = false;
		if (entity.Locked)
			out["Locked"] = true;

		const Transform& place = entity.Local();
		if (place.Position != vec3(0.0f))
			out["Position"] = ToJson(place.Position);
		if (place.Rotation != glm::quat(1.0f, 0.0f, 0.0f, 0.0f))
			out["Rotation"] = { place.Rotation.x, place.Rotation.y, place.Rotation.z, place.Rotation.w };
		if (place.Scale != vec3(1.0f))
			out["Scale"] = ToJson(place.Scale);

		json parts = json::array();
		for (const ComponentPtr& part : entity.Components())
			parts.push_back(SaveComponent(*part));
		if (!parts.empty())
			out["Components"] = std::move(parts);
		return out;
	}

	json SceneFile::SaveEntities(std::span<Entity* const> entities, bool children)
	{
		json list = json::array();
		std::set<const Entity*> saved;

		for (const Entity* root : entities)
		{
			std::vector<const Entity*> pending = { root };
			while (!pending.empty())
			{
				const Entity* entity = pending.back();
				pending.pop_back();
				if (!saved.insert(entity).second)
					continue;

				list.push_back(SaveOne(*entity));
				if (children)
					pending.insert(pending.end(), entity->Children().rbegin(), entity->Children().rend());
			}
		}
		return list;
	}

	static void LoadComponent(Entity& entity, const json& part, std::vector<std::string>& problems)
	{
		const std::string name = part.is_object() ? ReadText(part, "Type") : std::string();
		if (name.empty())
		{
			problems.push_back(std::format("{}: a component without a type", entity.Name));
			return;
		}
		const auto values = part.find("Values");
		const ComponentType* type = ComponentTypes::Find(name);
		Component* added = nullptr;

		if (type)
		{
			if (type->Single && entity.Find(name))
			{
				problems.push_back(std::format("{}: a second {}", entity.Name, name));
				return;
			}
			added = entity.Add(name);
			if (added && values != part.end())
			{
				for (const std::string& refused : Properties::WriteAll(type->Properties, added->Object(), *values))
					problems.push_back(std::format("{}: {}.{} is not usable", entity.Name, name, refused));
			}
		}
		else
		{
			auto* kept = new UnknownComponent();
			kept->Name = name;
			if (values != part.end() && values->is_object())
				kept->Values = *values;

			added = entity.Add(ComponentPtr(kept, ComponentDeleter{ [](Component* component) { delete component; } }));
			Log::WriteLine(Channel::Warning, "{}: no plugin knows the component {}; it is kept as it is", entity.Name,
				name);
		}
		if (added)
			added->Enabled = ReadBool(part, "Enabled", true);
	}

	// Components of the same types in the same order keep their objects, so what is built from them is only renewed.
	static bool UpdateComponents(Entity& entity, const json& parts)
	{
		const std::span<const ComponentPtr> present = entity.Components();
		if (present.size() != parts.size())
			return false;

		for (size_t i = 0; i < parts.size(); i++)
		{
			if (!parts[i].is_object() || ReadText(parts[i], "Type") != present[i]->Type()
				|| !ComponentTypes::Find(present[i]->Type()))
				return false;
		}
		for (size_t i = 0; i < parts.size(); i++)
		{
			Component& component = *present[i];
			if (SaveComponent(component) == parts[i])
				continue;

			const ComponentType& type = *ComponentTypes::Find(component.Type());
			Properties::WriteAll(type.Properties, component.Object(),
				Properties::ReadAll(type.Properties, type.Defaults->Object()));
			if (const auto values = parts[i].find("Values"); values != parts[i].end())
				Properties::WriteAll(type.Properties, component.Object(), *values);

			component.Enabled = ReadBool(parts[i], "Enabled", true);
			entity.Scene()->Changed(component);
		}
		return true;
	}

	void SceneFile::ApplyEntity(Entity& entity, const json& item, std::vector<std::string>& problems)
	{
		entity.Name = ReadText(item, "Name", "Entity");
		entity.Locked = ReadBool(item, "Locked", false);

		const bool visible = ReadBool(item, "Visible", true);
		if (entity.Visible != visible)
		{
			entity.Visible = visible;
			entity.Scene()->Moved();
		}
		Transform place;
		float rotation[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
		bool good = ReadNumbers(item, "Position", &place.Position.x, 3);

		good &= ReadNumbers(item, "Rotation", rotation, 4);
		good &= ReadNumbers(item, "Scale", &place.Scale.x, 3);
		place.Rotation = glm::quat(rotation[3], rotation[0], rotation[1], rotation[2]);

		const float length = glm::length(place.Rotation);
		if (!good || length < 1e-6f)
		{
			problems.push_back(std::format("{}: its place is not usable", entity.Name));
			place = {};
		}
		else if (std::abs(length - 1.0f) > 1e-4f)
			place.Rotation = place.Rotation / length;
		if (!(entity.Local() == place))
			entity.SetLocal(place);

		static const json none = json::array();
		const auto found = item.find("Components");
		const json& parts = found != item.end() && found->is_array() ? *found : none;

		if (UpdateComponents(entity, parts))
			return;

		while (!entity.Components().empty())
			entity.Remove(entity.Components().back().get());

		for (const json& part : parts)
			LoadComponent(entity, part, problems);
	}

	// Faults it can live with are added to problems.
	std::vector<Entity*> SceneFile::LoadEntities(Scene& scene, const json& list, Entity* parent, bool keepIds,
		std::vector<std::string>& problems)
	{
		std::vector<Entity*> roots;
		if (!list.is_array())
		{
			problems.push_back("the entities are not a list");
			return roots;
		}
		std::unordered_map<uint64_t, Entity*> loaded;
		for (const json& item : list)
		{
			if (!item.is_object())
			{
				problems.push_back("an entity that is not an object");
				continue;
			}
			const uint64_t id = ReadId(item, "Id");
			const uint64_t above = ReadId(item, "Parent");
			Entity* owner = parent;

			if (above)
			{
				const auto it = loaded.find(above);
				if (it != loaded.end())
					owner = it->second;
				else if (Entity* outside = keepIds ? scene.Find(above) : nullptr)
					owner = outside;
				else if (!loaded.empty() && keepIds)
					problems.push_back(std::format("entity {}: its parent {} is not there", id, above));
			}
			Entity& entity = scene.Create(ReadText(item, "Name", "Entity"), owner, keepIds ? id : 0);
			if (id && !loaded.emplace(id, &entity).second)
				problems.push_back(std::format("two entities have the id {}", id));
			if (owner == parent)
				roots.push_back(&entity);
			ApplyEntity(entity, item, problems);
		}
		return roots;
	}

	// What lies beside the scene or below it is named from there, so the folder can be moved as a whole.
	static std::string PathFrom(const std::filesystem::path& folder, const std::string& path)
	{
		const std::filesystem::path given(path);
		if (folder.empty() || !given.is_absolute())
			return path;

		const std::filesystem::path below = given.lexically_normal().lexically_relative(folder);
		return below.empty() || below == "." || *below.begin() == ".." ? path : below.generic_string();
	}

	std::string SceneFile::Save(const Scene& scene, const std::filesystem::path& folder)
	{
		json out = { { "IzScene", Version }, { "Name", scene.Name } };
		out["Sources"] = json::array();
		for (const SceneSource& source : scene.Sources)
			out["Sources"].push_back({ { "Id", source.Id }, { "Importer", source.Importer },
				{ "Path", PathFrom(folder, source.Path) }, { "Options", source.Options } });

		out["Materials"] = json::object();
		for (const auto& [id, values] : scene.MaterialEdits)
			out["Materials"][id] = values;

		out["Entities"] = SaveEntities(scene.Roots(), true);
		return out.dump(1, '\t', false, json::error_handler_t::replace) + '\n';
	}

	// Leaves the scene untouched when it returns false.
	bool SceneFile::Load(Scene& scene, const std::string& text, std::string& error, std::vector<std::string>& problems)
	{
		if (text.size() > MaxFileBytes)
		{
			error = "the file is larger than a scene can be";
			return false;
		}
		bool deep = false;
		const json file = json::parse(
			text,
			[&](int depth, json::parse_event_t, json&)
			{
				deep |= depth > MaxDepth;
				return !deep;
			},
			false);

		if (deep || file.is_discarded() || !file.is_object())
		{
			error = deep ? "the file is nested too deeply" : "the file is not a scene";
			return false;
		}
		const auto version = file.find("IzScene");
		if (version == file.end() || !version->is_number_integer())
		{
			error = "the file is not a scene";
			return false;
		}
		if (version->get<int64_t>() < 1 || version->get<int64_t>() > Version)
		{
			error = std::format("the scene is version {} and this program reads up to {}", version->get<int64_t>(),
				Version);
			return false;
		}
		const auto entities = file.find("Entities");
		if (entities == file.end() || !entities->is_array())
		{
			error = "the file has no entities";
			return false;
		}
		scene.Clear();
		scene.Name = ReadText(file, "Name", "Untitled");

		if (const auto sources = file.find("Sources"); sources != file.end() && sources->is_array())
		{
			for (const json& item : *sources)
			{
				if (!item.is_object())
					continue;

				SceneSource source{ ReadText(item, "Id"), ReadText(item, "Importer"), ReadText(item, "Path") };
				if (const auto options = item.find("Options"); options != item.end() && options->is_object())
					source.Options = *options;
				if (source.Id.empty() || source.Importer.empty())
					problems.push_back("a source without an id or an importer");
				else
					scene.Sources.push_back(std::move(source));
			}
		}
		if (const auto materials = file.find("Materials"); materials != file.end() && materials->is_object())
		{
			for (const auto& [id, values] : materials->items())
			{
				if (values.is_object())
					scene.MaterialEdits[id] = values;
			}
		}
		LoadEntities(scene, *entities, nullptr, true, problems);
		return true;
	}

	// Another file may go by the same extension; a scene is told by its first character.
	bool SceneFile::IsScene(const std::filesystem::path& path)
	{
		std::ifstream file(path, std::ios::binary);
		char first = 0;
		return file >> first && first == '{';
	}

	static std::string PathBeside(const std::filesystem::path& folder, const std::string& path)
	{
		const std::filesystem::path given(path);
		if (path.empty() || given.is_absolute() || given.has_root_name())
			return path;

		std::error_code code;
		const std::filesystem::path whole = (folder / given).lexically_normal();
		return std::filesystem::exists(whole, code) ? whole.string() : path;
	}

	static std::filesystem::path FolderOf(const std::filesystem::path& file)
	{
		std::error_code code;
		return std::filesystem::absolute(file, code).lexically_normal().parent_path();
	}

	bool SceneFile::SaveTo(const Scene& scene, const std::filesystem::path& path, std::string& error)
	{
		// Written aside first, so a crash or a full disk halfway through leaves the last good file.
		const std::filesystem::path pending = std::filesystem::path(path).concat(".saving");
		{
			std::ofstream file(pending, std::ios::binary | std::ios::trunc);
			const std::string text = Save(scene, FolderOf(path));

			file.write(text.data(), static_cast<std::streamsize>(text.size()));
			file.flush();

			if (!file)
			{
				error = std::format("could not write {}", pending.string());
				return false;
			}
		}
		std::error_code code;
		std::filesystem::rename(pending, path, code);
		if (code)
			error = std::format("could not replace {}: {}", path.string(), code.message());
		return !code;
	}

	bool SceneFile::LoadFrom(Scene& scene, const std::filesystem::path& path, std::string& error,
		std::vector<std::string>& problems)
	{
		std::error_code code;
		const uintmax_t size = std::filesystem::file_size(path, code);

		if (code || size > MaxFileBytes)
		{
			error = code ? std::format("could not open {}: {}", path.string(), code.message())
						 : std::string("the file is larger than a scene can be");
			return false;
		}
		std::ifstream file(path, std::ios::binary);
		std::string text(static_cast<size_t>(size), '\0');

		file.read(text.data(), static_cast<std::streamsize>(size));
		if (!file)
		{
			error = std::format("could not read {}", path.string());
			return false;
		}
		if (!Load(scene, text, error, problems))
			return false;

		for (SceneSource& source : scene.Sources)
			source.Path = PathBeside(FolderOf(path), source.Path);
		return true;
	}
}
