#include "Prefabs.hpp"

#include "Engine/Assets/Shapes.hpp"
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
		Assets::Shapes::AddTo(scene->Library);
		scene->ApplyMaterialEdits();

		problems.insert(problems.end(), reader.Missing.begin(), reader.Missing.end());
		for (const std::string& problem : problems)
			Log::WriteLine(Channel::Warning, "{}: {}", name, problem);
		return scene;
	}

	// The sky of the scene that it comes into stays.
	static Ref<World::Scene> WithoutSky(const World::Scene& scene)
	{
		Ref<World::Scene> part = scene.Copy();
		for (World::Component* component : std::vector(part->Of(World::EnvironmentComponent::TypeName)))
		{
			World::Entity& owner = *component->Owner;
			owner.Remove(component);
			if (owner.Components().empty() && owner.Children().empty())
				part->Destroy(owner.Id);
		}
		return part;
	}

	void PrefabStore::Give(const std::string& name, Ref<World::Scene> scene)
	{
		Stored[name] = { .Scene = std::move(scene), .Given = true };
	}

	// All that was given. The files count again.
	void PrefabStore::TakeBack()
	{
		std::erase_if(Stored, [](const auto& stored) { return stored.second.Given; });
	}

	// As its file is now.
	StoredPrefab& PrefabStore::Find(const std::string& name)
	{
		if (const auto known = Stored.find(name); known != Stored.end() && known->second.Given)
			return known->second;

		std::filesystem::path path = Folder / name;
		if (!path.has_extension())
			path += ".iz";

		std::error_code code;
		const std::filesystem::file_time_type written = std::filesystem::last_write_time(path, code);
		if (code)
			throw std::runtime_error(std::format("there is no scene {}", path.string()));

		StoredPrefab& stored = Stored[name];
		if (!stored.Scene || stored.Written != written)
			stored = { .Scene = Read(name, path), .Written = written };
		return stored;
	}

	const World::Scene& PrefabStore::Take(const std::string& name, World::Scene& into)
	{
		if (const auto known = Stored.find(name);
			known != Stored.end() && known->second.Part && known->second.LentTo == into.Serial)
			return *known->second.Part;

		StoredPrefab& stored = Find(name);
		if (!stored.Part)
			stored.Part = WithoutSky(*stored.Scene);
		for (const std::string& id : stored.Part->Library.Ids())
		{
			if (!into.Library.Contains(id))
				into.Library.Add(stored.Part->Library.FindAny(id));
		}
		stored.LentTo = into.Serial;
		return *stored.Part;
	}

	// A scene that was cleared has none of the assets any more.
	void PrefabStore::Recall()
	{
		for (auto& [name, stored] : Stored)
			stored.LentTo = 0;
	}

	// A copy to play in.
	Scope<World::Scene> PrefabStore::Open(const std::string& name)
	{
		return Find(name).Scene->Copy();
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
