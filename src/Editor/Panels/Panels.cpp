#include "Panels.hpp"

#include "Engine/Backend/ImGUI/UI/Shortcuts.hpp"

#include "Engine/Backend/ImGUI/Components/Controls.hpp"
#include "Engine/Backend/ImGUI/UI/Theme.hpp"
#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Core/System/System.hpp"

namespace IzEngine::Editor
{
	OutputLog::OutputLog()
	{
		Name = "Output Log";
		Title = "Output Log";
		Icon = "terminal";
		Side = DockSide::Bottom;
	}

	// From any thread.
	void OutputLog::Hear(const std::string& text)
	{
		static constexpr std::pair<std::string_view, LogKind> marks[] = { { "[Error]", LogKind::Failure },
			{ "[Warning]", LogKind::Warning }, { "[Info]", LogKind::Notice }, { "[Log]", LogKind::Output },
			{ "[Debug]", LogKind::Output } };
		LogKind kind = LogKind::Output;
		std::string_view rest = text;

		for (const auto& [mark, meant] : marks)
		{
			if (rest.starts_with(mark))
			{
				kind = meant;
				rest.remove_prefix(std::min(mark.size() + 1, rest.size()));
				break;
			}
		}
		std::time_t now = std::time(nullptr);
		std::tm local = {};

		localtime_s(&local, &now);
		char time[16];
		std::strftime(time, sizeof(time), "%H:%M:%S", &local);
		const std::scoped_lock lock(Guard);
		for (const auto part : std::views::split(rest, '\n'))
		{
			std::string line(part.begin(), part.end());
			std::erase(line, '\r');
			if (line.empty())
				continue;

			Lines.push_back({ .Text = std::move(line), .Time = time, .Kind = kind });
			Written++;
			Failed += kind == LogKind::Failure ? 1 : 0;

			if (Lines.size() > MaxLines)
			{
				Cut += Lines.front().Height;
				Lines.pop_front();
			}
		}
	}

	std::vector<LogLine> OutputLog::Last(size_t count)
	{
		const std::scoped_lock lock(Guard);
		return { Lines.end() - static_cast<ptrdiff_t>(std::min(count, Lines.size())), Lines.end() };
	}

	size_t OutputLog::Failures()
	{
		const std::scoped_lock lock(Guard);
		return Failed;
	}

	uint64_t OutputLog::Count()
	{
		const std::scoped_lock lock(Guard);
		return Written;
	}

	void OutputLog::Clear()
	{
		const std::scoped_lock lock(Guard);
		Lines.clear();
		Failed = 0;
		Cut = 0.0f;
	}

	void OutputLog::Draw(IEditor&)
	{
		static constexpr struct
		{
			const char* Icon;
			const char* Tip;
			ImU32 Color;
		} kinds[] = { { "message", "Messages", IM_COL32(200, 200, 200, 255) },
			{ "circle-info", "Notices", IM_COL32(110, 175, 250, 255) },
			{ "triangle-exclamation", "Warnings", Theme::Warn }, { "circle-xmark", "Errors", Theme::Bad } };
		Controls::Search("log", Search, "Filter output", Theme::Px(260.0f));
		for (int i = 0; i < 4; i++)
		{
			ImGui::SameLine();
			ImGui::PushStyleColor(ImGuiCol_Text, Shown[i] ? kinds[i].Color : Theme::Quiet);

			if (Controls::IconButton(Theme::Icon(kinds[i].Icon), kinds[i].Tip))
				Shown[i] = !Shown[i];
			ImGui::PopStyleColor();
		}
		ImGui::SameLine();
		ImGui::Checkbox("Follow", &Follow);
		ImGui::SameLine();
		ImGui::Checkbox("Wrap", &Wrap);
		ImGui::SameLine();

		const bool copy = ImGui::Button("Copy all");
		ImGui::SameLine();
		if (ImGui::Button("Clear"))
			Clear();

		const std::scoped_lock lock(Guard);
		std::vector<LogLine*> rows;

		rows.reserve(Lines.size());
		for (LogLine& line : Lines)
		{
			line.Height = 0.0f;
			if (Shown[static_cast<size_t>(line.Kind)] && (Search.empty() || Controls::Matches(line.Text, Search)))
				rows.push_back(&line);
		}
		ImGui::SameLine();
		Controls::Quiet(std::format("{} lines", rows.size()));

		if (copy)
		{
			std::string all;
			for (const LogLine* line : rows)
				all += line->Text + "\n";
			ImGui::SetClipboardText(all.c_str());
		}
		if (!Follow && Cut > 0.0f)
			ImGui::SetNextWindowScroll(ImVec2(-1.0f, std::max(Scroll - Cut, 0.0f)));

		Cut = 0.0f;
		ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(18, 18, 18, 255));

		if (ImGui::BeginChild("##lines", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
				Wrap ? ImGuiWindowFlags_None : ImGuiWindowFlags_HorizontalScrollbar))
		{
			ImGui::PushFont(Theme::Mono);
			const auto show = [&](const LogLine& line)
			{
				Controls::Quiet(line.Time);
				ImGui::SameLine();
				ImGui::PushStyleColor(ImGuiCol_Text, kinds[static_cast<size_t>(line.Kind)].Color);

				if (Wrap)
					ImGui::TextWrapped("%s", line.Text.c_str());
				else
					ImGui::TextUnformatted(line.Text.c_str());

				ImGui::PopStyleColor();
				if (ImGui::BeginPopupContextItem(std::format("##{}", static_cast<const void*>(&line)).c_str()))
				{
					if (ImGui::MenuItem("Copy line"))
						ImGui::SetClipboardText(line.Text.c_str());
					ImGui::EndPopup();
				}
			};
			// Wrapped lines differ in height, which the clipper cannot take.
			if (Wrap)
			{
				for (LogLine* line : rows)
				{
					const float top = ImGui::GetCursorPosY();
					show(*line);
					line->Height = ImGui::GetCursorPosY() - top;
				}
			}
			else
			{
				for (LogLine* line : rows)
					line->Height = ImGui::GetTextLineHeightWithSpacing();

				ImGuiListClipper clipper;
				clipper.Begin(static_cast<int>(rows.size()));
				while (clipper.Step())
				{
					for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
						show(*rows[static_cast<size_t>(i)]);
				}
			}
			ImGui::PopFont();
			if (ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel > 0.0f)
				Follow = false;
			if (Follow && Seen != Written)
				ImGui::SetScrollHereY(1.0f);

			Seen = Written;
			Scroll = ImGui::GetScrollY();
		}
		ImGui::EndChild();
		ImGui::PopStyleColor();
	}

	HistoryPanel::HistoryPanel(Session& session) : Work(session)
	{
		Name = "History";
		Title = "Undo History";
		Icon = "clock-rotate-left";
		Side = DockSide::Right;
		Open = false;
	}

	void HistoryPanel::Draw(IEditor&)
	{
		const World::History& past = Work.Past();
		ptrdiff_t wanted = -1;

		if (ImGui::Selectable("Scene opened", past.Position() == 0))
			wanted = 0;

		for (size_t i = 0; i < past.Steps().size(); i++)
		{
			const bool done = i < past.Position();
			ImGui::PushID(static_cast<int>(i));
			if (!done)
				ImGui::PushStyleColor(ImGuiCol_Text, Theme::Quiet);
			if (ImGui::Selectable(past.Steps()[i].Label.c_str(), i + 1 == past.Position()))
				wanted = static_cast<ptrdiff_t>(i) + 1;
			if (!done)
				ImGui::PopStyleColor();
			ImGui::PopID();
		}
		while (wanted >= 0 && static_cast<size_t>(wanted) < past.Position() && past.CanUndo())
			Work.Undo();

		while (wanted >= 0 && static_cast<size_t>(wanted) > past.Position() && past.CanRedo())
			Work.Redo();
	}

	PluginsPanel::PluginsPanel(Session& session) : Work(session)
	{
		Name = "Plugins";
		Title = "Plugins";
		Icon = "puzzle-piece";
		Side = DockSide::Floating;
		Open = false;
	}

	void PluginsPanel::Draw(IEditor&)
	{
		Controls::Search("plugins", Search, "Search plugins", ImGui::GetContentRegionAvail().x - Theme::Px(100.0f));
		ImGui::SameLine();

		if (Controls::TextButton(Theme::Icon("rotate"), "Look again", "Reads the plugin folders again"))
			PluginManager::Discover();

		std::function<void()> action;
		if (ImGui::BeginChild("##plugins"))
		{
			for (const PluginRecord* record : PluginManager::All())
			{
				const PluginInfo& info = record->Info;
				if (!Search.empty() && !Controls::Matches(info.Label + " " + info.Name + " " + info.Description, Search))
					continue;

				ImGui::PushID(info.Name.c_str());
				ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(34, 34, 34, 255));

				if (ImGui::BeginChild("##plugin", ImVec2(0.0f, 0.0f),
						ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders))
				{
					bool on = record->State != PluginState::Off;
					if (ImGui::Checkbox("##on", &on))
						action = [this, name = info.Name, on]
						{
							Work.Settings("Plugins")[name] = on;
							PluginManager::SetEnabled(name, on);
							on ? PluginManager::Load(name) : PluginManager::Unload(name);
						};
					Controls::Tip("Loaded now and at every start");
					ImGui::SameLine();
					ImGui::PushFont(Theme::Bold);
					ImGui::TextUnformatted((info.Label.empty() ? info.Name : info.Label).c_str());
					ImGui::PopFont();
					ImGui::SameLine();
					Controls::Quiet(
						info.Author.empty() ? info.Version : std::format("{}  by {}", info.Version, info.Author));

					const float width = Theme::Px(80.0f);
					ImGui::SameLine(ImGui::GetWindowWidth() - width - ImGui::GetStyle().WindowPadding.x);
					ImGui::BeginDisabled(record->State != PluginState::Loaded);

					if (ImGui::Button(std::format("Reload###reload {}", info.Name).c_str(), ImVec2(width, 0.0f)))
						action = [name = info.Name] { PluginManager::Reload(name); };

					ImGui::EndDisabled();
					Controls::Tip("Loads the plugin's latest build; the scene stays open");
					ImGui::PushTextWrapPos();

					if (!info.Description.empty())
						ImGui::TextUnformatted(info.Description.c_str());
					if (!record->Error.empty())
					{
						ImGui::PushStyleColor(ImGuiCol_Text, Theme::Bad);
						ImGui::TextUnformatted(record->Error.c_str());
						ImGui::PopStyleColor();
					}
					ImGui::PopTextWrapPos();
					if (record->State == PluginState::Loaded)
					{
						Controls::Quiet(
							std::format("{} importers, {} exporters, {} panels, {} commands, {} component types",
								Registry::Count<Importer>(info.Name), Registry::Count<Exporter>(info.Name),
								Registry::Count<Frame>(info.Name), Registry::Count<Command>(info.Name),
								Registry::Count<World::ComponentType>(info.Name)));
					}
					std::string needs;
					for (const PluginDependency& dependency : info.Dependencies)
						needs += (needs.empty() ? "" : ", ") + dependency.Name + " " + dependency.Version;
					if (!needs.empty())
						Controls::Quiet("Needs " + needs);
				}
				ImGui::EndChild();
				ImGui::PopStyleColor();
				ImGui::PopID();
			}
		}
		ImGui::EndChild();

		// Outside of the loop: loading changes the list it walks.
		if (action)
			action();
	}

	PreferencesPanel::PreferencesPanel(Session& session) : Work(session)
	{
		Name = "Preferences";
		Title = "Editor Preferences";
		Icon = "gear";
		Side = DockSide::Floating;
		Open = false;
	}

	static bool NameCell(const char* name, const char* help)
	{
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(name);
		Controls::Tip(help);
		ImGui::TableNextColumn();
		ImGui::SetNextItemWidth(-FLT_MIN);
		return true;
	}

	void PreferencesPanel::DrawGeneral()
	{
		if (!Controls::BeginProperties("##general"))
			return;

		nlohmann::json& look = Work.Settings("Interface");
		float scale = Session::Setting(look, "Scale", 1.0f);

		NameCell("Interface size", "Added to what Windows is set to");
		if (ImGui::SliderFloat("##scale", &scale, 0.75f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp))
			look["Scale"] = scale;

		nlohmann::json& sound = Work.Settings("Sound");
		float volume = Session::Setting(sound, "Volume", 1.0f) * 100.0f;

		NameCell("Volume", "Of a scene that is played, and of a sound you listen to");
		if (ImGui::SliderFloat("##volume", &volume, 0.0f, 100.0f, "%.0f %%", ImGuiSliderFlags_AlwaysClamp))
			sound["Volume"] = volume / 100.0f;

		nlohmann::json& saving = Work.Settings("Saving");
		float minutes = Session::Setting(saving, "AutosaveMinutes", 5.0f);

		NameCell("Autosave after", "Minutes between copies of unsaved work; zero turns them off");
		if (ImGui::SliderFloat("##minutes", &minutes, 0.0f, 60.0f, "%.0f min", ImGuiSliderFlags_AlwaysClamp))
			saving["AutosaveMinutes"] = minutes;

		bool reopen = Session::Setting(look, "ReopenLast", false);
		NameCell("Open the last scene at start", "");
		if (ImGui::Checkbox("##reopen", &reopen))
			look["ReopenLast"] = reopen;

		nlohmann::json& graphics = Work.Settings("Graphics");
		const std::string now = Session::Setting(graphics, "Api", std::string("DX11"));

		NameCell("Renderer", "Takes effect at the next start");
		if (ImGui::BeginCombo("##api", now == "DX9" ? "DirectX 9 (reduced)" : "DirectX 11"))
		{
			if (ImGui::Selectable("DirectX 11", now != "DX9"))
				graphics["Api"] = "DX11";
			if (ImGui::Selectable("DirectX 9 (reduced)", now == "DX9"))
				graphics["Api"] = "DX9";
			ImGui::EndCombo();
		}
		bool vsync = Session::Setting(graphics, "VSync", true);
		NameCell("Wait for the screen", "Draws no more pictures than the screen can show");
		if (ImGui::Checkbox("##vsync", &vsync))
			graphics["VSync"] = vsync;

		Controls::EndProperties();
		Controls::Quiet(std::format("Settings are kept in {}", (Work.Project / "Editor.json").string()));
	}

	void PreferencesPanel::DrawViewport()
	{
		if (!Controls::BeginProperties("##viewport"))
			return;

		NameCell("Camera speed", "The wheel changes it while the right button is held");
		ImGui::SliderFloat("##speed", &Work.Speed, 0.01f, 32.0f, "%.2f",
			ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
		NameCell("Field of view", "");
		ImGui::SliderFloat("##fov", &Work.View.FieldOfView, 10.0f, 150.0f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
		NameCell("Move step", "");
		ImGui::DragFloat("##move", &Work.Handles.MoveStep, 0.01f, 0.001f, 1000.0f, "%.3f",
			ImGuiSliderFlags_AlwaysClamp);
		NameCell("Rotation step", "");
		ImGui::DragFloat("##rotate", &Work.Handles.RotateStep, 0.5f, 0.1f, 180.0f, "%.1f deg",
			ImGuiSliderFlags_AlwaysClamp);
		NameCell("Scale step", "");
		ImGui::DragFloat("##scale", &Work.Handles.ScaleStep, 0.01f, 0.001f, 10.0f, "%.3f",
			ImGuiSliderFlags_AlwaysClamp);
		Controls::EndProperties();
	}

	void PreferencesPanel::DrawShortcuts()
	{
		Controls::Search("shortcuts", Search, "Search commands or keys");
		if (!ImGui::BeginTable("##shortcuts", 3,
				ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
			return;

		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Command", ImGuiTableColumnFlags_WidthStretch, 0.6f);
		ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthStretch, 0.3f);
		ImGui::TableSetupColumn("##reset", ImGuiTableColumnFlags_WidthStretch, 0.1f);
		ImGui::TableHeadersRow();

		std::vector<const Command*> commands;
		for (const Registered<Command>& command : Registry::All<Command>())
			commands.push_back(command.Item);

		std::ranges::sort(commands, std::less(), &Command::Name);
		for (const Command* command : commands)
		{
			if (!Search.empty()
				&& !Controls::Matches(command->Label + " " + command->Name + " " + command->Shortcut, Search))
				continue;

			const std::string name = command->Name;
			ImGui::PushID(name.c_str());
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(command->Label.c_str());
			ImGui::SameLine();
			Controls::Quiet(name);
			Controls::Tip(command->Help);
			ImGui::TableNextColumn();

			const bool listening = Listening == name;
			if (ImGui::Button(listening				? "Press a key..."
						: command->Shortcut.empty() ? "None"
													: command->Shortcut.c_str(),
					ImVec2(-FLT_MIN, 0.0f)))
				Listening = listening ? "" : name;
			if (listening)
			{
				ImGui::SetNextFrameWantCaptureKeyboard(true);
				for (int key = ImGuiKey_Tab; key < ImGuiKey_GamepadStart; key++)
				{
					if ((key >= ImGuiKey_LeftCtrl && key <= ImGuiKey_RightSuper)
						|| !ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false))
						continue;

					const std::string chosen =
						key == ImGuiKey_Backspace ? "" : Shortcuts::Name(key | ImGui::GetIO().KeyMods);
					const std::string other = Shortcuts::Conflict(name, chosen);

					if (!other.empty())
					{
						Work.Notify(std::format("{} was the key of {}, which now has none", chosen, other));
						Shortcuts::Set(Work.Settings("Shortcuts"), other, "");
					}
					Shortcuts::Set(Work.Settings("Shortcuts"), name, chosen);
					Shortcuts::Claim(key | ImGui::GetIO().KeyMods);
					Listening.clear();
					break;
				}
			}
			ImGui::TableNextColumn();
			if (command->Shortcut != Shortcuts::Default(name)
				&& Controls::IconButton(Theme::Icon("rotate-left"), "Back to the default"))
				Shortcuts::Reset(Work.Settings("Shortcuts"), name);
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	void PreferencesPanel::Draw(IEditor& editor)
	{
		if (!ImGui::BeginTable("##preferences", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
			return;

		ImGui::TableSetupColumn("Pages", ImGuiTableColumnFlags_WidthFixed, Theme::Px(150.0f));
		ImGui::TableSetupColumn("Page", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableNextRow();
		ImGui::TableNextColumn();

		std::vector<std::string> pages = { "General", "Viewport", "Shortcuts" };
		for (const Registered<SettingsPage>& page : Registry::All<SettingsPage>())
			pages.push_back(page.Item->Name);

		for (const std::string& page : pages)
		{
			if (ImGui::Selectable(page.c_str(), page == Page))
				Page = page;
		}
		ImGui::TableNextColumn();
		if (ImGui::BeginChild("##page"))
		{
			if (Page == "Viewport")
				DrawViewport();
			else if (Page == "Shortcuts")
				DrawShortcuts();
			else if (Page == "General")
				DrawGeneral();

			for (const Registered<SettingsPage>& page : Registry::All<SettingsPage>())
			{
				if (page.Item->Name == Page)
				{
					page.Item->Draw(editor);
					break;
				}
			}
		}
		ImGui::EndChild();
		ImGui::EndTable();
	}

	StatisticsPanel::StatisticsPanel(Session& session, Viewport& view) : Work(session), View(view)
	{
		Name = "Statistics";
		Title = "Statistics";
		Icon = "chart-line";
		Side = DockSide::Bottom;
		Open = false;
	}

	void StatisticsPanel::Draw(IEditor&)
	{
		Times.push_back(ImGui::GetIO().DeltaTime * 1000.0f);
		if (Times.size() > 240)
			Times.erase(Times.begin());

		const float longest = *std::ranges::max_element(Times);
		ImGui::PlotLines("##times", Times.data(), static_cast<int>(Times.size()), 0,
			std::format("{:.2f} ms, longest {:.2f} ms", Times.back(), longest).c_str(), 0.0f, std::max(longest, 16.7f),
			ImVec2(-FLT_MIN, Theme::Px(70.0f)));
		const Render::RenderStats& drawn = Work.Renderer().Stats;
		const RHI::DeviceStats& card = Work.Renderer().Device().Stats;

		if (ImGui::BeginTable("##statistics", 3, ImGuiTableFlags_Resizable))
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::SeparatorText("Card, milliseconds");

			const std::vector<RHI::TimerResult>& timers = Work.Renderer().Device().Timers();
			float most = 1.0f;

			for (const RHI::TimerResult& timer : timers)
				most = std::max(most, timer.Milliseconds);

			for (const RHI::TimerResult& timer : timers)
				ImGui::ProgressBar(timer.Milliseconds / most, ImVec2(-FLT_MIN, 0.0f),
					std::format("{}  {:.2f}", timer.Name, timer.Milliseconds).c_str());

			ImGui::TableNextColumn();
			ImGui::SeparatorText("Picture");
			ImGui::TextUnformatted(
				std::format("{} of {} objects seen\n{} behind something\n{} lights\n{} draw calls\n{} triangles\n{} "
							"instances\n{} compute calls",
					drawn.Visible, drawn.Drawables, drawn.Hidden, drawn.Lights, card.DrawCalls, card.Triangles,
					card.Instances, card.Dispatches)
					.c_str());
			ImGui::TableNextColumn();
			ImGui::SeparatorText("Memory");
			ImGui::TextUnformatted(
				std::format("Program {}\nScene's assets {}\nTextures on the card {} ({})\nBuffers on the card {} "
							"({})\n{} shaders\n{}",
					Controls::Bytes(System::MemoryUsed()), Controls::Bytes(Work.Scene().Library.Bytes()),
					Controls::Bytes(card.TextureBytes), card.Textures, Controls::Bytes(card.BufferBytes), card.Buffers,
					card.Programs, Work.Renderer().Device().Caps.Adapter)
					.c_str());
			ImGui::EndTable();
		}
	}

	JobsPanel::JobsPanel()
	{
		Name = "Jobs";
		Title = "Background Jobs";
		Icon = "list-check";
		Side = DockSide::Bottom;
		Open = false;
	}

	void JobsPanel::Draw(IEditor&)
	{
		const std::vector<Ref<Job>> jobs = Jobs::List();
		if (jobs.empty())
			Controls::Quiet("Nothing is running.");

		for (const Ref<Job>& job : jobs)
		{
			ImGui::PushID(static_cast<int>(job->Id));
			ImGui::TextUnformatted(job->Name.c_str());

			for (const std::string& plugin : job->Plugins)
			{
				ImGui::SameLine();
				Controls::Quiet(plugin);
			}
			const float side = ImGui::GetFrameHeight();
			const float done = job->Progress();

			ImGui::ProgressBar(done > 0.0f ? done : -static_cast<float>(ImGui::GetTime()),
				ImVec2(ImGui::GetContentRegionAvail().x - side - Theme::Px(6.0f), 0.0f), job->Text().c_str());
			ImGui::SameLine();

			if (Controls::IconButton(Theme::Icon("xmark"), "Cancel"))
				job->Cancel();
			ImGui::PopID();
		}
	}

	ControlsPanel::ControlsPanel()
	{
		Name = "Controls";
		Title = "Controls";
		Icon = "keyboard";
		Side = DockSide::Floating;
		Open = false;
	}

	void ControlsPanel::Draw(IEditor&)
	{
		const std::string flying = std::format("Right button + {}", Input::NamesAt({ Key_W, Key_A, Key_S, Key_D }));
		const std::string rising = std::format("Fly; {} and {} go up and down, Shift is faster",
			Input::NamesAt({ Key_E }), Input::NamesAt({ Key_Q }));
		const std::pair<const char*, const char*> mouse[] = { { "Left click",
																  "Select; Ctrl adds or removes, Shift adds" },
			{ "Left drag", "Select everything in a rectangle" }, { "Right drag", "Look around" },
			{ flying.c_str(), rising.c_str() }, { "Right button + wheel", "Camera speed" },
			{ "Wheel", "Forward and back" }, { "Middle drag", "Slide" },
			{ "Alt + left drag", "Orbit around the selection" },
			{ "Drag a handle", "Move, turn or scale; Ctrl turns snapping round" },
			{ "Shift + G, R or S", "Move, turn or scale with the mouse alone; click or Enter to end" },
			{ "X, Y or Z while dragging", "Keep to one axis" },
			{ "Alt + drag a handle", "Leave the original and move a copy" },
			{ "Escape or right click while dragging", "Put it back" },
			{ "Drag from the Content Browser", "Add a mesh, or give a material to what is under the mouse" } };
		if (!ImGui::BeginTable("##controls", 2, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg))
			return;

		for (const auto& [what, does] : mouse)
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::PushFont(Theme::Bold);
			ImGui::TextUnformatted(what);
			ImGui::PopFont();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(does);
		}
		for (const Registered<Command>& command : Registry::All<Command>())
		{
			if (command.Item->Shortcut.empty())
				continue;

			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::PushFont(Theme::Bold);
			ImGui::TextUnformatted(command.Item->Shortcut.c_str());
			ImGui::PopFont();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(command.Item->Label.c_str());
			Controls::Tip(command.Item->Help);
		}
		ImGui::EndTable();
	}
}
