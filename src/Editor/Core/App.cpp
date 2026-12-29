#include "App.hpp"

#include "Commands.hpp"
#include "Editor/MCP/Service.hpp"
#include "Engine/Backend/ImGUI/UI/Shortcuts.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/IO/VFS.hpp"
#include "Engine/Core/Input/Input.hpp"
#include "Engine/Core/System/Environment.hpp"
#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Core/System/System.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"
#include "Engine/Renderer/Renderer.hpp"

#include <iostream>

namespace IzEngine::Editor
{
	std::filesystem::path App::Folder()
	{
		return Environment::Executable().parent_path();
	}

	void App::FindResources()
	{
		std::error_code code;
		const std::filesystem::path resources = Folder() / "Resources";
		if (std::filesystem::exists(resources, code))
			VFS::Index({ .Directory = resources.string(), .ArchiveExtension = ".zip" });
	}

	Screen::Screen(const WindowDesc& window, RHI::DeviceDesc device)
	{
		App::FindResources();
		Notifications::Corner = Anchors::BottomRight;

		// The scene's own textures and buffers would not come back on another device.
		Renderer::Restarts = false;
		Renderer::Background = vec4(0.06f, 0.06f, 0.06f, 1.0f);

		device.ReadableDepth = true;
		if (Open(window, device))
			return;
		if (device.Api == RHI::Api::DX11 && !device.Software)
		{
			device.Api = RHI::Api::DX9;
			if (Open(window, device))
				return;
		}
		throw std::runtime_error("no graphics device could be made; DirectX 11 and DirectX 9 both refused");
	}

	Screen::~Screen()
	{
		Renderer::Shutdown();
		Window::Shutdown();
	}

	bool Screen::Open(const WindowDesc& window, const RHI::DeviceDesc& device)
	{
		if (Window::Initialize(window)
			&& Renderer::Initialize(device, { .Overlay = false, .Docking = true, .Persist = false }))
			return true;

		Window::Shutdown();
		return false;
	}

	App::App(const AppOptions& options)
	{
		std::error_code code;
		std::filesystem::create_directories(options.Project, code);
		Log::SetFile(options.Project / "Editor.log");
		Log::Listen(&OutputLog::Hear);

		WindowDesc window = options.Window;
		RHI::DeviceDesc device = options.Device;

		{
			// Read before there is a session, which needs the window's device.
			std::ifstream file(options.Project / "Editor.json", std::ios::binary);
			const nlohmann::json config = file ? nlohmann::json::parse(file, nullptr, false) : nlohmann::json();
			const nlohmann::json none = nlohmann::json::object();
			const auto section = [&](const char* name) -> const nlohmann::json&
			{ return config.is_object() && config.contains(name) && config[name].is_object() ? config[name] : none; };

			if (!window.Hidden)
			{
				window.Width = Session::Setting(section("Window"), "Width", window.Width);
				window.Height = Session::Setting(section("Window"), "Height", window.Height);
				window.Maximized = Session::Setting(section("Window"), "Maximized", true);

				if (Session::Setting(section("Graphics"), "Api", std::string()) == "DX9")
					device.Api = RHI::Api::DX9;
			}
		}
		RHI::Shaders::SetCache(options.Project / "Shaders");
		Shown = CreateScope<Screen>(window, device);
		Scene = CreateScope<Session>(CreateScope<Render::SceneRenderer>(*Renderer::Device()));
		Scene->IsHeard = !Window::IsHidden;
		Scene->Renderer().Prepare();
		Scene->Project = options.Project;
		Scene->LoadConfig();
		Window::OnEnd = [this] { Scene->Leave(); };
		Commands::Register(*Scene);
		Front = CreateScope<Interface>(*Scene);

		PluginOptions plugins;
		plugins.Folders = options.Plugins;
		if (plugins.Folders.empty())
			plugins.Folders.push_back(Folder() / "Plugins");

		plugins.Cache = options.Project / "PluginCache";
		plugins.Editor = Scene.get();

		for (const auto& [name, on] : Scene->Settings("Plugins").items())
		{
			if (on.is_boolean())
				plugins.Enabled[name] = on.get<bool>();
		}
		plugins.Leaving = [this](const std::string& plugin)
		{
			Scene->Shelve(plugin);
			Scene->Renderer().Forget();

			if (Front)
				Front->KeepPanels();
		};
		plugins.Arrived = [this](const std::string& plugin)
		{
			Scene->Unshelve();
			if (Front)
				Front->Refresh(plugin);
		};
		PluginManager::Start(std::move(plugins));

		if (!options.Safe)
			PluginManager::LoadAll();

		// Scripts and an AI build on nothing they did not ask for.
		if (window.Hidden)
			Scene->NewEmptyScene();
		else
			Scene->NewScene();

		Registry::Add(Commands::Owner,
			Command{ .Name = "Editor.MCP",
				.Label = "AI Access",
				.Help = "Lets an AI on this computer work in this Editor, through \"IzEngine --mcp --attach\"",
				.Icon = "robot",
				.Run = [this](const std::vector<std::string>&) { Listen(!IsListening()); },
				.IsChecked = [this] { return IsListening(); } });
		if (!window.Hidden && Session::Setting(Scene->Settings("MCP"), "Listen", false))
			Listen(true);
	}

	App::~App()
	{
		Answers.reset();
		Jobs::StopAll();

		if (Front)
			Front->SaveSettings();

		PluginManager::Stop();
		Front.reset();
		Scene.reset();
		Shown.reset();
		Log::Listen({});
	}

	Session& App::Work()
	{
		return *Scene;
	}

	Interface& App::Look()
	{
		return *Front;
	}

	bool App::IsListening() const
	{
		return Wanted;
	}

	void App::Listen(bool on)
	{
		Scene->Settings("MCP")["Listen"] = on;
		Wanted = on;
	}

	// Not while a call is being answered: that one draws frames as well.
	void App::Switch()
	{
		if (Wanted == (Answers != nullptr) || (Answers && Answers->IsAnswering()))
			return;

		Answers.reset();
		if (!Wanted)
			return;

		try
		{
			Answers = CreateScope<Service>(*this, MCP::Channel::Listen("Editor"), Service::Allowed(*Scene));
		}
		catch (const std::exception& e)
		{
			Wanted = false;
			Scene->Notify(std::format("AI access stays off: {}", e.what()), true);
		}
	}

	void App::Begin(std::filesystem::path file)
	{
		Front->OfferRecovery();
		const nlohmann::json& recent = Scene->Settings("Files")["Recent"];
		if (file.empty() && Session::Setting(Scene->Settings("Interface"), "ReopenLast", false) && recent.is_array()
			&& !recent.empty() && recent.front().is_string())
			file = recent.front().get<std::string>();
		if (!file.empty())
			Scene->Open(file);
	}

	bool App::Frame()
	{
		Switch();
		if (Answers)
			Answers->Update();

		Window::Frame();
		if (!Renderer::Ready())
		{
			if (Renderer::Device()->IsGone())
			{
				Scene->Leave();
				System::Alert("IzEngine Editor",
					"The graphics card was taken away, as when its driver is updated or crashes.\n\n"
					"Unsaved work was kept and is offered when the Editor starts again.");
				return false;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
			Scene->Update();
			Last = std::chrono::steady_clock::now();
			return Window::Open;
		}
		const auto now = std::chrono::steady_clock::now();
		const float delta = std::clamp(std::chrono::duration<float>(now - Last).count(), 0.0001f, 0.25f);

		Last = now;
		Front->Update(delta);
		Input::Reset();

		if (Window::IsBehind() && !Jobs::IsBusy())
			std::this_thread::sleep_for(std::chrono::milliseconds(60));
		return Window::Open;
	}

	void App::Help(std::ostream& out)
	{
		out << "IzEngine [file] [--project folder] [--dx9] [--software] [--debug] [--safe]\n"
			   "IzEngine --batch script.json [report.json]\n"
			   "IzEngine --mcp [--root folder]... [--project folder] [--plugins folder]... [--dx9] [--software]\n"
			   "IzEngine --mcp --attach [process id]\n";
	}

	int App::Run(const std::vector<std::string>& arguments)
	{
		AppOptions options;
		options.Project = Session::HomeFolder();
		for (size_t i = 0; i < arguments.size(); i++)
		{
			const std::string& argument = arguments[i];
			if (argument == "--project" && i + 1 < arguments.size())
				options.Project = std::filesystem::absolute(arguments[++i]);
			else if (argument == "--dx9")
				options.Device.Api = RHI::Api::DX9;
			else if (argument == "--software")
				options.Device.Software = true;
			else if (argument == "--debug")
				options.Device.Debug = true;
			else if (argument == "--safe")
				options.Safe = true;
			else if (!argument.starts_with("--") && options.File.empty())
				options.File = std::filesystem::absolute(argument);
			else
			{
				Help(std::cerr);
				return 1;
			}
		}
		Scope<App> app;
		try
		{
			app = CreateScope<App>(options);
			app->Begin(options.File);
			while (app->Frame())
				;
		}
		catch (const std::exception& e)
		{
			if (!app)
			{
				System::Alert("IzEngine Editor", std::format("The Editor cannot start: {}", e.what()));
				throw;
			}
			app->Work().Leave();
			System::Alert("IzEngine Editor",
				std::format("The Editor has to stop: {}\n\n"
							"Unsaved work was kept and is offered when the Editor starts again.",
					e.what()));
			throw;
		}
		return 0;
	}
}
