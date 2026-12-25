#include "Session.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/System/Environment.hpp"
#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Core/System/System.hpp"
#include "Engine/Core/Utils/StringUtils.hpp"

namespace IzEngine::Editor
{
	using nlohmann::json;
	using World::Entity;
	using World::EntityId;

	void Session::Shelve(const std::string& plugin)
	{
		Current.Shelve(plugin);
		for (const std::weak_ptr<World::Scene>& coming : Coming)
		{
			if (const Ref<World::Scene> scene = coming.lock())
				scene->Shelve(plugin);
		}
	}

	void Session::Unshelve()
	{
		Current.Unshelve();
		for (const std::weak_ptr<World::Scene>& coming : Coming)
		{
			if (const Ref<World::Scene> scene = coming.lock())
				scene->Unshelve();
		}
	}

	void Session::AddShapes(World::Scene& scene)
	{
		using Assets::Shapes;
		const std::string prefix = ShapePrefix;

		if (scene.Library.Contains(prefix + "Cube"))
			return;

		const std::string material = prefix + "Default";
		const Ref<Assets::Material> plain = Assets::Material::Create();

		plain->Id = material;
		plain->Name = "Default";
		plain->Color = vec4(0.72f, 0.72f, 0.72f, 1.0f);
		scene.Library.Add(plain);
		scene.Library.Add(Shapes::Cube(prefix + "Cube", 1.0f, material));
		scene.Library.Add(Shapes::Sphere(prefix + "Sphere", 0.5f, 32, material));
		scene.Library.Add(Shapes::Plane(prefix + "Plane", 1.0f, material));
	}

	void Session::Replace(World::Scene& fresh)
	{
		Painter->Forget();
		DropAutosave();
		Recovered.reset();
		Chosen.clear();
		Current.Clear();
		Current.Name = fresh.Name;
		Current.Absorb(fresh);
		Brought = Current.Sources;
		AddShapes(Current);
		Current.ApplyMaterialEdits();
		ClearPast();

		if (SceneReplaced)
			SceneReplaced();
	}

	void Session::Join(World::Scene& scene, const std::string& label)
	{
		if (Current.Environment())
		{
			for (World::Component* component : std::vector(scene.Of(World::EnvironmentComponent::TypeName)))
				component->Owner->Remove(component);
		}
		BeginEdit(label, {});
		for (const auto& [id, values] : scene.MaterialEdits)
		{
			BeginMaterialEdit(label, id);
			EndEdit();
		}
		std::unordered_set<const Entity*> known;
		Current.Each([&](Entity& entity) { known.insert(&entity); });
		std::erase_if(Brought, [&](const World::SceneSource& source)
			{ return std::ranges::contains(scene.Sources, source.Id, &World::SceneSource::Id); });
		Brought.insert(Brought.end(), scene.Sources.begin(), scene.Sources.end());
		Current.Absorb(scene);
		Current.ApplyMaterialEdits();

		std::vector<EntityId> fresh;
		for (const Entity* root : Current.Roots())
		{
			if (!known.contains(root))
				fresh.push_back(root->Id);
		}
		Select(fresh);
		EndEdit();
	}

	void Session::KeepSources()
	{
		for (const World::SceneSource& source : Brought)
		{
			if (!std::ranges::contains(Current.Sources, source.Id, &World::SceneSource::Id)
				&& Current.Uses(source.Id + "/"))
				Current.Sources.push_back(source);
		}
	}

	void Session::CallOff()
	{
		Wanted++;
		Waiting.clear();

		if (!Reading)
			return;

		Reading->Cancel();
		Cancelled++;
	}

	void Session::Expect(const Ref<World::Scene>& scene)
	{
		std::erase_if(Coming, [](const std::weak_ptr<World::Scene>& coming) { return coming.expired(); });
		Coming.push_back(scene);
	}

	// Files are read one after another, so that each finds the scene as the ones before it left it.
	void Session::TakeTurn(bool add, const std::function<void(uint64_t since)>& start)
	{
		if (!add)
			CallOff();

		const uint64_t since = Steps.Mark();
		if (Reading)
			Waiting.push_back([start, since] { start(since); });
		else
			start(since);
	}

	void Session::NextTurn()
	{
		while (!Reading && !Waiting.empty())
		{
			const std::function<void()> start = std::move(Waiting.front());
			Waiting.pop_front();
			start();
		}
	}

	void Session::TakePlace(const Ref<World::Scene>& scene, const std::filesystem::path& file, uint64_t since,
		const std::optional<LeftWork>& left)
	{
		const auto replace = [this, scene, file, left]
		{
			Replace(*scene);
			File = file;
			FrameStart();

			if (left)
			{
				Recovered = left;
				SavedMark = UINT64_MAX;
			}
		};
		EndEdits();
		if (Steps.Mark() == since || !IsChanged() || !AskUnsaved)
		{
			replace();
			return;
		}
		Expect(scene);
		AskUnsaved(
			[this, replace, file, left, rest = std::exchange(Waiting, {})]
			{
				// Once it is saved over the very file that was read, what is open is the newer of the two.
				if (left || file.empty() || file != File || IsChanged())
					replace();

				Waiting.insert(Waiting.begin(), rest.begin(), rest.end());
				NextTurn();
			},
			[this, wanted = Wanted] { return wanted == Wanted; });
	}

	void Session::NewScene()
	{
		CallOff();
		World::Scene fresh;
		World::Entity& light = fresh.Create("Environment");

		light.Add<World::EnvironmentComponent>();
		Replace(fresh);
		File.clear();
		FrameStart();
	}

	void Session::Tell(const std::filesystem::path& path, const std::vector<std::string>& problems)
	{
		for (const std::string& problem : problems)
			Log::WriteLine(Channel::Warning, "{}: {}", path.filename().string(), problem);
		if (!problems.empty())
			Notify(
				std::format("{} is damaged: {}{}", path.filename().string(), problems.front(),
					problems.size() > 1 ? std::format(" (and {} more, in the Output Log)", problems.size() - 1) : ""),
				true);
	}

	void Session::Open(const std::filesystem::path& path, bool add)
	{
		const Importer* importer = Importer::For(path);
		if (StringUtils::ToLower(path.extension().string()) != ".iz" || (importer && !World::SceneFile::IsScene(path)))
		{
			if (!importer)
			{
				Notify(std::format("Nothing here opens {}", path.filename().string()), true);
				return;
			}
			ImportRequest request;
			request.Path = path.string();
			Import(importer->Name, std::move(request), add);
			return;
		}
		const Ref<World::Scene> scene = CreateRef<World::Scene>();
		std::string error;
		std::vector<std::string> problems;

		if (!World::SceneFile::LoadFrom(*scene, path, error, problems))
		{
			Notify(std::format("Could not open {}: {}", path.filename().string(), error), true);
			return;
		}
		Tell(path, problems);
		Expect(scene);
		TakeTurn(add, [this, scene, path, add](uint64_t since) { StartOpen(scene, path, add, {}, since); });
	}

	void Session::MakeRoom(World::Scene& scene) const
	{
		std::erase_if(scene.Sources,
			[this](const World::SceneSource& source) { return std::ranges::contains(Current.Sources, source); });
		for (const World::SceneSource& source : std::vector(scene.Sources))
		{
			const auto taken = [&](const std::string& id)
			{
				return std::ranges::contains(Current.Sources, id, &World::SceneSource::Id)
					|| (id != source.Id && std::ranges::contains(scene.Sources, id, &World::SceneSource::Id));
			};
			std::string name = source.Id;

			for (int i = 2; taken(name); i++)
				name = std::format("{}-{}", source.Id, i);
			if (name != source.Id)
				scene.Rename(source.Id + "/", name + "/");
		}
		for (const auto& [id, values] : std::map(scene.MaterialEdits))
		{
			const auto same = Current.MaterialEdits.find(id);
			if (!id.starts_with(World::Scene::OwnPrefix) || same == Current.MaterialEdits.end()
				|| same->second == values)
				continue;

			std::string name = id;
			for (int i = 2; Current.MaterialEdits.contains(name) || scene.MaterialEdits.contains(name); i++)
				name = std::format("{} {}", id, i);
			scene.Rename(id, name);
		}
	}

	// The file holds only the entities; what they show is imported again from its sources first.
	void Session::StartOpen(const Ref<World::Scene>& scene, const std::filesystem::path& path, bool add,
		const std::optional<LeftWork>& left, uint64_t since)
	{
		struct Work
		{
			std::vector<std::pair<Importer*, ImportRequest>> Imports;
			std::vector<std::string> Missing;
			World::Scene Assets;
		};
		const Ref<Work> work = CreateRef<Work>();

		if (add)
			MakeRoom(*scene);

		std::set<std::string> plugins;
		for (const World::SceneSource& source : scene->Sources)
		{
			Importer* importer = Registry::Find<Importer>(source.Importer);
			if (!importer)
			{
				Notify(std::format("{} needs the importer {}, which no loaded plugin brings", path.filename().string(),
						   source.Importer),
					true);
				continue;
			}
			for (const Registered<Importer>& entry : Registry::All<Importer>())
			{
				if (entry.Item == importer)
					plugins.insert(entry.Plugin);
			}
			work->Imports.emplace_back(importer, ImportRequest{ source.Path, source.Options, source.Id });
		}
		for (const World::ComponentType* type : World::ComponentTypes::All())
		{
			if (!type->Plugin.empty() && !scene->Of(type->Name).empty())
				plugins.insert(type->Plugin);
		}
		Reading = Jobs::Start({
			.Name = std::format("Open {}", path.filename().string()),
			.Plugins = { plugins.begin(), plugins.end() },
			.Work =
				[work](JobContext& job)
			{
				for (const auto& [importer, request] : work->Imports)
				{
					World::Scene part;
					try
					{
						importer->Import(request, part, job);
					}
					catch (const std::exception& e)
					{
						if (job.IsCancelled())
							throw;

						work->Missing.push_back(std::format("{}: {}", request.Path, e.what()));
					}
					work->Assets.Library.Merge(std::move(part.Library));
				}
			},
			.Done =
				[this, work, scene, path, add, left, since, wanted = Wanted](JobState state, const std::string& error)
			{
				Reading.reset();
				if (state == JobState::Failed)
					work->Missing.push_back(error);

				for (const std::string& missing : work->Missing)
					Notify(std::format("{}: a source could not be read: {}", path.filename().string(), missing), true);
				if (state == JobState::Cancelled)
					Cancelled += wanted == Wanted;
				else
				{
					scene->Library.Merge(std::move(work->Assets.Library));
					if (add)
						Join(*scene, std::format("Add {}", path.filename().string()));
					else
						TakePlace(scene, path, since, left);
				}
				NextTurn();
			},
		});
	}

	void Session::OpenImport(const std::string& importer, const ImportRequest& request, bool add)
	{
		const auto action = [this, importer, request, add] { Import(importer, request, add); };
		if (!add && IsChanged() && AskUnsaved)
			AskUnsaved(action, {});
		else
			action();
	}

	std::string Session::SourceName(std::string wish, bool add) const
	{
		std::ranges::replace_if(
			wish, [](unsigned char c) { return !std::isalnum(c) && c != '-' && c != '_' && c != '.'; }, '_');
		if (wish.empty())
			wish = "import";

		std::set<std::string> taken = { "engine", "scene" };
		for (const World::SceneSource& source : Current.Sources)
		{
			if (add)
				taken.insert(source.Id);
		}
		std::string name = wish;
		for (int i = 2; taken.contains(name); i++)
			name = std::format("{}-{}", wish, i);
		return name;
	}

	void Session::Import(const std::string& importer, ImportRequest request, bool add)
	{
		TakeTurn(add, [this, importer, request = std::move(request), add](uint64_t since)
			{ StartImport(importer, request, add, since); });
	}

	void Session::StartImport(const std::string& name, ImportRequest request, bool add, uint64_t since)
	{
		Importer* importer = Registry::Find<Importer>(name);
		if (!importer)
		{
			Notify(std::format("There is no importer {}", name), true);
			return;
		}
		std::string plugin;
		for (const Registered<Importer>& entry : Registry::All<Importer>())
		{
			if (entry.Item == importer)
				plugin = entry.Plugin;
		}
		const std::string label = std::filesystem::path(request.Path).filename().string();
		request.Prefix =
			SourceName(request.Prefix.empty() ? std::filesystem::path(label).stem().string() : request.Prefix, add);
		const Ref<World::Scene> scene = CreateRef<World::Scene>();
		Reading = Jobs::Start({
			.Name = std::format("Import {}", label.empty() ? name : label),
			.Plugins = { plugin },
			.Work = [importer, request, scene](JobContext& job) { importer->Import(request, *scene, job); },
			.Done =
				[this, scene, request, name, label, add, since, wanted = Wanted](JobState state,
					const std::string& error)
			{
				Reading.reset();
				if (state == JobState::Failed)
					Notify(std::format("Could not import {}: {}", label, error), true);
				if (state == JobState::Cancelled)
					Cancelled += wanted == Wanted;
				if (state == JobState::Done)
				{
					if (scene->Sources.empty())
						scene->Sources.push_back({ request.Prefix, name, request.Path, request.Options });
					if (add)
						Join(*scene, std::format("Import {}", label));
					else
						TakePlace(scene, {}, since);
				}
				NextTurn();
			},
		});
	}

	bool Session::CanReload() const
	{
		// Several sources and no file: only the scene itself knows how they were put together.
		return !File.empty() || Current.Sources.size() == 1;
	}

	void Session::Reload()
	{
		if (!File.empty())
			Open(std::filesystem::path(File));
		else if (CanReload())
		{
			const World::SceneSource source = Current.Sources.front();
			Import(source.Importer, { source.Path, source.Options, source.Id }, false);
		}
	}

	void Session::Export(const std::string& name, const ExportRequest& request)
	{
		Exporter* exporter = Registry::Find<Exporter>(name);
		if (!exporter)
		{
			Notify(std::format("There is no exporter {}", name), true);
			return;
		}
		if (const std::string refusal = exporter->Refusal(Current); !refusal.empty())
		{
			Notify(std::format("Cannot export: {}", refusal), true);
			return;
		}
		std::string plugin;
		for (const Registered<Exporter>& entry : Registry::All<Exporter>())
		{
			if (entry.Item == exporter)
				plugin = entry.Plugin;
		}
		const std::string path = request.Path.string();
		Jobs::Start({
			.Name = std::format("Export {}", exporter->Label),
			.Plugins = { plugin },
			.Work = exporter->Begin(Current, request),
			.Done =
				[this, path](JobState state, const std::string& error)
			{
				if (state == JobState::Done)
					Notify(std::format("Exported to {}", path));
				else if (state == JobState::Failed)
					Notify(std::format("The export failed: {}", error), true);
				else
				{
					Cancelled++;
					Log::WriteLine("The export to {} was cancelled", path);
				}
			},
		});
	}

	bool Session::Save(const std::filesystem::path& path)
	{
		std::string error;
		std::error_code code;

		if (const uintmax_t size = std::filesystem::file_size(path, code);
			!code && size > 0 && !World::SceneFile::IsScene(path))
		{
			Notify(std::format("Could not save: {} is another kind of file, choose another name", path.string()), true);
			return false;
		}
		if (!World::SceneFile::SaveTo(Current, path, error))
		{
			Notify(std::format("Could not save: {}", error), true);
			return false;
		}
		DropAutosave();
		File = path;
		SavedMark = Steps.Mark();

		if (Recovered)
			Discard(*Recovered);

		Recovered.reset();
		return true;
	}

	std::filesystem::path Session::HomeFolder()
	{
		return Environment::Data() / "IzEditor";
	}

	// Named after the process too: two Editors with a new scene each must not share one copy.
	std::filesystem::path Session::AutosaveFile() const
	{
		return Project / "Autosave"
			/ std::format("{}.{}.iz", File.empty() ? "Untitled" : File.stem().string(), System::ProcessId());
	}

	void Session::DropAutosave() const
	{
		std::error_code code;
		std::filesystem::remove(AutosaveFile(), code);
		std::filesystem::path note = AutosaveFile();
		std::filesystem::remove(note.replace_extension(".json"), code);
	}

	void Session::Autosave()
	{
		LastAutosave = std::chrono::steady_clock::now();
		if (Project.empty() || !IsChanged() || Steps.Mark() == AutosavedMark)
			return;

		std::error_code code;
		std::filesystem::create_directories(AutosaveFile().parent_path(), code);
		std::string error;
		if (!World::SceneFile::SaveTo(Current, AutosaveFile(), error))
		{
			Notify(std::format("Autosave failed: {}", error), true);
			return;
		}
		AutosavedMark = Steps.Mark();
		std::filesystem::path note = AutosaveFile();
		std::ofstream(note.replace_extension(".json"), std::ios::binary | std::ios::trunc)
			<< json{ { "process", System::ProcessId() }, { "file", File.string() } }.dump(-1, ' ', false,
				   json::error_handler_t::replace);
		AutosaveCost = std::chrono::duration<double>(std::chrono::steady_clock::now() - LastAutosave).count();
	}

	void Session::Leave()
	{
		// Set first: where no new copy can be written, the older one stays.
		Leaving = true;
		EndEdits();
		Leaving = IsChanged();
		Autosave();
	}

	std::vector<LeftWork> Session::FindLeftWork() const
	{
		std::vector<LeftWork> found;
		std::error_code code;

		for (const auto& entry : std::filesystem::directory_iterator(Project / "Autosave", code))
		{
			if (entry.path().extension() != ".json")
				continue;

			std::ifstream file(entry.path(), std::ios::binary);
			const json note = json::parse(file, nullptr, false);
			LeftWork left;

			left.Copy = entry.path();
			left.Copy.replace_extension(".iz");

			if (!note.is_object() || !std::filesystem::exists(left.Copy, code))
				continue;

			left.Written =
				std::chrono::clock_cast<std::chrono::system_clock>(std::filesystem::last_write_time(left.Copy, code));

			// The number may belong to another program by now, but only to one that started after the copy was written.
			if (const auto since = System::RunningSince(Setting(note, "process", 0u)); since && *since <= left.Written)
				continue;

			left.File = Setting(note, "file", std::string());
			left.When = std::format("{:%d %B, %H:%M}",
				std::chrono::zoned_time(std::chrono::current_zone(),
					std::chrono::floor<std::chrono::minutes>(left.Written)));
			found.push_back(std::move(left));
		}
		std::ranges::sort(found, std::ranges::greater(), &LeftWork::Written);
		return found;
	}

	void Session::Recover(const LeftWork& left)
	{
		const Ref<World::Scene> scene = CreateRef<World::Scene>();
		std::string error;
		std::vector<std::string> problems;

		if (!World::SceneFile::LoadFrom(*scene, left.Copy, error, problems))
		{
			Notify(std::format("Could not restore {}: {}", left.Copy.filename().string(), error), true);
			return;
		}
		Tell(left.Copy, problems);
		Expect(scene);
		TakeTurn(false, [this, scene, left](uint64_t since) { StartOpen(scene, left.File, false, left, since); });
	}

	void Session::Discard(const LeftWork& left)
	{
		std::error_code code;
		std::filesystem::remove(left.Copy, code);
		std::filesystem::path note = left.Copy;
		std::filesystem::remove(note.replace_extension(".json"), code);
	}

	void Session::LoadConfig()
	{
		std::ifstream file(Project / "Editor.json", std::ios::binary);
		const json read = file ? json::parse(file, nullptr, false) : json();

		Config = read.is_object() ? read : json::object();
		if (!file || read.is_object())
			return;

		file.close();
		std::error_code code;
		std::filesystem::rename(Project / "Editor.json", Project / "Editor.json.broken", code);
		Notify("The settings could not be read and are back to their defaults; the old file is now Editor.json.broken",
			true);
	}

	void Session::SaveConfig()
	{
		std::error_code code;
		std::filesystem::create_directories(Project, code);
		const std::filesystem::path path = Project / "Editor.json";
		const std::filesystem::path pending = Project / "Editor.json.saving";

		{
			std::ofstream file(pending, std::ios::binary | std::ios::trunc);
			file << Config.dump(1, '\t', false, json::error_handler_t::replace) << '\n';
			if (!file.flush())
				return;
		}
		std::filesystem::rename(pending, path, code);
	}
}
