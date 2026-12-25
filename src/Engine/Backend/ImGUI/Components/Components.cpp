#include "Components.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

namespace
{
	constexpr auto SectionHeaderColor = ImVec4(0.00f, 0.00f, 0.00f, 0.45f);
	constexpr auto SectionHeaderHoveredColor = ImVec4(0.00f, 0.00f, 0.00f, 0.35f);
	constexpr auto SectionBodyColor = ImVec4(0.00f, 0.00f, 0.00f, 0.20f);

	constexpr float PropertyLabelRatio = 0.42f;

	float SectionRounding()
	{
		return ImGui::GetFontSize() * 0.3f;
	}

	vec2 SectionPadding()
	{
		const ImGuiStyle& style = ImGui::GetStyle();
		return { style.ItemSpacing.x * 1.25f, style.ItemSpacing.y };
	}
}

namespace ImGui
{
	MarkdownConfig MarkConfig;
	std::tuple<ImColor, ImColor> RainbowTuple;

	ImFont* H1 = nullptr;
	ImFont* H2 = nullptr;
	ImFont* H3 = nullptr;

	void PushID(const UUID& uuid)
	{
		PushID(uuid.String.c_str());
	}

	bool Button(const std::string& label, bool* v, const vec2& size)
	{
		Button(label.c_str(), size);

		bool clicked = IsItemClicked();
		if (v && clicked)
			*v = !*v;
		return clicked;
	}

	bool Button(const std::string& label, const std::string& id, bool* v, const vec2& size)
	{
		PushID(id.c_str());
		Button(label.c_str(), size);
		PopID();

		bool clicked = IsItemClicked();
		if (v && clicked)
			*v = !*v;
		return clicked;
	}

	bool ButtonToggle(const std::string& label, const std::string& id, bool* v, const vec2& size)
	{
		if (*v)
		{
			PushStyleColor(ImGuiCol_Button, GetStyleColorVec4(ImGuiCol_ButtonActive));
			PushStyleColor(ImGuiCol_ButtonHovered, GetStyleColorVec4(ImGuiCol_ButtonActive));
		}
		PushID(id.c_str());
		Button(label.c_str(), size);
		PopID();

		if (*v)
			PopStyleColor(2);

		bool clicked = IsItemClicked();
		if (clicked)
			*v = !*v;
		return clicked;
	}

	bool Toggle(const std::string& id, bool* v, const vec2& defaultSize)
	{
		ImGuiContext& g = *GImGui;
		ImGuiStyle& style = g.Style;
		vec2 p = GetCursorScreenPos();
		ImDrawList* draw = GetWindowDrawList();

		float fontSize = g.FontSize;
		float height = fontSize + style.FramePadding.y / 2.0f;
		float width = height + style.FramePadding.x * 2.5f;
		float radius = height * 0.5f;
		vec2 size = CalcItemSize(defaultSize, width, height);

		InvisibleButton(id.c_str(), size);
		bool clicked = IsItemClicked();
		if (clicked)
			*v = !*v;

		const float ANIM_SPEED = 0.08f;
		float t = *v ? 1.0f : 0.0f;

		if (g.LastActiveId == g.CurrentWindow->GetID(id.c_str()))
		{
			float t_anim = ImSaturate(g.LastActiveIdTimer / ANIM_SPEED);
			t = *v ? (t_anim) : (1.0f - t_anim);
		}
		const ImU32 color = IsItemHovered()
			? GetColorU32(ImLerp({ 0.78f, 0.78f, 0.78f, 1.0f }, { 0.64f, 0.83f, 0.34f, 1.0f }, t))
			: GetColorU32(ImLerp({ 0.85f, 0.85f, 0.85f, 1.0f }, { 0.56f, 0.83f, 0.26f, 1.0f }, t));
		const ImU32 white = GetColorU32({ 1, 1, 1, 1 });

		draw->AddRectFilled(p, { p.x + size.x, p.y + size.y }, color, size.y * 0.5f);
		draw->AddCircleFilled({ p.x + radius + t * (size.x - radius * 2.0f), p.y + radius }, radius - 1.5f, white);

		return clicked;
	}

	bool Combo(const std::string& label, int* item, const std::vector<std::string>& items, int maxHeight)
	{
		std::vector<const char*> list;
		for (const auto& item : items)
			list.push_back(item.c_str());

		return Combo(label.c_str(), item, list.data(), list.size(), maxHeight);
	}

	bool ComboAnchor(const std::string& label, vec2* anchor)
	{
		constexpr std::array<const char*, 9> names = { "Top Left", "Top", "Top Right", "Left", "Center", "Right",
			"Bottom Left", "Bottom", "Bottom Right" };

		const glm::ivec2 step = glm::clamp(glm::ivec2(glm::round(*anchor * 2.0f)), 0, 2);
		int index = step.y * 3 + step.x;

		Property(label);
		if (!Combo(std::format("##{}", label).c_str(), &index, names.data(), names.size()))
			return false;

		*anchor = vec2(index % 3, index / 3) * 0.5f;
		return true;
	}

	bool ComboSizing(const std::string& label, Sizing* sizing)
	{
		constexpr std::array<const char*, 4> names = { "Fixed", "Percent", "Fit", "Fill" };

		int index = static_cast<int>(*sizing);
		Property(label);
		if (!Combo(std::format("##{}", label).c_str(), &index, names.data(), names.size()))
			return false;

		*sizing = static_cast<Sizing>(index);
		return true;
	}

	void PlacementEditor(Placement& placement)
	{
		Property("Position");
		DragFloat2("##position", &placement.Position.x);
		Property("Size");
		DragFloat2("##size", &placement.Size.x);
		ComboSizing("Width", &placement.Width);
		ComboSizing("Height", &placement.Height);
		ComboAnchor("Anchor", &placement.Anchor);
		ComboAnchor("Pivot", &placement.Pivot);
	}

	bool CollapsingHeader(const std::string& label, bool open, ImGuiTreeNodeFlags flags)
	{
		flags |= open ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None;
		return CollapsingHeader(label.c_str(), flags);
	}

	// EndSection is called only when this returns true. The open state is kept in the window's storage.
	bool BeginSection(const std::string& title, bool open)
	{
		const ImGuiStyle& style = GetStyle();
		ImDrawList* draw = GetWindowDrawList();
		ImGuiStorage* storage = GetStateStorage();

		PushID(title.c_str());
		const ImGuiID id = GetID("##open");
		bool expanded = storage->GetBool(id, open);

		const vec2 min = GetCursorScreenPos();
		const float width = GetContentRegionAvail().x;
		const float height = GetFrameHeight() + style.FramePadding.y;

		if (InvisibleButton("##header", { width, height }))
		{
			expanded = !expanded;
			storage->SetBool(id, expanded);
		}
		const ImVec4 color = IsItemHovered() ? SectionHeaderHoveredColor : SectionHeaderColor;
		draw->AddRectFilled(min, { min.x + width, min.y + height }, GetColorU32(color), SectionRounding(),
			expanded ? ImDrawFlags_RoundCornersTop : ImDrawFlags_RoundCornersAll);

		const float iconSize = GetFontSize() * 0.7f;
		const float iconX = min.x + SectionPadding().x;

		draw->AddText(GetFont(), iconSize, { iconX, min.y + (height - iconSize) * 0.5f },
			GetColorU32(ImGuiCol_TextDisabled), expanded ? ICON_FA_CHEVRON_DOWN : ICON_FA_CHEVRON_RIGHT);

		// "Title###id" keeps the open state on the id while the title is translated
		draw->AddText({ iconX + iconSize + style.ItemInnerSpacing.x * 2.0f, min.y + (height - GetFontSize()) * 0.5f },
			GetColorU32(ImGuiCol_Text), title.c_str(), FindRenderedTextEnd(title.c_str()));

		if (!expanded)
		{
			PopID();
			Dummy({ 0, style.ItemSpacing.y * 0.25f });
			return false;
		}
		SetCursorScreenPos({ min.x, min.y + height });
		PushStyleVar(ImGuiStyleVar_WindowPadding, SectionPadding());
		BeginChild("##body", { width, 0 }, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding,
			ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		PopStyleVar();
		return true;
	}

	// A child window renders after its parent, so drawn into the parent's list it lands underneath the rows.
	void EndSection()
	{
		EndChild();

		const vec2 min = GetItemRectMin();
		const vec2 max = GetItemRectMax();

		GetWindowDrawList()->AddRectFilled(min, max, GetColorU32(SectionBodyColor), SectionRounding(),
			ImDrawFlags_RoundCornersBottom);

		PopID();
		Dummy({ 0, GetStyle().ItemSpacing.y * 0.25f });
	}

	void Property(const std::string& label, float trailing)
	{
		const ImGuiStyle& style = GetStyle();
		const float start = GetCursorPosX();
		const float column = std::floor(GetContentRegionAvail().x * PropertyLabelRatio);
		const float room = std::max(0.0f, column - style.ItemInnerSpacing.x * 2.0f);
		const char* end = FindRenderedTextEnd(label.c_str());
		const float text = CalcTextSize(label.c_str(), end).x;

		AlignTextToFramePadding();
		if (text <= room)
		{
			SetCursorPosX(start + room - text);
			TextUnformatted(label.c_str(), end);
		}
		else
		{
			ImGuiWindow* window = GetCurrentWindow();
			const float top = window->DC.CursorPos.y + window->DC.CurrLineTextBaseOffset;
			const ImRect rect({ window->DC.CursorPos.x, top }, { window->DC.CursorPos.x + room, top + GetTextLineHeight() });

			ItemSize(rect.GetSize(), 0.0f);
			if (ItemAdd(rect, 0))
				RenderTextEllipsis(window->DrawList, rect.Min, rect.Max, rect.Max.x, label.c_str(), end, nullptr);
			if (IsItemHovered())
				SetTooltip("%.*s", static_cast<int>(end - label.c_str()), label.c_str());
		}
		SameLine(start + column);
		SetNextItemWidth(trailing > 0 ? -(trailing + style.ItemSpacing.x) : -FLT_MIN);
	}

	bool Switch(const std::string& id, bool* v)
	{
		const float height = GetFontSize() + GetStyle().FramePadding.y * 0.5f;
		SetCursorPosY(GetCursorPosY() + (GetFrameHeight() - height) * 0.5f);

		const bool before = *v;
		Toggle(id, v, { height * 1.9f, height });
		return *v != before;
	}

	void Tooltip(const std::string& text)
	{
		if (!IsItemHovered())
			return;

		constexpr float padding = 6, margin = 8;
		const ImGuiViewport* viewport = GetMainViewport();
		const ImVec2 itemMin = GetItemRectMin(), itemMax = GetItemRectMax();
		const ImVec2 areaMin = { viewport->WorkPos.x + margin, viewport->WorkPos.y + margin };
		const ImVec2 areaMax = { viewport->WorkPos.x + viewport->WorkSize.x - margin,
			viewport->WorkPos.y + viewport->WorkSize.y - margin };

		// A position given to the tooltip turns off ImGui's own fitting.
		const float wrap = std::max(1.0f, std::min(GetFontSize() * 34, areaMax.x - areaMin.x - padding * 2));
		const ImVec2 text_size = CalcTextSize(text.c_str(), nullptr, false, wrap);
		const ImVec2 box = { text_size.x + padding * 2, text_size.y + padding * 2 };

		ImVec2 position = { itemMin.x, itemMax.y + 2 };
		if (position.y + box.y > areaMax.y)
			position.y = itemMin.y - box.y - 2;

		position.x = std::max(areaMin.x, std::min(position.x, areaMax.x - box.x));
		position.y = std::max(areaMin.y, position.y);

		SetNextWindowPos(position);
		PushStyleVar(ImGuiStyleVar_WindowPadding, { padding, padding });

		BeginTooltip();
		PushTextWrapPos(GetCursorPosX() + wrap);
		TextUnformatted(text.c_str());
		PopTextWrapPos();
		EndTooltip();

		PopStyleVar();
	}

	void Keybind(const std::string& label, InputEnum* key, bool unbind, const vec2& defaultSize)
	{
		const auto keyName = Input::GetName(*key);
		const auto id = GetID(label.c_str());

		float width = 50 * UI::Size;
		vec2 size = CalcItemSize(defaultSize, width, 0);

		KeepAliveID(id);
		PushID(id);

		if (GetActiveID() == id)
		{
			PushStyleColor(ImGuiCol_Button, GetColorU32(ImGuiCol_ButtonActive));
			Button("...", size);
			PopStyleColor();

			// Cancelling comes first: its click is itself a press of Left Click, and would otherwise be bound.
			const bool hovered = IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
			if (Input::IsPressed(Key_Escape) || (!hovered && IsMouseClicked(ImGuiMouseButton_Left)))
				ClearActiveID();
			else
			{
				for (int k = Input_None + 1; k < Input_Count; k++)
				{
					// Left Click is the UI's own click: bound to a key, every click would fire it
					if (k == Button_Left || (!hovered && k >= Button_Left))
						continue;
					if (Input::IsPressed(static_cast<InputEnum>(k)))
					{
						*key = static_cast<InputEnum>(k);
						ClearActiveID();
						break;
					}
				}
			}
		}
		else
		{
			Button(keyName, size);
			if (IsItemClicked(ImGuiMouseButton_Left))
				SetActiveID(id, GetCurrentWindow());
			else if (IsItemClicked(ImGuiMouseButton_Right) && unbind)
				*key = Input_None;
		}
		if (!label.starts_with("##"))
		{
			SameLine();
			TextUnformatted(label.c_str());
		}
		PopID();
	}

	bool Movable(const UUID& id, vec2& position, vec2& size)
	{
		if (!UI::Open || !UI::DesignMode)
			return false;

		PushStyleColor(ImGuiCol_Border, { 0.2, 0.2, 0.2, 0.2 });
		SetNextWindowBgAlpha(0.2f);
		SetNextWindowPos(position, ImGuiCond_FirstUseEver);
		SetNextWindowSize(size, ImGuiCond_FirstUseEver);
		Begin(id.String.c_str(), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse);

		const bool moved = IsMoving();
		if (moved)
		{
			position = GetWindowPos();

			// A window cannot be as small as some of what it stands for.
			if (IsResizing())
				size = GetWindowSize();
		}
		else
		{
			SetWindowPos(position);
			SetWindowSize(size);
		}
		End();
		PopStyleColor();
		return moved;
	}

	void ComputeRainbow()
	{
		const float speed = 0.15f;
		static float offset = 0;

		RainbowTuple = std::make_tuple(ImColor::HSV(fmod(offset, 1.0f), 1.0f, 1.0f),
			ImColor::HSV(fmod(offset + 0.33f, 1.0f), 1.0f, 1.0f));
		offset += speed * UI::DeltaTime();
	}

	void Rainbow(const vec2& position, const vec2& size)
	{
		ImDrawList* draw = GetForegroundDrawList();

		const auto& [rainbow1, rainbow2] = RainbowTuple;
		draw->AddRectFilledMultiColor(position, position + size, rainbow1, rainbow2, rainbow2, rainbow1);
	}

	void Markdown(const std::string& markdown)
	{
		Markdown(markdown.c_str(), markdown.size(), MarkConfig);
	}

	void LoadingIndicator(const std::string& label, const vec2& pos, const ImU32& color, bool state)
	{
		if (!state)
			return;

		ImDrawList* draw = GetBackgroundDrawList();
		const ImGuiContext& g = *GImGui;
		const ImGuiStyle& style = g.Style;

		float fontSize = g.FontSize;
		float height = fontSize + style.FramePadding.y;
		float width = height + style.FramePadding.x * 3.f;
		float radius = height / 2.f;
		float thickness = 5;

		const auto size = CalcItemSize({ 0, 0 }, width, height);
		const auto position = UI::Screen.Stretch() * pos;

		const float segments = 15;
		const float start = abs(sinf(g.Time * 1.8f) * (segments - 5));
		const float aMin = IM_PI * 2.0f * start / segments;
		const float aMax = IM_PI * 2.0f * (segments - 3) / segments;

		for (int i = 0; i < segments; i++)
		{
			const float a = aMin + (i / segments) * (aMax - aMin);
			draw->PathLineTo(
				{ position.x + cosf(a + g.Time * 8) * radius, position.y + sinf(a + g.Time * 8) * radius });
		}
		draw->PathStroke(color, 0, thickness);
		draw->AddText(position + vec2{ size.x, -radius }, color, label.c_str());
	}

	bool IsResizing(ImGuiWindow* window)
	{
		ImGuiID active = GetActiveID();

		if (!window || !active)
			return false;

		for (int i = 0; i < 4; i++)
		{
			if (GetWindowResizeCornerID(window, static_cast<ImGuiDir>(i)) == active)
				return true;
			if (GetWindowResizeBorderID(window, static_cast<ImGuiDir>(i)) == active)
				return true;
		}
		return false;
	}

	bool IsResizing()
	{
		return IsResizing(GetCurrentWindow());
	}

	bool IsMoving()
	{
		if (glm::length2(vec2(GetMouseDragDelta())) && (IsWindowHovered() || IsResizing()))
		{
			ResetMouseDragDelta();
			return true;
		}
		return false;
	}

	// Unlike IsMoving this holds for the whole interaction, including frames where the mouse is still.
	bool IsInteracting(ImGuiWindow* window)
	{
		if (!window)
			return false;

		const ImGuiContext& g = *GImGui;
		if (g.MovingWindow && g.MovingWindow->RootWindow == window->RootWindow)
			return true;

		return IsResizing(window);
	}
}
