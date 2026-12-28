#include "Docking.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Plugins/Registry.hpp"

// Docked windows put away in strips at the edges of the screen, from which a click slides them out.
namespace IzEngine
{
	constexpr const char* CollapsedSection = "[Collapsed][";

	bool Docking::IsCollapsed(const std::string& name)
	{
		return IsOn() && Collapsed.contains(name);
	}

	bool Docking::IsPeeked(const std::string& name)
	{
		return IsCollapsed(name) && Peeked == name;
	}

	// Until another window is clicked. It is still in its strip.
	void Docking::Peek(const std::string& name)
	{
		Peeked = name;
		Peeking = true;
	}

	// Docked again, with all that were put away together with it.
	void Docking::Expand(const std::string& name)
	{
		const auto window = Collapsed.find(name);
		if (window == Collapsed.end())
			return;

		const uint32_t node = window->second.Node;
		std::erase_if(Collapsed, [&](const auto& entry) { return entry.second.Node == node; });
		Peeked.clear();
		Settling = SettlingFrames;
		Wanted.push_back(name);
	}

	void Docking::ReadCollapsed(const std::string& layout)
	{
		std::istringstream lines(layout);
		CollapsedWindow* window = nullptr;

		Collapsed.clear();
		Peeked.clear();
		for (std::string line; std::getline(lines, line);)
		{
			while (!line.empty() && line.back() == '\r')
				line.pop_back();

			if (line.starts_with('['))
			{
				const std::string_view section = CollapsedSection;
				window = line.starts_with(section) && line.ends_with(']')
					? &Collapsed[line.substr(section.size(), line.size() - section.size() - 1)]
					: nullptr;
			}
			else if (window && line.starts_with("Edge="))
				window->Edge = static_cast<DockSide>(std::atoi(line.c_str() + 5));
			else if (window && line.starts_with("Node="))
				window->Node = std::strtoul(line.c_str() + 5, nullptr, 10);
		}
		// One without a strip to be in could never be opened again.
		std::erase_if(Collapsed,
			[](const auto& entry)
			{
				const DockSide edge = entry.second.Edge;
				return edge != DockSide::Left && edge != DockSide::Right && edge != DockSide::Bottom;
			});
	}

#ifdef IMGUI_HAS_DOCK
	// Of a window that is docked around the middle, not in it.
	static ImGuiDockNode* NodeOf(const Frame& frame)
	{
		const ImGuiWindow* window = frame.Open ? ImGui::FindWindowByName(frame.Label().c_str()) : nullptr;
		ImGuiDockNode* node = window && (window->Active || window->WasActive) ? window->DockNode : nullptr;
		return node && !node->IsCentralNode() && ImGui::DockNodeGetRootNode(node)->CentralNode ? node : nullptr;
	}

	static DockSide EdgeOf(ImGuiDockNode& node)
	{
		const ImRect middle = ImGui::DockNodeGetRootNode(&node)->CentralNode->Rect();
		const ImVec2 at = node.Rect().GetCenter();
		return at.x < middle.Min.x ? DockSide::Left : at.x > middle.Max.x ? DockSide::Right : DockSide::Bottom;
	}

	static ImGuiDir DirectionOf(DockSide edge)
	{
		return edge == DockSide::Left ? ImGuiDir_Left : edge == DockSide::Right ? ImGuiDir_Right : ImGuiDir_Down;
	}
#endif

	// With all windows it shares its place with.
	void Docking::Collapse(const std::string& name)
	{
#ifdef IMGUI_HAS_DOCK
		const Frame* picked = Registry::Find<Frame>(name);
		ImGuiDockNode* node = picked ? NodeOf(*picked) : nullptr;
		if (!node)
			return;

		const DockSide edge = EdgeOf(*node);
		for (const Registered<Frame>& frame : Registry::All<Frame>())
		{
			if (NodeOf(*frame.Item) == node)
				Collapsed[frame.Item->Name] = { edge, node->ID };
		}
#endif
	}

	void Docking::DrawStrip(DockSide edge)
	{
#ifdef IMGUI_HAS_DOCK
		std::vector<const Frame*> frames;
		for (const Registered<Frame>& frame : Registry::All<Frame>())
		{
			const auto window = Collapsed.find(frame.Item->Name);
			if (frame.Item->Open && window != Collapsed.end() && window->second.Edge == edge)
				frames.push_back(frame.Item);
		}
		const bool stays = edge == DockSide::Bottom && Footer;
		if (frames.empty() && !stays)
			return;

		HadStrips |= !stays;
		const ImGuiDir direction = DirectionOf(edge);
		const std::string name = std::format("##strip{}", static_cast<int>(edge));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(Theme::Px(4.0f), Theme::Px(4.0f)));

		if (ImGui::BeginViewportSideBar(name.c_str(), ImGui::GetMainViewport(), direction, ImGui::GetFrameHeight(),
				ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking))
		{
			for (const Frame* frame : frames)
			{
				const std::string& title = frame->Title.empty() ? frame->Name : frame->Title;
				if (Controls::EdgeTab(Theme::Icon(frame->Icon), title, direction, IsPeeked(frame->Name)))
					IsPeeked(frame->Name) ? Peeked.clear() : Peek(frame->Name);
				if (edge == DockSide::Bottom)
					ImGui::SameLine();
			}
			if (stays)
				Footer();
		}
		ImGui::End();
		ImGui::PopStyleVar(2);
#endif
	}

	// Beside the close button of every group around the middle.
	void Docking::DrawButtons(uint32_t space)
	{
#ifdef IMGUI_HAS_DOCK
		std::map<ImGuiID, std::string> groups;
		for (const Registered<Frame>& frame : Registry::All<Frame>())
		{
			const ImGuiDockNode* node = NodeOf(*frame.Item);
			if (node && ImGui::DockNodeGetRootNode(const_cast<ImGuiDockNode*>(node))->ID == space)
				groups.try_emplace(node->ID, frame.Item->Name);
		}
		for (const auto& [id, name] : groups)
		{
			ImGuiDockNode* node = ImGui::DockBuilderGetNode(id);
			if (!ImGui::DockNodeBeginAmendTabBar(node))
				continue;

			// ImGui puts it behind the last tab. The close button is at the end of the bar.
			ImGuiTabBar& bar = *node->TabBar;
			if (ImGuiTabItem* tab = ImGui::TabBarFindTabByID(&bar, ImGui::GetID("###collapse")))
				tab->Offset = std::max(tab->Offset, bar.BarRect.GetWidth() - tab->Width);

			const DockSide edge = EdgeOf(*node);
			const char* icon = edge == DockSide::Left ? "angles-left"
				: edge == DockSide::Right			  ? "angles-right"
													  : "angles-down";
			if (ImGui::TabItemButton(std::format("{}###collapse", Theme::Icon(icon)).c_str(),
					ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip))
				Collapse(name);
			Controls::Tip("Collapse to the edge");
			ImGui::DockNodeEndAmendTabBar();
		}
#endif
	}

	// Beside its strip and over the others, as large as it was when it was docked. From the bottom, as wide as the screen.
	bool Docking::BeginPeek(Frame& frame)
	{
#ifdef IMGUI_HAS_DOCK
		const CollapsedWindow window = Collapsed.at(frame.Name);
		const ImGuiDockNode* node = ImGui::DockBuilderGetNode(window.Node);
		const ImGuiViewport* main = ImGui::GetMainViewport();
		const bool right = window.Edge == DockSide::Right;
		const bool bottom = window.Edge == DockSide::Bottom;

		const ImVec2 at(bottom ? main->Pos.x : main->WorkPos.x, main->WorkPos.y);
		const ImVec2 all(bottom ? main->Size.x : main->WorkSize.x, main->WorkSize.y);
		const ImVec2 size = node ? node->SizeRef : ImVec2(all.x * 0.25f, all.y * 0.3f);
		const ImVec2 least(bottom ? all.x : Theme::Px(160.0f), bottom ? Theme::Px(120.0f) : all.y);

		ImGui::SetNextWindowViewport(main->ID);
		ImGui::SetNextWindowPos(ImVec2(at.x + (right ? all.x : 0.0f), at.y + (bottom ? all.y : 0.0f)), ImGuiCond_Always,
			ImVec2(right ? 1.0f : 0.0f, bottom ? 1.0f : 0.0f));
		ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSizeConstraints(least, ImVec2(std::max(all.x, least.x), std::max(all.y, least.y)));

		const bool begins = std::exchange(Peeking, false);
		if (begins)
			ImGui::SetNextWindowFocus();

		const bool shown = ImGui::Begin(("##peek" + frame.Name).c_str(), nullptr,
			frame.Flags | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking
				| ImGuiWindowFlags_NoSavedSettings);

		if (!begins && !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
			Peeked.clear();
		if (!shown)
			return false;

		const float side = ImGui::GetFrameHeight();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(frame.Caption().c_str());
		ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - side * 2.0f);

		if (Controls::IconButton(Theme::Icon("thumbtack"), "Dock it again"))
			Expand(frame.Name);
		ImGui::SameLine(0.0f, 0.0f);
		if (Controls::IconButton(Theme::Icon("xmark"), "Close"))
			frame.Open = false;
		ImGui::Separator();
		return true;
#else
		return false;
#endif
	}
}
