#include "Prefabs.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Plugins/Scene.hpp"

namespace IzEngine::Play
{
	// Its assets get names of their own, so that no two files can mean different things by the same one.
	Ref<World::Scene> PrefabStore::Read(const std::string& name, const std::filesystem::path& path)
	{
		const Ref<World::Scene> scene = CreateRef<World::Scene>();
		std::string error;
		std::vector<std::string> problems;
		if (!World::SceneFile::LoadFrom(*scene, path, error, problems))
			throw std::runtime_error(std::format("{} is no prefab: {}", name, error));

		const std::string own = World::Scene::OwnPrefix;
		scene->Rename(own, std::format("{}{}/", own, name));
		for (const World::SceneSource& source : std::vector(scene->Sources))
			scene->Rename(source.Id + "/", std::format("prefab/{}/{}/", name, source.Id));

		SourceReader reader(*scene);
		JobContext job;
		reader.Read(job);
		reader.Give(*scene);
		scene->ApplyMaterialEdits();

		problems.insert(problems.end(), reader.Missing.begin(), reader.Missing.end());
		for (const std::string& problem : problems)
			Log::WriteLine(Channel::Warning, "{}: {}", name, problem);

		// The sky of the scene that it comes into stays.
		for (World::Component* component : std::vector(scene->Of(World::EnvironmentComponent::TypeName)))
		{
			World::Entity& owner = *component->Owner;
			owner.Remove(component);
			if (owner.Components().empty() && owner.Children().empty())
				scene->Destroy(owner.Id);
		}
		return scene;
	}

	void PrefabStore::Give(const std::string& name, Ref<World::Scene> scene)
	{
		Stored[name] = { .Scene = std::move(scene), .Given = true };
	}

	const World::Scene& PrefabStore::Take(const std::string& name, World::Scene& into)
	{
		StoredPrefab& stored = Stored[name];
		if (stored.Scene && stored.LentTo == into.Serial)
			return *stored.Scene;

		if (!stored.Given)
		{
			std::filesystem::path path = Folder / name;
			if (!path.has_extension())
				path += ".iz";

			std::error_code code;
			const std::filesystem::file_time_type written = std::filesystem::last_write_time(path, code);
			if (code)
				throw std::runtime_error(std::format("there is no prefab {}", path.string()));

			if (!stored.Scene || stored.Written != written)
				stored = { Read(name, path), written };
		}

		for (const std::string& id : stored.Scene->Library.Ids())
		{
			if (!into.Library.Contains(id))
				into.Library.Add(stored.Scene->Library.FindAny(id));
		}
		stored.LentTo = into.Serial;
		return *stored.Scene;
	}

	size_t PrefabStore::Count() const
	{
		return Stored.size();
	}

	void PrefabStore::Clear()
	{
		Stored.clear();
	}
}
