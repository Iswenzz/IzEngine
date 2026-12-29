#include "GamePackage.hpp"

#include "Session.hpp"

#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/IO/Zip.hpp"
#include "Engine/Core/System/DynamicLibrary.hpp"
#include "Engine/Core/System/Environment.hpp"
#include "Engine/Core/System/System.hpp"
#include "Engine/Core/Utils/StringUtils.hpp"
#include "Engine/Play/Behaviour.hpp"
#include "Engine/Play/Movement.hpp"
#include "Engine/Plugins/Manager.hpp"
#include "Engine/Renderer/3D/Pass.hpp"
#include "Engine/Scene/Package.hpp"

namespace IzEngine::Editor
{
	using nlohmann::json;

	constexpr const char* Player = "Player.exe";

	struct GameFiles
	{
		std::string Title;
		std::string Start;
		std::filesystem::path Folder;
		std::filesystem::path Shaders;
		std::map<std::string, std::filesystem::path> Plugins;
		std::map<std::string, Play::PrefabReader> Scenes; // Those that are not open.
		World::PackageDesc Package;
	};

	static std::filesystem::path Home()
	{
		return Environment::Executable().parent_path();
	}

	GamePackage::GamePackage(Session& session) : Work(session)
	{
		Current = this;
	}

	GamePackage::~GamePackage()
	{
		if (Current == this)
			Current = nullptr;
	}

	std::vector<Parameter> GamePackage::Options()
	{
		const auto about = [](const char* name, PropertyType type, const char* help)
		{ return Property{ .Name = name, .Type = type, .Access = Properties::LooseAccess(type), .Help = help }; };

		Property start = about("Start", PropertyType::String, "The scene it begins with; without one, the open one");
		start.Names = [] { return Current ? Current->SceneNames() : std::vector<std::string>(); };
		Property width = about("Width", PropertyType::Int, "Of the window, in pixels");
		width.Min = 320.0f;
		width.Max = 7680.0f;
		Property height = width;
		height.Name = "Height";
		height.Min = 240.0f;
		height.Max = 4320.0f;
		Property api = about("Api", PropertyType::Choice, "What it draws with");
		api.Options = { "DX11", "DX9" };

		return {
			{ about("Title", PropertyType::String,
				  "Also the name of its folder and program; without one, that of the scene it begins with"),
				"" },
			{ start, "" },
			{ about("Fullscreen", PropertyType::Bool, "Fills the screen it opens on"), true },
			{ width, 1280 },
			{ height, 720 },
			{ about("VSync", PropertyType::Bool, "As many pictures as the screen shows, without tearing"), true },
			{ api, 0 },
		};
	}

	// A game with code has them in a file, which all of its scenes share. For any other scene the Editor keeps them.
	std::filesystem::path GamePackage::SettingsFile() const
	{
		return Work.Code.Exists() ? Work.Code.Folder().parent_path() / "Packaging.json" : std::filesystem::path();
	}

	json& GamePackage::Settings()
	{
		const std::filesystem::path path = SettingsFile();
		if (path.empty())
			return Work.Settings("Package")["Scenes"][Work.File.generic_string()];

		if (path != KeptIn)
		{
			std::ifstream file(path, std::ios::binary);
			Kept = file ? json::parse(file, nullptr, false) : json::object();
			KeptIn = path;
			if (!Kept.is_object())
			{
				Work.Notify(std::format("{} is damaged; the usual settings are used", path.string()), true);
				Kept = json::object();
			}
		}
		return Kept;
	}

	void GamePackage::KeepSettings()
	{
		const std::filesystem::path path = SettingsFile();
		const json& settings = Settings();
		if (path.empty())
			Work.SaveConfig();
		else if (!(std::ofstream(path, std::ios::binary | std::ios::trunc)
					 << (settings.is_object() ? settings : json::object()).dump(4) << '\n'))
			Work.Notify(std::format("{} could not be written", path.string()), true);
	}

	// A panel asks in every frame, which is too often to look through a folder.
	const std::vector<std::string>& GamePackage::SceneNames()
	{
		const auto now = std::chrono::steady_clock::now();
		if (now - NamesAt > std::chrono::seconds(2))
		{
			const auto scenes = Scenes();
			Names.assign_range(scenes | std::views::keys);
			NamesAt = now;
		}
		return Names;
	}

	// Which ones code goes to or spawns is not to be known, so every scene below this one's folder goes along.
	std::map<std::string, std::filesystem::path> GamePackage::Scenes() const
	{
		std::map<std::string, std::filesystem::path> scenes;
		if (!Work.Code.Exists())
			return scenes;

		const std::filesystem::path folder = Work.Code.Folder().parent_path();
		std::error_code code;
		for (auto it = std::filesystem::recursive_directory_iterator(folder, code);
			 it != std::filesystem::recursive_directory_iterator(); it.increment(code))
		{
			if (it->path() == Work.Code.Folder())
				it.disable_recursion_pending();
			if (it->path().extension() == ".iz" && World::SceneFile::IsScene(it->path()))
				scenes[it->path().lexically_relative(folder).replace_extension().generic_string()] = it->path();
		}
		return scenes;
	}

	// Those that add something to a game that is played, and what they need themselves. An importer has done its part.
	std::map<std::string, std::filesystem::path> GamePackage::Plugins() const
	{
		std::vector<std::string> wanted;
		for (const PluginRecord* record : PluginManager::All())
		{
			const std::string& name = record->Info.Name;
			const bool behaves = std::ranges::any_of(World::ComponentTypes::All(), [&](const World::ComponentType* type)
				{ return type->Plugin == name && dynamic_cast<const Play::Behaviour*>(type->Defaults.get()); });
			if (record->State == PluginState::Loaded && !record->Info.EditorOnly
				&& (behaves || Registry::Count<Play::SystemType>(name) || Registry::Count<Play::Movement>(name)
					|| Registry::Count<Play::Action>(name) || Registry::Count<Physics::Solver>(name)
					|| Registry::Count<Audio::Driver>(name) || Registry::Count<Assets::ShaderPart>(name)
					|| Registry::Count<Render::PassAddition>(name) || Registry::Count<Render::Pipeline>(name)))
				wanted.push_back(name);
		}
		std::map<std::string, std::filesystem::path> plugins;
		while (!wanted.empty())
		{
			const PluginRecord* record = PluginManager::Find(wanted.back());
			wanted.pop_back();
			if (!record || !plugins.emplace(record->Info.Name, record->Folder).second)
				continue;
			for (const PluginDependency& needed : record->Info.Dependencies)
				wanted.push_back(needed.Name);
		}
		return plugins;
	}

	// What belongs to a plugin that stays behind would be unknown to the game.
	static void LeaveOut(World::Scene& scene, const std::map<std::string, std::filesystem::path>& plugins)
	{
		std::vector<World::Component*> behind;
		std::set<std::string> unknown;
		scene.Each(
			[&](const World::Entity& entity)
			{
				for (const World::ComponentPtr& component : entity.Components())
				{
					const World::ComponentType* type = World::ComponentTypes::Find(component->Type());
					if (!type)
						unknown.insert(component->Type());
					if (!type || (!type->Plugin.empty() && !plugins.contains(type->Plugin)))
						behind.push_back(component.get());
				}
			});
		for (World::Component* component : behind)
			component->Owner->Remove(component);
		for (const std::string& type : unknown)
			Log::WriteLine(Channel::Warning, "{}: no plugin knows the component {}; the game does without it",
				scene.Name, type);
	}

	static void Put(const std::filesystem::path& from, const std::filesystem::path& to)
	{
		std::filesystem::create_directories(to.parent_path());
		std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing);
	}

	static void PutFolder(const std::filesystem::path& from, const std::filesystem::path& to,
		std::vector<std::filesystem::path>* libraries = nullptr)
	{
		static const std::set<std::string> left = { ".pdb", ".lib", ".exp", ".ilk" };
		std::error_code code;
		if (!std::filesystem::exists(from, code))
			return;
		for (const auto& file : std::filesystem::recursive_directory_iterator(from))
		{
			const std::string extension = StringUtils::ToLower(file.path().extension().string());
			if (!file.is_regular_file() || left.contains(extension))
				continue;
			Put(file.path(), to / file.path().lexically_relative(from));
			if (libraries && extension == DynamicLibrary::Extension)
				libraries->push_back(file.path());
		}
	}

	// What lies beside the Editor, and the C++ runtime, which not every computer has.
	static void PutLibraries(std::vector<std::filesystem::path> open, const std::filesystem::path& to)
	{
		std::set<std::string> seen;
		while (!open.empty())
		{
			const std::filesystem::path file = std::move(open.back());
			open.pop_back();
			for (const std::string& needed : DynamicLibrary::Needs(file))
			{
				const std::string name = StringUtils::ToLower(needed);
				if (!seen.insert(name).second)
					continue;

				std::error_code code;
				const bool runtime =
					name.starts_with("msvcp") || name.starts_with("vcruntime") || name.starts_with("concrt");
				const std::filesystem::path beside = Home() / needed;
				const std::filesystem::path found = std::filesystem::exists(beside, code) ? beside
					: runtime ? DynamicLibrary::SystemFolder() / needed
							  : std::filesystem::path();
				if (found.empty())
					continue;
				Put(found, to / needed);
				open.push_back(found);
			}
		}
	}

	static void Write(GameFiles& files, JobContext& job)
	{
		for (auto& [name, scene] : files.Scenes)
		{
			job.Progress(0.0f, std::format("Reading {}", name));
			files.Package.Scenes[name] = scene.Read(job);
			if (job.IsCancelled())
				throw JobCancelled();
		}
		for (const auto& [name, scene] : files.Package.Scenes)
			LeaveOut(*scene, files.Plugins);

		// Where the player begins in a scene that does not say it.
		if (!files.Package.Info.contains("From"))
		{
			const Camera view = Session::StartOf(*files.Package.Scenes.at(files.Start));
			const vec3 to = view.Forward();
			files.Package.Info["From"] = { view.Position.x, view.Position.y, view.Position.z };
			files.Package.Info["Facing"] = { to.x, to.y, to.z };
		}
		std::filesystem::create_directories(files.Folder);
		World::Package::Write(files.Folder / (files.Title + World::Package::Extension), files.Package, job);

		job.Progress(0.95f, "Copying the program");
		std::vector<std::filesystem::path> libraries = { Home() / Player };
		Put(Home() / Player, files.Folder / (files.Title + ".exe"));
		PutFolder(Home() / "Resources", files.Folder / "Resources");
		std::error_code code;
		if (std::filesystem::exists(files.Shaders, code) && !Zip::Compress(files.Shaders, files.Folder / "shaders.zip"))
			throw std::runtime_error("its shaders could not be packed");
		for (const auto& [name, folder] : files.Plugins)
			PutFolder(folder, files.Folder / "Plugins" / name, &libraries);
		PutLibraries(std::move(libraries), files.Folder);
	}

	// From the user: with the code as it is now. The first time says with which scene this game begins, whichever is open
	// later.
	void GamePackage::Ask(const std::filesystem::path& folder)
	{
		Work.Settings("Package")["Folder"] = folder.generic_string();
		Work.WithCode(
			"package",
			[this, folder]
			{
				if (Work.Code.Exists() && Session::Setting(Settings(), "Start", std::string()).empty())
				{
					Settings()["Start"] = Work.SceneName();
					KeepSettings();
				}
				Make(folder);
			},
			true);
	}

	// Below that folder, in one with the game's title. The options go before the settings that are kept.
	void GamePackage::Make(const std::filesystem::path& folder, const json& options)
	{
		const Ref<GameFiles> files = CreateRef<GameFiles>();
		try
		{
			std::error_code code;
			if (Making)
				throw std::runtime_error("another one is not finished yet");
			if (!std::filesystem::exists(Home() / Player, code))
				throw std::runtime_error("Player.exe is not beside the Editor");
			if (const std::string refusal = Work.Code.Refusal(); !refusal.empty())
				throw std::runtime_error(refusal);

			NamesAt = {};
			json wanted = Settings().is_object() ? Settings() : json::object();
			if (options.is_object())
				wanted.update(options);

			json info = json::object();
			for (const Parameter& option : Options())
			{
				const std::string& name = option.About.Name;
				if (const auto given = wanted.find(name); given != wanted.end())
				{
					if (const std::string refusal = Properties::Refusal(option.About, *given); !refusal.empty())
						throw std::runtime_error(std::format("{}: {}", name, refusal));
				}
				const Loose value = Properties::Take(option, wanted);
				info[name] = Properties::Read(option.About, &value);
			}
			const std::string open = Work.SceneName();
			files->Start = info["Start"].get<std::string>();
			if (files->Start.empty())
				files->Start = open;
			files->Title = info["Title"].get<std::string>();
			if (files->Title.empty())
				files->Title = files->Start.empty() ? "Game" : std::filesystem::path(files->Start).filename().string();
			if (files->Title.find_first_of("<>:\"/\\|?*") != std::string::npos)
				throw std::runtime_error("the title has to be good as the name of a file");

			files->Folder = folder / files->Title;
			files->Shaders = Work.ShaderFolder();
			files->Plugins = Plugins();
			files->Package.Scenes[open] = Ref<World::Scene>(Work.Scene().Copy());
			if (Work.Code.Exists())
				files->Package.Kinds = { "Sound" }; // Code plays them by name.
			for (const auto& [name, path] : Scenes())
			{
				if (name != open)
					files->Scenes.emplace(name, Play::PrefabReader(name, path));
			}
			if (files->Start == open)
			{
				const vec3& at = Work.View.Position;
				const vec3 to = Work.View.Forward();
				info["From"] = { at.x, at.y, at.z };
				info["Facing"] = { to.x, to.y, to.z };
			}
			info["Title"] = files->Title;
			info["Start"] = files->Start;
			files->Package.Info = std::move(info);
		}
		catch (const std::exception& e)
		{
			Work.Notify(std::format("The game could not be packaged: {}", e.what()), true);
			return;
		}

		// Any plugin may read a scene or know a component of it.
		std::vector<std::string> plugins;
		for (const PluginRecord* record : PluginManager::All())
		{
			if (record->State == PluginState::Loaded)
				plugins.push_back(record->Info.Name);
		}
		Making = Jobs::Start({
			.Name = std::format("Packaging {} for {}", files->Title, Platform),
			.Plugins = std::move(plugins),
			.Work = [files](JobContext& job) { Write(*files, job); },
			.Done =
				[this, title = files->Title, program = files->Folder / (files->Title + ".exe")](JobState state,
					const std::string& error)
			{
				Making.reset();
				if (state == JobState::Done)
				{
					Work.Settings("Package")["Last"] = program.generic_string();
					Work.Notify({ .Text = std::format("{} is packaged for {}", title, Platform),
						.Actions = { { "Start It", [program] { System::Open(program); } },
							{ "Show Folder", [program] { System::Open(program.parent_path()); } } } });
				}
				else if (state == JobState::Failed)
					Work.Notify(std::format("The game could not be packaged: {}", error), true);
				else
				{
					Work.Cancelled++;
					Log::WriteLine("The packaging of {} was cancelled", title);
				}
			},
			.InFront = true,
		});
	}

	bool GamePackage::IsMaking() const
	{
		return Making != nullptr;
	}

	// The program that was made last, as long as it is there.
	std::filesystem::path GamePackage::Last() const
	{
		const std::filesystem::path program = Session::Setting(Work.Settings("Package"), "Last", std::string());
		std::error_code code;
		return !program.empty() && std::filesystem::exists(program, code) ? program : std::filesystem::path();
	}
}
