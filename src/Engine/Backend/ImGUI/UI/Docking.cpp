#include "Docking.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Plugins/Registry.hpp"

namespace IzEngine
{
	bool Docking::IsOn()
	{
#ifdef IMGUI_HAS_DOCK
		return UI::Desc.Docking;
#else
		return false;
#endif
	}

	// Ahead of the frame, the only time ImGui takes a whole layout.
	void Docking::Begin()
	{
		if (Loaded.empty())
			return;

		ImGui::LoadIniSettingsFromMemory(Loaded.c_str(), Loaded.size());
		ReadCollapsed(Loaded);
		Loaded.clear();
	}

	std::string Docking::Save()
	{
		// ImGui skips the sections it does not know.
		std::string layout = ImGui::SaveIniSettingsToMemory();
		for (const auto& [name, window] : Collapsed)
			layout +=
				std::format("[Collapsed][{}]\nEdge={}\nNode={}\n\n", name, static_cast<int>(window.Edge), window.Node);
		return layout;
	}

	void Docking::Load(const std::string& layout)
	{
		Loaded = layout;
	}

	// Every window back to its side, with the given ones in front and some sides put away in their strips.
	void Docking::Reset(const std::vector<std::string>& front, const std::vector<DockSide>& away)
	{
		Rebuild = true;
		Away = away;
		Settling = SettlingFrames;
		Collapsed.clear();
		Peeked.clear();
		Wanted.insert(Wanted.begin(), front.begin(), front.end());
	}

	void Docking::Focus(const std::string& name)
	{
		if (IsCollapsed(name))
			Peek(name);
		else if (IsOn())
			Wanted.push_back(name);
	}

	// The area the windows dock into. Hidden, it keeps their places while something covers all of it.
	void Docking::Space(bool hidden)
	{
#ifdef IMGUI_HAS_DOCK
		if (!IsOn())
			return;

		const ImGuiID space = ImGui::GetID("IzEngineDock");
		// Not in the first frame without the strips, whose size still leaves room for them.
		if (Rebuild && !std::exchange(HadStrips, false))
		{
			Rebuild = false;
			Build(space);
			Settling = SettlingFrames;
		}
		if (!hidden)
		{
			// The first has the whole width of the screen.
			for (const DockSide edge : { DockSide::Bottom, DockSide::Left, DockSide::Right })
				DrawStrip(edge);
		}
		ImGui::DockSpaceOverViewport(space, ImGui::GetMainViewport(),
			hidden ? ImGuiDockNodeFlags_KeepAliveOnly : ImGuiDockNodeFlags_None);
		Settling = std::max(Settling - 1, 0);
		if (!hidden)
			DrawButtons(space);

		const Frame* next = Wanted.empty() ? nullptr : Registry::Find<Frame>(Wanted.front());
		if (!Wanted.empty() && (!next || !next->Open || IsCollapsed(next->Name)))
			Wanted.pop_front();
#endif
	}

	// Ahead of ImGui::Begin. Only a window without a place in the layout is given one.
	void Docking::Place(const Frame& frame)
	{
#ifdef IMGUI_HAS_DOCK
		if (frame.Side == DockSide::Floating)
		{
			const ImGuiViewport* main = ImGui::GetMainViewport();
			ImGui::SetNextWindowSize(ImVec2(Theme::Px(760.0f), Theme::Px(520.0f)), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowPos(ImVec2(main->Pos.x + main->Size.x * 0.5f, main->Pos.y + main->Size.y * 0.5f),
				ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		}
		else if (!ImGui::FindWindowByName(frame.Label().c_str()))
			ImGui::SetNextWindowDockID(Find(frame.Side), ImGuiCond_FirstUseEver);

		if (!Settling && !Wanted.empty() && Wanted.front() == frame.Name)
		{
			ImGui::SetNextWindowFocus();
			Wanted.pop_front();
		}
#endif
	}

	uint32_t Docking::Find(DockSide side)
	{
#ifdef IMGUI_HAS_DOCK
		for (const Registered<Frame>& frame : Registry::All<Frame>())
		{
			const ImGuiWindow* window = frame.Item->Side == side && frame.Item->Open
				? ImGui::FindWindowByName(frame.Item->Label().c_str())
				: nullptr;
			if (window && window->DockId)
				return window->DockId;
		}
#endif
		return side == DockSide::Right ? Find(DockSide::RightTop) : 0;
	}

	void Docking::Build(uint32_t space)
	{
#ifdef IMGUI_HAS_DOCK
		ImGui::DockBuilderRemoveNode(space);
		ImGui::DockBuilderAddNode(space, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodeSize(space, ImGui::GetMainViewport()->WorkSize);

		std::map<DockSide, ImGuiID> nodes;
		ImGuiID& center = nodes[DockSide::Center] = space;
		const bool hasLeft = std::ranges::any_of(Registry::All<Frame>(),
			[](const Registered<Frame>& frame) { return frame.Item->Side == DockSide::Left; });

		nodes[DockSide::Right] = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.24f, nullptr, &center);
		nodes[DockSide::Bottom] = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.30f, nullptr, &center);
		if (hasLeft)
			nodes[DockSide::Left] = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.22f, nullptr, &center);

		nodes[DockSide::Right] = ImGui::DockBuilderSplitNode(nodes[DockSide::Right], ImGuiDir_Down, 0.60f, nullptr,
			&nodes[DockSide::RightTop]);

		for (const Registered<Frame>& frame : Registry::All<Frame>())
		{
			const auto node = nodes.find(frame.Item->Side);
			if (node == nodes.end())
				continue;

			ImGui::DockBuilderDockWindow(frame.Item->Label().c_str(), node->second);
			if (std::ranges::contains(Away, node->first))
				Collapsed[frame.Item->Name] = { node->first, node->second };
		}
		ImGui::DockBuilderFinish(space);
#endif
	}
}
