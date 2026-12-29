#include "GameExport.hpp"

#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/System/DynamicLibrary.hpp"
#include "Engine/Core/System/Environment.hpp"
#include "Engine/Core/Utils/StringUtils.hpp"
#include "Engine/Play/Behaviour.hpp"
#include "Engine/Play/Movement.hpp"
#include "Engine/Plugins/Manager.hpp"
#include "Engine/Renderer/3D/Pass.hpp"

namespace IzEngine::Editor
{
	using nlohmann::json;

	constexpr const char* Player = "Player.exe";

	static std::filesystem::path Home()
	{
		return Environment::Executable().parent_path();
	}

	GameExporter::GameExporter(Session& session) : Work(session)
	{
		Name = "game";
		Label = "Game";
	}

	std::string GameExporter::Refusal(const World::Scene&) const
	{
		std::error_code code;
		if (!std::filesystem::exists(Home() / Player, code))
			return "Player.exe is not beside the Editor";
		if (Work.Code.Exists() && Work.Code.IsTrusted() && Work.Code.IsStale())
			return "the code has changed since it was built; build it first";
		return {};
	}

	std::vector<Parameter> GameExporter::Options() const
	{
		const auto about = [](const char* name, PropertyType type, const char* help)
		{ return Property{ .Name = name, .Type = type, .Access = Properties::LooseAccess(type), .Help = help }; };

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
			{ about("Title", PropertyType::String, "Also the name of its folder and program; the scene's without one"),
				"" },
			{ about("Fullscreen", PropertyType::Bool, "Fills the screen it opens on"), true },
			{ width, 1280 },
			{ height, 720 },
			{ about("VSync", PropertyType::Bool, "As many pictures as the screen shows, without tearing"), true },
			{ api, 0 },
		};
	}

	// Those that add something to a game that is played, and what they need themselves. An importer has done its part.
	std::map<std::string, std::filesystem::path> GameExporter::Plugins() const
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
	void GameExporter::LeaveOut(World::Scene& scene, const std::map<std::string, std::filesystem::path>& plugins)
	{
		std::vector<World::Component*> unknown;
		scene.Each(
			[&](const World::Entity& entity)
			{
				for (const World::ComponentPtr& component : entity.Components())
				{
					const World::ComponentType* type = World::ComponentTypes::Find(component->Type());
					if (!type || (!type->Plugin.empty() && !plugins.contains(type->Plugin)))
						unknown.push_back(component.get());
				}
			});
		for (World::Component* component : unknown)
			component->Owner->Remove(component);
	}

	// Which ones code spawns is not to be known, so every scene below this one's folder goes along.
	void GameExporter::AddPrefabs(World::PackageDesc& package) const
	{
		if (!Work.Code.Exists())
			return;

		const std::filesystem::path folder = Work.Code.Folder().parent_path();
		const std::filesystem::path open = std::filesystem::absolute(Work.File);
		std::error_code code;
		for (auto it = std::filesystem::recursive_directory_iterator(folder, code);
			 it != std::filesystem::recursive_directory_iterator(); it.increment(code))
		{
			if (it->path() == Work.Code.Folder())
				it.disable_recursion_pending();
			if (it->path().extension() != ".iz" || it->path() == open || !World::SceneFile::IsScene(it->path()))
				continue;

			const std::string name = it->path().lexically_relative(folder).replace_extension().generic_string();
			package.Scenes[name] = Play::PrefabStore::Read(name, it->path());
		}
	}

	std::function<void(JobContext&)> GameExporter::Begin(const World::Scene& scene, const ExportRequest& request)
	{
		GameFiles files;
		const std::string saved = Work.File.empty() ? "Game" : Work.File.stem().string();
		json options = json::object();
		for (const Parameter& option : Options())
		{
			const std::string& name = option.About.Name;
			if (const auto given = request.Options.find(name); given != request.Options.end())
			{
				if (const std::string refusal = Properties::Refusal(option.About, *given); !refusal.empty())
					throw std::runtime_error(std::format("{}: {}", name, refusal));
			}
			const Loose value = Properties::Take(option, request.Options);
			options[name] = Properties::Read(option.About, &value);
		}
		files.Title = options["Title"].get<std::string>();
		if (files.Title.empty())
			files.Title = saved;
		if (files.Title.find_first_of("<>:\"/\\|?*") != std::string::npos)
			throw std::runtime_error("the title has to be good as the name of a file");

		files.Folder = request.Path / files.Title;
		files.Shaders = Work.ShaderFolder();
		files.Plugins = Plugins();

		const Ref<World::Scene> level(scene.Copy());
		const std::string start = Work.SceneName();
		files.Package.Scenes[start] = level;
		AddPrefabs(files.Package);
		for (const auto& [name, one] : files.Package.Scenes)
			LeaveOut(*one, files.Plugins);
		if (Work.Code.Exists())
			files.Package.Kinds = { "Sound" }; // Code plays them by name.

		// Where the Editor looks from is where the player begins, in a scene that does not say it.
		const vec3& at = Work.View.Position;
		const vec3 to = Work.View.Forward();
		Render::RenderSettings look = Work.Look;
		look.Grid = false;

		files.Package.Info = std::move(options);
		files.Package.Info["Title"] = files.Title;
		files.Package.Info["Start"] = start;
		files.Package.Info["From"] = { at.x, at.y, at.z };
		files.Package.Info["Facing"] = { to.x, to.y, to.z };
		files.Package.Info["Look"] = Properties::ReadAll(Render::RenderSettings::Describe(), &look);
		return [files = std::move(files)](JobContext& job) { Write(files, job); };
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

	void GameExporter::Write(const GameFiles& files, JobContext& job)
	{
		std::filesystem::create_directories(files.Folder);
		World::Package::Write(files.Folder / (files.Title + World::Package::Extension), files.Package, job);

		job.Progress(0.95f, "Copying the program");
		std::vector<std::filesystem::path> libraries = { Home() / Player };
		Put(Home() / Player, files.Folder / (files.Title + ".exe"));
		PutFolder(Home() / "Resources", files.Folder / "Resources");
		PutFolder(files.Shaders, files.Folder / "Shaders");
		for (const auto& [name, folder] : files.Plugins)
			PutFolder(folder, files.Folder / "Plugins" / name, &libraries);
		PutLibraries(std::move(libraries), files.Folder);
	}
}
