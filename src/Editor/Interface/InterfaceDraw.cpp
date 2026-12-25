#include "Interface.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Core/System/Dialog.hpp"
#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Core/System/Window.hpp"
#include "Engine/Renderer/Renderer.hpp"

namespace IzEngine::Editor
{
	static std::string Title(const Panel& panel)
	{
		return std::format("{}  {}###{}", Theme::Icon(panel.Icon), panel.Title.empty() ? panel.Name : panel.Title,
			panel.Name);
	}

	uint32_t Interface::DockOf(DockSide side)
	{
		for (const Registered<Panel>& panel : Registry::All<Panel>())
		{
			const ImGuiWindow* window = panel.Item->Side == side && panel.Item->Open
				? ImGui::FindWindowByName(Title(*panel.Item).c_str())
				: nullptr;
			if (window && window->DockId)
				return window->DockId;
		}
		return 0;
	}

	void Interface::BuildLayout(uint32_t dock)
	{
		ImGui::DockBuilderRemoveNode(dock);
		ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodeSize(dock, ImGui::GetMainViewport()->WorkSize);

		ImGuiID center = dock;
		const bool hasLeft = std::ranges::any_of(Registry::All<Panel>(),
			[](const Registered<Panel>& panel) { return panel.Item->Side == DockSide::Left; });
		const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.24f, nullptr, &center);
		const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.30f, nullptr, &center);
		const ImGuiID left =
			hasLeft ? ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.22f, nullptr, &center) : center;
		ImGuiID top = 0;
		const ImGuiID under = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.60f, nullptr, &top);

		for (const Registered<Panel>& panel : Registry::All<Panel>())
		{
			const DockSide side = panel.Item->Side;
			const ImGuiID node = side == DockSide::Center ? center
				: side == DockSide::Left				  ? left
				: side == DockSide::Bottom				  ? bottom
				: panel.Item->Name == "Outliner"		  ? top
														  : under;

			if (side != DockSide::Floating)
				ImGui::DockBuilderDockWindow(Title(*panel.Item).c_str(), node);
		}
		ImGui::DockBuilderFinish(dock);
	}

	void Interface::DrawExtras(const std::string& path)
	{
		if (path == "File")
		{
			ImGui::Separator();
			if (ImGui::BeginMenu("Open Recent", !Recent.empty()))
			{
				const std::vector<std::filesystem::path> files = Recent;
				for (const std::filesystem::path& file : files)
				{
					if (ImGui::MenuItem(file.filename().string().c_str()))
						Work.RunCommand("File.Open", { file.string() });
					Controls::Tip(file.string());
				}
				ImGui::Separator();
				if (ImGui::MenuItem("Forget them"))
					Recent.clear();
				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("Export", !Registry::All<Exporter>().empty()))
			{
				for (const Registered<Exporter>& exporter : Registry::All<Exporter>())
				{
					const std::string refusal = exporter.Item->Refusal(Work.Scene());
					if (ImGui::MenuItem(exporter.Item->Label.c_str(), nullptr, false, refusal.empty()))
					{
						ExportRequest request;
						request.Path = exporter.Item->Extension.empty()
							? Dialog::Folder("Export to")
							: Dialog::Save("Export", { { exporter.Item->Label, "*" + exporter.Item->Extension } },
								  Work.Project / ("scene" + exporter.Item->Extension));
						if (!request.Path.empty())
							Work.Export(exporter.Item->Name, request);
					}
					Controls::Tip(refusal);
				}
				ImGui::EndMenu();
			}
		}
		if (path == "Window")
		{
			ImGui::Separator();
			for (const Registered<Panel>& panel : Registry::All<Panel>())
				ImGui::MenuItem(std::format("{}  {}", Theme::Icon(panel.Item->Icon),
									panel.Item->Title.empty() ? panel.Item->Name : panel.Item->Title)
									.c_str(),
					nullptr, &panel.Item->Open);

			std::error_code code;
			const std::filesystem::path folder = Work.Project / "Layouts";

			if (std::filesystem::is_directory(folder, code) && ImGui::BeginMenu("Saved Layouts"))
			{
				for (const auto& entry : std::filesystem::directory_iterator(folder, code))
				{
					const std::string name = entry.path().stem().string();
					if (ImGui::MenuItem(name.c_str()))
						Work.RunCommand("Editor.LoadLayout", { name });
				}
				ImGui::EndMenu();
			}
		}
	}

	void Interface::DrawMenu(const std::string& path)
	{
		std::vector<const MenuItem*> items;
		std::set<std::string> inside;

		for (const Registered<MenuItem>& item : Registry::All<MenuItem>())
		{
			if (item.Item->Path == path)
				items.push_back(item.Item);
			else if (item.Item->Path.starts_with(path + "/"))
				inside.insert(item.Item->Path.substr(path.size() + 1,
					item.Item->Path.find('/', path.size() + 1) - path.size() - 1));
		}
		std::ranges::stable_sort(items, std::less(), &MenuItem::Order);
		std::string chosen;
		int group = items.empty() ? 0 : items.front()->Order / 100;
		bool extras = false;

		for (const MenuItem* item : items)
		{
			if (path == "File" && item->Order >= 300 && !extras)
			{
				DrawExtras(path);
				extras = true;
			}
			if (item->Order / 100 != group)
				ImGui::Separator();

			group = item->Order / 100;
			const Command* command = Registry::Find<Command>(item->Command);
			if (!command)
				continue;

			const std::string label =
				std::format("{}  {}", command->Icon.empty() ? "    " : Theme::Icon(command->Icon), command->Label);
			if (ImGui::MenuItem(label.c_str(), command->Shortcut.c_str(), command->IsChecked && command->IsChecked(),
					!command->IsEnabled || command->IsEnabled()))
				chosen = item->Command;
			Controls::Tip(command->Help);
		}
		if (!inside.empty() && !items.empty())
			ImGui::Separator();

		for (const std::string& name : inside)
		{
			if (ImGui::BeginMenu(name.c_str()))
			{
				DrawMenu(path + "/" + name);
				ImGui::EndMenu();
			}
		}
		if (!extras)
			DrawExtras(path);
		if (!chosen.empty())
			Work.RunCommand(chosen);
	}

	void Interface::DrawMenus()
	{
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(Theme::Px(8.0f), Theme::Px(6.0f)));
		if (ImGui::BeginMainMenuBar())
		{
			std::vector<std::string> names = { "File", "Edit", "Select", "Create", "View" };
			for (const Registered<MenuItem>& item : Registry::All<MenuItem>())
			{
				const std::string name = item.Item->Path.substr(0, item.Item->Path.find('/'));
				if (!std::ranges::contains(names, name) && name != "Window" && name != "Tools" && name != "Help")
					names.push_back(name);
			}
			names.insert(names.end(), { "Window", "Tools", "Help" });
			for (const std::string& name : names)
			{
				if (ImGui::BeginMenu(name.c_str()))
				{
					DrawMenu(name);
					ImGui::EndMenu();
				}
			}
			const std::string file = std::format("{}{}",
				Work.File.empty() ? Work.Scene().Name : Work.File.filename().string(), Work.IsChanged() ? " *" : "");
			ImGui::SameLine(std::max(ImGui::GetCursorPosX() + Theme::Px(20.0f),
				ImGui::GetWindowWidth() - ImGui::CalcTextSize(file.c_str()).x - Theme::Px(16.0f)));
			Controls::Quiet(file);
			Window::SetTitle(file + " - IzEngine Editor");
			ImGui::EndMainMenuBar();
		}
		ImGui::PopStyleVar();
	}

	void Interface::DrawToolbar()
	{
		const float height = ImGui::GetFrameHeight() + Theme::Px(12.0f);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(36, 36, 36, 255));
		const ImGuiWindowFlags flags =
			ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking;
		if (ImGui::BeginViewportSideBar("##toolbar", ImGui::GetMainViewport(), ImGuiDir_Up, height, flags))
		{
			std::string chosen;
			const auto button = [&](const std::string& name, bool label)
			{
				const Command* command = Registry::Find<Command>(name);
				if (!command)
					return;

				ImGui::BeginDisabled(command->IsEnabled && !command->IsEnabled());
				const bool lit = command->IsChecked && command->IsChecked();
				const std::string tip = command->Shortcut.empty()
					? command->Label
					: std::format("{} ({})", command->Label, command->Shortcut);

				if (label ? Controls::TextButton(Theme::Icon(command->Icon), command->Label.c_str(), tip.c_str(), lit)
						  : Controls::IconButton(Theme::Icon(command->Icon), tip.c_str(), lit))
					chosen = name;

				ImGui::EndDisabled();
				ImGui::SameLine();
			};
			const auto line = []
			{
				ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
				ImGui::SameLine();
			};
			button("File.Save", false);
			button("File.Open", false);
			line();
			button("Edit.Undo", false);
			button("Edit.Redo", false);
			line();

			if (Controls::TextButton(Theme::Icon("plus"), "Create", "Adds something to the scene"))
				ImGui::OpenPopup("##create");
			if (ImGui::BeginPopup("##create"))
			{
				DrawMenu("Create");
				ImGui::EndPopup();
			}
			ImGui::SameLine();
			std::vector<const ToolbarButton*> buttons;
			for (const Registered<ToolbarButton>& item : Registry::All<ToolbarButton>())
				buttons.push_back(item.Item);

			std::ranges::stable_sort(buttons, [](const ToolbarButton* a, const ToolbarButton* b)
				{ return std::tie(a->Group, a->Order) < std::tie(b->Group, b->Order); });
			std::string group;
			for (const ToolbarButton* item : buttons)
			{
				if (item == buttons.front() || item->Group != group)
					line();

				group = item->Group;
				button(item->Command, item->ShowLabel);
			}
			const float side = ImGui::GetFrameHeight();
			ImGui::SameLine(ImGui::GetWindowWidth() - (side + ImGui::GetStyle().ItemSpacing.x) * 3.0f
				- ImGui::GetStyle().WindowPadding.x);
			button("Editor.Search", false);
			button("Editor.Plugins", false);
			button("Editor.Preferences", false);

			if (!chosen.empty())
				Work.RunCommand(chosen);
		}
		ImGui::End();
		ImGui::PopStyleColor();
	}

	void Interface::DrawStatusBar()
	{
		const float height = ImGui::GetFrameHeight() + Theme::Px(6.0f);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(30, 30, 30, 255));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(Theme::Px(6.0f), Theme::Px(3.0f)));

		const ImGuiWindowFlags flags =
			ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking;
		if (ImGui::BeginViewportSideBar("##status", ImGui::GetMainViewport(), ImGuiDir_Down, height, flags))
		{
			if (Controls::TextButton(Theme::Icon("folder-tree"), "Content", "Shows the Content Browser"))
				Work.ShowPanel("Content Browser");

			ImGui::SameLine();
			const size_t failures = OutputLog::Failures();
			if (failures)
				ImGui::PushStyleColor(ImGuiCol_Text, Theme::Bad);
			if (Controls::TextButton(Theme::Icon("terminal"),
					failures ? std::format("{} errors###log", failures).c_str() : "Output Log###log",
					"Shows the Output Log"))
				Work.ShowPanel("Output Log");
			if (failures)
				ImGui::PopStyleColor();

			ImGui::SameLine();
			const std::vector<LogLine> last = OutputLog::Last(1);
			const std::vector<Ref<Job>> jobs = Jobs::List();
			const std::string where =
				std::format("{}   {}", Work.Renderer().Device().Api == RHI::Api::DX9 ? "DirectX 9" : "DirectX 11",
					Work.IsChanged() ? "Not saved" : "Saved");
			const float right = ImGui::CalcTextSize(where.c_str()).x + Theme::Px(12.0f);
			const float running = jobs.empty() ? 0.0f : Theme::Px(360.0f);

			if (!last.empty())
			{
				const ImVec2 at = ImGui::GetCursorScreenPos();
				const float end = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - right - running - Theme::Px(8.0f);

				ImGui::PushClipRect(at, ImVec2(end, at.y + height), true);
				Controls::Quiet(last.front().Text);
				ImGui::PopClipRect();
			}
			if (!jobs.empty())
			{
				const Job& job = *jobs.front();
				ImGui::SameLine(ImGui::GetWindowWidth() - right - running);
				const std::string text = job.Text().empty() ? job.Name : std::format("{}: {}", job.Name, job.Text());
				const float done = job.Progress();

				ImGui::ProgressBar(done > 0.0f ? done : -static_cast<float>(ImGui::GetTime()),
					ImVec2(running - ImGui::GetFrameHeight() - Theme::Px(12.0f), 0.0f), text.c_str());
				if (ImGui::IsItemClicked())
					Work.ShowPanel("Jobs");

				Controls::Tip(jobs.size() > 1 ? std::format("{}\n{} more waiting", text, jobs.size() - 1) : text);
				ImGui::SameLine();

				if (Controls::IconButton(Theme::Icon("xmark"), "Cancel"))
					jobs.front()->Cancel();
			}
			ImGui::SameLine(ImGui::GetWindowWidth() - right);
			ImGui::AlignTextToFramePadding();
			Controls::Quiet(where);
		}
		ImGui::End();
		ImGui::PopStyleVar();
		ImGui::PopStyleColor();
	}

	void Interface::DrawPanels()
	{
		// Indexed, and held by name: drawing one may add or remove others.
		std::vector<std::string> names;
		for (const Registered<Panel>& panel : Registry::All<Panel>())
			names.push_back(panel.Item->Name);

		for (const std::string& name : names)
		{
			Panel* panel = Registry::Find<Panel>(name);
			if (!panel || !panel->Open || (OnlyViewport && panel != Scene))
				continue;

			const std::string title = Title(*panel);
			if (!ImGui::FindWindowByName(title.c_str()) && panel->Side != DockSide::Floating)
				ImGui::SetNextWindowDockID(DockOf(panel->Side), ImGuiCond_FirstUseEver);
			if (panel->Side == DockSide::Floating)
			{
				const ImGuiViewport* main = ImGui::GetMainViewport();
				ImGui::SetNextWindowSize(ImVec2(Theme::Px(760.0f), Theme::Px(520.0f)), ImGuiCond_FirstUseEver);
				ImGui::SetNextWindowPos(ImVec2(main->Pos.x + main->Size.x * 0.5f, main->Pos.y + main->Size.y * 0.5f),
					ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
			}
			if (!Settling && !Focus.empty() && Focus.front() == name)
			{
				ImGui::SetNextWindowFocus();
				Focus.pop_front();
			}
			ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
			if (panel == Scene)
			{
				flags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
				if (OnlyViewport)
				{
					const ImGuiViewport* main = ImGui::GetMainViewport();
					ImGui::SetNextWindowPos(main->Pos);
					ImGui::SetNextWindowSize(main->Size);
					flags |=
						ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings;
				}
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
			}
			const bool shown =
				ImGui::Begin(OnlyViewport ? "##only" : title.c_str(), panel == Scene ? nullptr : &panel->Open, flags);
			if (panel == Scene)
				ImGui::PopStyleVar();
			if (shown)
			{
				ImGuiErrorRecoveryState state;
				ImGui::ErrorRecoveryStoreState(&state);
				try
				{
					panel->Draw(Work);
				}
				catch (const std::exception& e)
				{
					ImGui::ErrorRecoveryTryToRecoverState(&state);
					panel->Open = false;
					Work.Notify(std::format("{} was closed: {}", name, e.what()), true);
				}
			}
			ImGui::End();
		}
	}

	void Interface::DrawQuestions()
	{
		if (!LayoutName.empty())
			ImGui::OpenPopup("Save layout###layout");

		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		if (ImGui::BeginPopupModal("Save layout###layout", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			ImGui::SetNextItemWidth(Theme::Px(260.0f));
			if (ImGui::IsWindowAppearing())
				ImGui::SetKeyboardFocusHere();

			const bool entered = ImGui::InputText("##name", &LayoutName,
				ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
			const bool save = ImGui::Button("Save", ImVec2(Theme::Px(90.0f), 0.0f)) || entered;

			ImGui::SameLine();
			if (save || ImGui::Button("Cancel", ImVec2(Theme::Px(90.0f), 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
			{
				if (save && !LayoutName.empty())
					Work.RunCommand("Editor.SaveLayout", { LayoutName });

				LayoutName.clear();
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
		std::erase_if(Questions, [](const Question& asked) { return asked.Holds && !asked.Holds(); });
		if (Questions.empty())
		{
			if (ImGui::BeginPopupModal("###question"))
			{
				ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
			return;
		}
		const Question question = Questions.front();
		const std::string title = question.Title + "###question";

		if (!ImGui::IsPopupOpen(title.c_str()))
			ImGui::OpenPopup(title.c_str());

		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(Theme::Px(16.0f), Theme::Px(14.0f)));

		if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			ImGui::PushTextWrapPos(Theme::Px(440.0f));
			ImGui::TextUnformatted(question.Text.c_str());
			ImGui::PopTextWrapPos();
			ImGui::Dummy(ImVec2(Theme::Px(440.0f), Theme::Px(8.0f)));

			int answer = -1;
			for (size_t i = 0; i < question.Answers.size(); i++)
			{
				if (i)
					ImGui::SameLine();
				else
					ImGui::PushStyleColor(ImGuiCol_Button, Theme::Accent);
				if (ImGui::Button(question.Answers[i].first.c_str(), ImVec2(Theme::Px(130.0f), 0.0f)))
					answer = static_cast<int>(i);
				if (!i)
					ImGui::PopStyleColor();
			}
			if (ImGui::IsKeyPressed(ImGuiKey_Enter, false))
				answer = 0;
			if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
				answer = static_cast<int>(question.Answers.size()) - 1;
			if (answer >= 0)
			{
				ImGui::CloseCurrentPopup();
				Questions.pop_front();

				if (const std::function<void()>& action = question.Answers[static_cast<size_t>(answer)].second)
					action();
			}
			ImGui::EndPopup();
		}
		ImGui::PopStyleVar();
	}

	void Interface::DrawSearch()
	{
		if (Searching && !ImGui::IsPopupOpen("##commands"))
			ImGui::OpenPopup("##commands");

		const ImGuiViewport* main = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(ImVec2(main->Pos.x + main->Size.x * 0.5f, main->Pos.y + Theme::Px(90.0f)),
			ImGuiCond_Always, ImVec2(0.5f, 0.0f));
		ImGui::SetNextWindowSize(ImVec2(Theme::Px(560.0f), Theme::Px(400.0f)));

		if (!ImGui::BeginPopup("##commands"))
		{
			Searching = false;
			return;
		}
		if (ImGui::IsWindowAppearing())
			ImGui::SetKeyboardFocusHere();
		if (Controls::Search("command", SearchText, "Type what you want to do"))
			SearchAt = 0;

		std::vector<const Command*> found;
		for (const Registered<Command>& command : Registry::All<Command>())
		{
			if ((SearchText.empty()
					|| Controls::Matches(command.Item->Label + " " + command.Item->Name + " " + command.Item->Help,
						SearchText))
				&& (!command.Item->IsEnabled || command.Item->IsEnabled()))
				found.push_back(command.Item);
		}
		std::ranges::stable_sort(found, [this](const Command* a, const Command* b)
			{ return Controls::Matches(a->Label, SearchText) > Controls::Matches(b->Label, SearchText); });
		const int count = static_cast<int>(found.size());
		if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
			SearchAt++;
		if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
			SearchAt--;

		SearchAt = std::clamp(SearchAt, 0, std::max(count - 1, 0));
		std::string chosen;
		if (count && ImGui::IsKeyPressed(ImGuiKey_Enter, false))
			chosen = found[static_cast<size_t>(SearchAt)]->Name;
		if (ImGui::BeginChild("##found"))
		{
			for (int i = 0; i < count; i++)
			{
				const Command& command = *found[static_cast<size_t>(i)];
				ImGui::PushID(i);
				if (ImGui::Selectable("##row", i == SearchAt))
					chosen = command.Name;
				if (i == SearchAt && (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_UpArrow)))
					ImGui::SetScrollHereY(0.5f);

				ImGui::SameLine(Theme::Px(4.0f));
				ImGui::TextUnformatted(
					std::format("{}  {}", command.Icon.empty() ? "     " : Theme::Icon(command.Icon), command.Label)
						.c_str());
				ImGui::SameLine();
				Controls::Quiet(command.Help);

				if (!command.Shortcut.empty())
				{
					ImGui::SameLine(
						ImGui::GetWindowWidth() - ImGui::CalcTextSize(command.Shortcut.c_str()).x - Theme::Px(16.0f));
					Controls::Quiet(command.Shortcut);
				}
				ImGui::PopID();
			}
		}
		ImGui::EndChild();
		if (!chosen.empty())
		{
			Searching = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
		if (!chosen.empty())
			Work.RunCommand(chosen);
	}
}
