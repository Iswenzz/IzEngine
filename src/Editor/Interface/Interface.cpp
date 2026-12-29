#include "Interface.hpp"

#include "AssetPicker.hpp"
#include "Editor/Core/Commands.hpp"
#include "Editor/Panels/Details.hpp"
#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Backend/ImGUI/UI/Shortcuts.hpp"
#include "Engine/Core/System/Dialog.hpp"
#include "Engine/Core/System/System.hpp"
#include "Engine/Core/System/Window.hpp"
#include "Engine/Renderer/Renderer.hpp"

namespace IzEngine::Editor
{
	using Arguments = std::vector<std::string>;

	// In front of the others on their side, in a layout nobody has changed.
	static const std::vector<std::string> FrontPanels = { "Viewport", "Details" };
	static const std::vector<DockSide> AwaySides = { DockSide::Left, DockSide::Bottom };

	static void AddCommand(Command command)
	{
		Registry::Add(Commands::Owner, std::move(command));
	}

	Interface::Interface(Session& session) : Work(session)
	{
		Panel::Host = &session;
		AddPanels();
		AddCommands();
		AddMenus();
		ContentBrowser::RegisterTypes();
		LoadSettings();
		Refresh();

		Work.AskUnsaved = [this](const std::function<void()>& action, const std::function<bool()>& holds)
		{
			Ask({ "Unsaved changes",
				std::format("{} has changes that are not saved.",
					Work.File.empty() ? "This scene" : Work.File.filename().string()),
				{ { "Save",
					  [this, action]
					  {
						  const auto save = [this, action](const std::filesystem::path& path)
						  {
							  if (Work.Save(path))
								  action();
						  };
						  Work.File.empty() ? AskFile("Save", save) : save(Work.File);
					  } },
					{ "Don't save", action }, { "Cancel", {} } },
				holds });
		};
		Work.AskCode =
			[this](const std::string& then, const std::function<void()>& build, const std::function<void()>& without)
		{
			Question question{ .Title = "Build this game first?",
				.Text =
					std::format("{} is a game with C++ code that was never built on this computer. Without it, nothing "
								"in it happens.\n\nBuild it only if you trust whoever wrote it: it may do anything "
								"that your own programs can. It is in {}",
						Work.File.filename().string(), Work.Code.Folder().string()),
				.Answers = { { std::format("Build and {}", then), build } },
				.Holds = [this, file = Work.File] { return Work.File == file && !Work.Code.IsBuilding(); } };
			if (without)
				question.Answers.emplace_back("Go on without it", without);
			question.Answers.emplace_back("Cancel", std::function<void()>());
			Ask(std::move(question));
		};
		Docking::Footer = [this] { DrawStatus(); };
		Work.IsAsking = [this] { return !Questions.empty(); };
		Work.AskFile =
			[this](const std::string& question, const std::function<void(const std::filesystem::path&)>& action)
		{ AskFile(question, action); };
		Work.OnNotify = [this](const Notice& notice)
		{
			if (notice.Error)
				Notifications::Push(notice.Text, NotificationLevel::Error, 12.0f, 0.0f,
					[this] { Work.ShowPanel("Output Log"); });
			else
				Notifications::Push({ .Message = notice.Text,
					.Level = NotificationLevel::Success,
					.Duration = notice.Actions.empty() ? 5.0f : 20.0f,
					.Buttons = notice.Actions,
					.Holds = notice.Holds });
		};
		Controls::PickAsset = [this](const char* id, const std::string& kind, std::string& value, bool readOnly)
		{ return AssetPicker::Draw(id, kind, value, Work, readOnly); };
		Work.SceneReplaced = [this]
		{
			Content->Forget();
			Scene->Forget();
		};
		Window::OnClose = [this]
		{
			Work.StopGame();

			// What is being typed still counts; its panel takes it in the next frame.
			if (!Closing && (Scene->IsBusy() || ImGui::IsAnyItemActive()))
			{
				if (!Scene->IsBusy())
					ImGui::ClearActiveID();

				Closing = true;
				Window::Restore();
				return false;
			}
			Closing = false;
			Scene->Forget();
			Work.EndEdits();

			if (!Work.IsChanged())
				return true;

			Window::Restore();
			if (Questions.empty())
				Work.AskUnsaved(
					[this]
					{
						Window::OnClose = {};
						Window::Close();
					},
					{});
			return false;
		};
		Window::OnDrop = [this](const std::vector<std::filesystem::path>& files)
		{
			if (!Questions.empty())
			{
				Work.Notify("Answer the question first, then drop the files again", true);
				return;
			}
			// As when closing, what is being typed still counts.
			ImGui::ClearActiveID();
			Arrived.insert(Arrived.end(), files.begin(), files.end());
		};
	}

	Interface::~Interface()
	{
		Docking::Footer = {};
		SaveSettings();
		Panel::Host = nullptr;
		Work.AskUnsaved = {};
		Work.AskCode = {};
		Work.IsAsking = {};
		Work.AskFile = {};
		Work.SceneReplaced = {};
		Work.OnNotify = {};
		Controls::PickAsset = {};
		Window::OnClose = {};
		Window::OnDrop = {};
		Registry::RemovePlugin(Commands::Owner);
	}

	Viewport& Interface::View()
	{
		return *Scene;
	}

	void Interface::AddPanels()
	{
		const auto add = [](auto panel)
		{
			auto* raw = panel.get();
			Registry::Add<Frame>(Commands::Owner, std::move(panel));
			return raw;
		};
		Scene = add(CreateScope<Viewport>(Work));
		Tree = add(CreateScope<Outliner>(Work));
		add(CreateScope<Details>(Work));
		add(CreateScope<WorldSettings>(Work));
		Content = add(CreateScope<ContentBrowser>(Work));
		add(CreateScope<AssetPanel>(Work, *Content));
		add(CreateScope<OutputLog>());
		add(CreateScope<HistoryPanel>(Work));
		add(CreateScope<StatisticsPanel>(Work, *Scene));
		add(CreateScope<JobsPanel>());
		add(CreateScope<PluginsPanel>(Work));
		add(CreateScope<PreferencesPanel>(Work));
		add(CreateScope<PackagePanel>(Work));
		add(CreateScope<ControlsPanel>());
	}

	void Interface::AddCommands()
	{
		const auto simple = [](std::function<void()> action)
		{ return [action = std::move(action)](const Arguments&) { action(); }; };
		AddCommand({ "File.Exit", "Exit", "Closes the Editor", "", "Alt+F4", simple([this] { Window::Close(); }) });
		AddCommand({ "File.OpenFolder", "Show in Explorer", "Opens the folder the scene is in", "folder-open", "",
			simple(
				[this]
				{
					const std::filesystem::path folder = Work.File.empty() ? Work.Project : Work.File.parent_path();
					if (!Window::IsHidden)
						System::Open(folder);
				}) });
		AddCommand({ "Edit.Rename", "Rename", "Changes the name of what is selected; F2 in the Outliner", "pen", "",
			simple(
				[this]
				{
					Work.ShowPanel("Outliner");
					Tree->BeginRename();
				}),
			[this] { return Work.Active() != nullptr; } });
		AddCommand({ "Editor.Preferences", "Editor Preferences...", "Settings of the Editor and its plugins", "gear",
			"Ctrl+,", simple([this] { Work.ShowPanel("Preferences"); }) });
		AddCommand({ "Editor.Plugins", "Plugins...", "Turns plugins on and off", "puzzle-piece", "",
			simple([this] { Work.ShowPanel("Plugins"); }) });
		AddCommand({ "Editor.Controls", "Controls", "What the mouse and keys do", "keyboard", "F12",
			simple([this] { Work.ShowPanel("Controls"); }) });
		AddCommand({ "Editor.Search", "Find a Command...", "Runs anything the Editor can do by its name",
			"magnifying-glass", "Ctrl+P",
			simple(
				[this]
				{
					Searching = true;
					SearchText.clear();
					SearchAt = 0;
				}) });
		AddCommand({ "Editor.ShowAsset", "Show Asset", "Goes to an asset in the Content Browser", "", "",
			[this](const Arguments& arguments)
			{
				if (arguments.empty())
					return;

				Content->Show(arguments[0]);
				Work.ShowPanel("Content Browser");
			} });
		AddCommand({ "Editor.Panel", "Show Panel", "Brings a panel to the front by its name", "", "",
			[this](const Arguments& arguments)
			{
				if (!arguments.empty())
					Work.ShowPanel(arguments[0]);
			} });
		AddCommand(
			{ "Editor.ClosePanel", "Close Panel", "Closes a panel by its name", "", "", [](const Arguments& arguments)
				{
					if (bool* open = arguments.empty() ? nullptr : UI::GetWindowState(arguments[0]))
						*open = false;
				} });
		AddCommand({ "Editor.CollapsePanel", "Collapse Panel",
			"Puts a panel and those it shares its place with in a strip at the edge", "", "",
			[](const Arguments& arguments)
			{
				if (!arguments.empty())
					Docking::Collapse(arguments[0]);
			} });
		AddCommand({ "Editor.ResetLayout", "Reset Layout", "Puts every panel back where it began", "", "",
			simple(
				[this]
				{
					Docking::Reset(FrontPanels, AwaySides);
					for (const Registered<Frame>& panel : Registry::All<Frame>())
					{
						if (const auto it = OpenAtFirst.find(panel.Item->Name); it != OpenAtFirst.end())
							panel.Item->Open = it->second;
					}
				}) });
		AddCommand({ "Editor.SaveLayout", "Save Layout...", "Keeps this arrangement under a name", "", "",
			[this](const Arguments& arguments)
			{
				if (arguments.empty())
				{
					LayoutName = "My layout";
					return;
				}
				std::error_code code;
				std::filesystem::create_directories(LayoutFile(arguments[0]).parent_path(), code);
				std::ofstream(LayoutFile(arguments[0]), std::ios::binary | std::ios::trunc) << Docking::Save();
			} });
		AddCommand({ "Editor.LoadLayout", "Load Layout", "Arranges the panels as they were kept", "", "",
			[this](const Arguments& arguments)
			{
				std::ifstream file(arguments.empty() ? std::filesystem::path() : LayoutFile(arguments[0]),
					std::ios::binary);
				Docking::Load({ std::istreambuf_iterator<char>(file), {} });
			} });
		AddCommand({ "Editor.Fullscreen", "Only the Viewport", "Hides everything but the picture", "expand", "F11",
			simple([this] { OnlyViewport = !OnlyViewport; }), {}, [this] { return OnlyViewport; } });
	}

	// Items of one menu are parted by a line where their order steps over a hundred.
	void Interface::AddMenus()
	{
		const auto menu = [](const char* path, std::initializer_list<std::initializer_list<const char*>> groups)
		{
			int order = 0;
			for (const auto& group : groups)
			{
				int at = order;
				for (const char* command : group)
					Registry::Add(Commands::Owner, MenuItem{ path, command, at++ });
				order += 100;
			}
		};
		menu("File",
			{ { "File.New", "File.NewEmpty", "File.Open", "File.Add" },
				{ "File.Save", "File.SaveAs", "File.SavePrefab", "File.Reload", "File.OpenFolder" }, {},
				{ "File.Exit" } });
		menu("Edit",
			{ { "Edit.Undo", "Edit.Redo" },
				{ "Edit.Cut", "Edit.Copy", "Edit.Paste", "Edit.Duplicate", "Edit.Delete", "Edit.Rename" },
				{ "Edit.CarryMove", "Edit.CarryRotate", "Edit.CarryScale" }, { "Edit.Group", "Edit.DropToFloor" },
				{ "Edit.Hide", "Edit.Isolate", "Edit.ShowAll", "Edit.Lock", "Edit.Unlock" },
				{ "Editor.Preferences", "Editor.Plugins" } });
		menu("Select",
			{ { "Edit.SelectAll", "Edit.SelectNone", "Edit.Invert", "Edit.SelectSame" },
				{ "View.Frame", "View.FrameAll" } });
		menu("Create",
			{ { "Create.Empty", "Create.Cube", "Create.Sphere", "Create.Cylinder", "Create.Ramp", "Create.Plane" },
				{ "Create.PointLight", "Create.SpotLight", "Create.DirectionalLight" } });

		int order = 200;
		for (const Registered<Command>& command : Registry::All<Command>())
		{
			const std::string& name = command.Item->Name;
			if (name.starts_with("Create.")
				&& std::ranges::none_of(Registry::All<MenuItem>(),
					[&](const Registered<MenuItem>& item) { return item.Item->Command == name; }))
				Registry::Add(Commands::Owner, MenuItem{ "Create", name, order++ });
		}
		menu("View",
			{ { "View.Fog", "View.Shadows", "View.Water", "View.IgnoreBake", "View.Collision" },
				{ "View.Occlusion", "View.Bloom", "View.ToneMap", "View.SkyMap", "View.Decals", "View.Effects" },
				{ "View.Grid", "View.Gizmo", "View.Statistics", "View.GameView", "Editor.Fullscreen" },
				{ "View.Start", "View.RefreshProbes" } });
		menu("View/Smooth Edges", { { "View.Smooth.Off", "View.Smooth.FXAA", "View.Smooth.TAA" } });
		menu("View/Look From", { { "View.Top", "View.Bottom", "View.Left", "View.Right", "View.Front", "View.Back" } });
		menu("Play",
			{ { "Play.Start", "Play.Here" }, { "Play.Pause", "Play.Stop" },
				{ "Code.New", "Code.Build", "Code.Show" } });
		menu("Platforms", { { "Package.Make", "Package.Start", "Package.Show" }, { "Package.Settings" } });
		menu("Window", { { "Editor.ResetLayout", "Editor.SaveLayout" } });
		menu("Tools", { { "Editor.Search" }, { "Editor.MCP" } });
		menu("Help", { { "Editor.Controls" } });
	}

	void Interface::Refresh(const std::string& plugin)
	{
		Shortcuts::Apply(Work.Settings("Shortcuts"));
		const nlohmann::json& open = Work.Settings("Panels");
		for (const Registered<Frame>& panel : Registry::All<Frame>())
		{
			if (!plugin.empty() && panel.Plugin != plugin)
				continue;

			OpenAtFirst.try_emplace(panel.Item->Name, panel.Item->Open);
			const auto it = open.find(panel.Item->Name);
			if (it != open.end() && it->is_boolean())
				panel.Item->Open = it->get<bool>();
		}
	}

	std::filesystem::path Interface::LayoutFile(const std::string& name) const
	{
		std::string safe = name;
		std::ranges::replace_if(
			safe, [](char c) { return !std::isalnum(static_cast<uint8_t>(c)) && c != ' ' && c != '-' && c != '_'; },
			'_');
		return Work.Project / "Layouts" / (safe + ".ini");
	}

	void Interface::LoadSettings()
	{
		std::ifstream file(Work.Project / "Layout.ini", std::ios::binary);
		const std::string layout(std::istreambuf_iterator<char>(file), {});
		layout.empty() ? Docking::Reset(FrontPanels, AwaySides) : Docking::Load(layout);

		const nlohmann::json& view = Work.Settings("Viewport");
		const auto number = [&](const char* name, float& value, float low, float high)
		{ value = std::clamp(Session::Setting(view, name, value), low, high); };

		number("Speed", Work.Speed, 0.01f, 32.0f);
		number("FieldOfView", Work.View.FieldOfView, 10.0f, 150.0f);
		number("MoveStep", Work.Handles.MoveStep, 0.001f, 1000.0f);
		number("RotateStep", Work.Handles.RotateStep, 0.1f, 180.0f);
		number("ScaleStep", Work.Handles.ScaleStep, 0.001f, 10.0f);
		Work.ShowStatistics = Session::Setting(view, "Statistics", false);
		Work.ShowHandles = Session::Setting(view, "Handles", true);
		Work.Handles.Local = Session::Setting(view, "Local", false);
		Work.Handles.SnapMove = Session::Setting(view, "SnapMove", true);
		Work.Handles.SnapRotate = Session::Setting(view, "SnapRotate", true);
		Work.Handles.SnapScale = Session::Setting(view, "SnapScale", true);

		if (const auto look = view.find("Picture"); look != view.end())
			Properties::WriteAll(Render::RenderSettings::Describe(), &Work.Look, *look);

		// Kept by itself: what older Editors saved in the picture was off for everybody.
		Work.Look.Grid = Session::Setting(view, "Grid", true);
		Work.Look.Mode = Render::ViewMode::Lit;
		Recent.clear();

		if (const auto files = Work.Settings("Files").find("Recent");
			files != Work.Settings("Files").end() && files->is_array())
		{
			for (const nlohmann::json& path : *files)
			{
				if (path.is_string())
					Recent.emplace_back(path.get<std::string>());
			}
		}
	}

	void Interface::KeepPanels()
	{
		for (const Registered<Frame>& panel : Registry::All<Frame>())
			Work.Settings("Panels")[panel.Item->Name] = panel.Item->Open;
	}

	void Interface::SaveSettings()
	{
		Work.Settings("Viewport") = { { "Speed", Work.Speed }, { "FieldOfView", Work.View.FieldOfView },
			{ "Statistics", Work.ShowStatistics }, { "Handles", Work.ShowHandles }, { "Local", Work.Handles.Local },
			{ "SnapMove", Work.Handles.SnapMove }, { "SnapRotate", Work.Handles.SnapRotate },
			{ "SnapScale", Work.Handles.SnapScale }, { "MoveStep", Work.Handles.MoveStep },
			{ "RotateStep", Work.Handles.RotateStep }, { "ScaleStep", Work.Handles.ScaleStep },
			{ "Grid", Work.Look.Grid },
			{ "Picture", Properties::ReadAll(Render::RenderSettings::Describe(), &Work.Look) } };
		KeepPanels();

		nlohmann::json files = nlohmann::json::array();
		for (const std::filesystem::path& path : Recent)
			files.push_back(path.string());

		Work.Settings("Files")["Recent"] = files;
		const WindowDesc place = Window::GetPlacement();
		if (!Window::IsHidden)
			Work.Settings(
				"Window") = { { "Width", place.Width }, { "Height", place.Height }, { "Maximized", place.Maximized } };

		Work.SaveConfig();
		if (ImGui::GetFrameCount() > 1)
			std::ofstream(Work.Project / "Layout.ini", std::ios::binary | std::ios::trunc) << Docking::Save();
	}

	void Interface::Remember(const std::filesystem::path& file)
	{
		std::erase(Recent, file);
		Recent.insert(Recent.begin(), file);

		if (Recent.size() > 12)
			Recent.resize(12);
	}

	void Interface::Ask(Question question)
	{
		Questions.push_back(std::move(question));
	}

	void Interface::AskFile(const std::string& question,
		const std::function<void(const std::filesystem::path&)>& action)
	{
		std::filesystem::path path;
		if (question == "Save")
			path = Dialog::Save("Save scene", { { "Scene", "*.iz" } },
				Work.File.empty() ? Work.Project / "Untitled.iz" : Work.File);
		else if (question == "Package")
		{
			const std::string last = Session::Setting(Work.Settings("Package"), "Folder", std::string());
			path = Dialog::Folder(std::format("Package for {} into", GamePackage::Platform),
				!last.empty()			? std::filesystem::path(last)
					: Work.File.empty() ? Work.Project
										: Work.File.parent_path());
		}
		else
		{
			std::vector<std::pair<std::string, std::string>> kinds = { { "Scenes", "*.iz" } };
			std::string all = "*.iz";

			for (const Registered<Importer>& importer : Registry::All<Importer>())
			{
				std::string patterns;
				for (const std::string& extension : importer.Item->Extensions)
					patterns += (patterns.empty() ? "*" : ";*") + extension;
				if (patterns.empty())
					continue;

				kinds.emplace_back(importer.Item->Label, patterns);
				all += ";" + patterns;
			}
			kinds.insert(kinds.begin(), { "Everything the Editor opens", all });
			path = Dialog::Open(question == "Add" ? "Add to the scene" : "Open", kinds,
				Work.File.empty() ? Work.Project : Work.File.parent_path());
		}
		if (!path.empty())
			action(path);
	}

	void Interface::OfferRecovery()
	{
		const std::vector<LeftWork> left = Work.FindLeftWork();
		if (left.empty())
			return;

		const LeftWork found = left.front();
		Ask({ "Unsaved work was found",
			std::format("The Editor was closed before {} was saved. A copy from {} is still here.",
				found.File.empty() ? "a new scene" : found.File.filename().string(), found.When),
			{ { "Restore it", [this, found] { Work.Recover(found); } },
				{ "Throw it away", [this, found] { Work.Discard(found); } }, { "Ask next time", {} } } });
	}

	// One question for all of them: the first would otherwise replace the scene the others were added to.
	void Interface::TakeArrived()
	{
		const std::vector<std::filesystem::path> files = std::exchange(Arrived, {});
		const bool add = !Work.Scene().Of(World::MeshComponent::TypeName).empty();
		const auto open = [this, files, add]
		{
			for (size_t i = 0; i < files.size(); i++)
				Work.Open(files[i], add || i);
		};
		if (add || !Work.IsChanged())
			open();
		else
			Work.AskUnsaved(open, {});
	}

	void Interface::Update(float delta)
	{
		// Asked for before this frame, in which the panels take what was being typed.
		const bool closing = Closing;
		const float wanted = std::clamp(Session::Setting(Work.Settings("Interface"), "Scale", 1.0f), 0.5f, 3.0f)
			* Window::GetDisplayScale();

		if (wanted != ContentScale || !ImGui::GetFrameCount())
		{
			ContentScale = wanted;
			Theme::Apply(ThemePreset::Program, wanted);
		}
		Work.Update();
		if (!Work.File.empty() && Work.File != Known)
			Remember(Work.File);

		Known = Work.File;
		Content->Thumbnails.Pump();
		Renderer::Begin();
		Scene->Render(delta);

		if (!OnlyViewport)
		{
			DrawMenus();
			DrawToolbar();
		}
		Docking::Space(OnlyViewport);
		Scene->Fullscreen = OnlyViewport;

		EventRendererRender event;
		OnlyViewport ? Scene->OnEvent(event) : UI::Dispatch(event);

		DrawSearch();
		DrawQuestions();
		ShowJobs();

		if (!Scene->IsBusy())
		{
			if (!ImGui::IsAnyItemActive())
				Work.EndEdits();
			if (const std::string command = Shortcuts::Pressed(); !command.empty())
				Work.RunCommand(command);
			if (!Arrived.empty())
				TakeArrived();
		}
		Renderer::VSync = Session::Setting(Work.Settings("Graphics"), "VSync", true);
		Renderer::End();

		if (closing && Closing && !Scene->IsBusy())
			Window::Close();
	}
}
