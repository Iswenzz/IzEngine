#pragma once
#include "Engine/Backend/ImGUI/Base.hpp"
#include "Engine/Backend/ImGUI/Fonts/IconsFontAwesome6.hpp"
#include "Engine/Backend/ImGUI/Fonts/IconsFontAwesome6Brands.hpp"

#include "Engine/Core/Containers/CircularBuffer.hpp"
#include "Engine/Core/Input/Input.hpp"

constexpr ImGuiWindowFlags ImGuiWindowFlags_Widget = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
	| ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBackground;

constexpr ImGuiWindowFlags ImGuiWindowFlags_Notification = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground
	| ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
	| ImGuiWindowFlags_NoFocusOnAppearing
#ifdef IMGUI_HAS_DOCK
	| ImGuiWindowFlags_NoDocking
#endif
	;

constexpr ImPlotAxisFlags ImPlotAxisFlags_Canvas =
	ImPlotAxisFlags_NoTickLabels | ImPlotAxisFlags_NoTickMarks | ImPlotAxisFlags_NoGridLines;

namespace ImGui
{
	API extern MarkdownConfig MarkConfig;
	API extern std::tuple<ImColor, ImColor> RainbowTuple;

	API extern ImFont* H1;
	API extern ImFont* H2;
	API extern ImFont* H3;

	API void PushID(const UUID& uuid);
	API bool Button(const std::string& label, bool* v, const vec2& size = vec2(0, 0));
	API bool Button(const std::string& label, const std::string& id, bool* v, const vec2& size = vec2(0, 0));
	API bool ButtonToggle(const std::string& label, const std::string& id, bool* v, const vec2& size = vec2(0, 0));
	API bool Toggle(const std::string& id, bool* v, const vec2& size = vec2(0, 0));
	API bool Combo(const std::string& label, int* item, const std::vector<std::string>& items, int maxHeight = -1);
	API bool ComboAnchor(const std::string& label, vec2* anchor);
	API bool ComboSizing(const std::string& label, Sizing* sizing);
	API void PlacementEditor(Placement& placement);
	API bool CollapsingHeader(const std::string& label, bool open = false, ImGuiTreeNodeFlags flags = 0);
	API bool BeginSection(const std::string& title, bool open = true);
	API void EndSection();
	API void Property(const std::string& label, float trailing = 0);
	API bool Switch(const std::string& id, bool* v);
	API void Tooltip(const std::string& text);
	API void Keybind(const std::string& label, InputEnum* key, bool unbind = true, const vec2& size = vec2(0, 0));
	API bool Movable(const UUID& id, vec2& position, vec2& size);
	API void ComputeRainbow();
	API void Rainbow(const vec2& position, const vec2& size);
	API void InitializeMarkdown();
	API void Markdown(const std::string& markdown);
	API void LoadingIndicator(const std::string& label, const vec2& pos, const ImU32& color, bool state);
	API bool IsResizing(ImGuiWindow* window);
	API bool IsResizing();
	API bool IsMoving();
	API bool IsInteracting(ImGuiWindow* window);
}
