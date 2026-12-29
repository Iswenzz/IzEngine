#include "Interface.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Core/System/Window.hpp"
#include "Engine/Renderer/Renderer.hpp"

namespace IzEngine::Editor
{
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
		}
		if (path == "Window")
		{
			ImGui::Separator();
			for (const Registered<Frame>& window : Registry::All<Frame>())
			{
				if (!ImGui::MenuItem(window.Item->Caption().c_str(), nullptr, window.Item->Open))
					continue;
				if (window.Item->Open)
					window.Item->Open = false;
				else
					Work.ShowPanel(window.Item->Name);
			}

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
				if (!std::ranges::contains(names, name) && name != "Window" && name != "Tools" && name != "Help"
					&& name != "Platforms")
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
			const float three = (side + ImGui::GetStyle().ItemSpacing.x) * 3.0f;
			const float middle = (ImGui::GetWindowWidth() - three) * 0.5f;
			ImGui::SameLine(std::max(middle, ImGui::GetCursorPosX()));
			for (const char* command : { "Play.Start", "Play.Pause", "Play.Stop" })
				button(command, false);

			DrawPlatforms();
			ImGui::SameLine(ImGui::GetWindowWidth() - three - ImGui::GetStyle().WindowPadding.x);
			button("Editor.Search", false);
			button("Editor.Plugins", false);
			button("Editor.Preferences", false);

			if (!chosen.empty())
				Work.RunCommand(chosen);
		}
		ImGui::End();
		ImGui::PopStyleColor();
	}

	// Where a game is made into a program.
	void Interface::DrawPlatforms()
	{
		if (Controls::TextButton(Theme::Icon("desktop"), "Platforms", "Makes a program of this game"))
			ImGui::OpenPopup("##platforms");
		if (!ImGui::BeginPopup("##platforms"))
			return;

		ImGui::SeparatorText(GamePackage::Platform);
		DrawMenu("Platforms");
		ImGui::EndPopup();
	}

	// What somebody waits for stands in front as long as it runs. The strip at the bottom is easily overlooked.
	void Interface::ShowJobs()
	{
		std::set<uint64_t> running;
		for (const Ref<Job>& job : Jobs::List())
		{
			if (!job->InFront || job->IsOver())
				continue;

			running.insert(job->Id);
			if (!Waits.contains(job->Id))
				Waits[job->Id] = Notifications::Push({ .Duration = Notifications::Stays,
					.Buttons = { { "Cancel", [job] { job->Cancel(); } },
						{ "Output Log", [this] { Work.ShowPanel("Output Log"); } } } });

			if (Notification* shown = Notifications::Find(Waits[job->Id]))
			{
				shown->Message = job->Text().empty() ? job->Name : std::format("{}\n{}", job->Name, job->Text());
				shown->Progress = job->Progress();
			}
		}
		std::erase_if(Waits,
			[&](const auto& wait)
			{
				if (running.contains(wait.first))
					return false;
				Notifications::Dismiss(wait.second);
				return true;
			});
	}

	// From the right end of the bar at the bottom, towards the windows that are put away in it.
	void Interface::DrawStatus()
	{
		const std::string where =
			std::format("{}   {}", Work.Renderer().Device().Api == RHI::Api::DX9 ? "DirectX 9" : "DirectX 11",
				Work.IsChanged() ? "Not saved" : "Saved");
		const float gap = Theme::Px(12.0f);
		const float start = ImGui::GetCursorPosX();
		float at = ImGui::GetWindowWidth() - ImGui::CalcTextSize(where.c_str()).x - gap;

		ImGui::SetCursorPosX(std::max(at, start));
		ImGui::AlignTextToFramePadding();
		Controls::Quiet(where);

		if (Work.Game())
		{
			const char* hint = Work.Paused ? "Paused"
				: Scene->IsPlaying()	   ? "Esc stops   Shift+F1 frees the mouse"
										   : "Click the picture to go on   Esc stops";
			at -= ImGui::CalcTextSize(hint).x + gap * 2.0f;
			ImGui::SameLine(std::max(at, start));
			ImGui::TextUnformatted(hint);
		}

		const std::vector<Ref<Job>> jobs = Jobs::List();
		if (const float wide = std::min(Theme::Px(360.0f), at - start - gap); !jobs.empty() && wide > Theme::Px(80.0f))
		{
			const Job& job = *jobs.front();
			const std::string text = job.Text().empty() ? job.Name : std::format("{}: {}", job.Name, job.Text());
			const float done = job.Progress();

			at -= wide + gap;
			ImGui::SameLine(at);
			ImGui::ProgressBar(done > 0.0f ? done : -static_cast<float>(ImGui::GetTime()),
				ImVec2(wide - ImGui::GetFrameHeight(), 0.0f), text.c_str());
			if (ImGui::IsItemClicked())
				Work.ShowPanel("Jobs");

			Controls::Tip(jobs.size() > 1 ? std::format("{}\n{} more waiting", text, jobs.size() - 1) : text);
			ImGui::SameLine(0.0f, 0.0f);
			if (Controls::IconButton(Theme::Icon("xmark"), "Cancel"))
				jobs.front()->Cancel();
		}
		if (const size_t failures = OutputLog::Failures())
		{
			const std::string label = std::format("{} error{}###errors", failures, failures == 1 ? "" : "s");
			const std::string icon = Theme::Icon("triangle-exclamation");
			const float wide = ImGui::CalcTextSize((icon + "  " + label).c_str(), nullptr, true).x
				+ ImGui::GetStyle().FramePadding.x * 2.0f;

			ImGui::SameLine(std::max(at - wide - gap, start));
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::Bad);
			if (Controls::TextButton(icon.c_str(), label.c_str(), "Shows the Output Log"))
				Work.ShowPanel("Output Log");
			ImGui::PopStyleColor();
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
					ImGui::PushStyleColor(ImGuiCol_Button, Theme::Accent());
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
