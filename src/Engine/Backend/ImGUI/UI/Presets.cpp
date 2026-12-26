#include "Theme.hpp"

namespace IzEngine
{
	static ThemeStyle Overlay()
	{
		ThemeStyle theme;
		ImGuiStyle& style = theme.Style;
		ImPlotStyle& plot = theme.Plot;
		ImVec4* colors = style.Colors;
		ImVec4* plotColors = plot.Colors;

		colors[ImGuiCol_Text] = vec4(1.00f, 1.00f, 1.00f, 1.00f);
		colors[ImGuiCol_TextDisabled] = vec4(0.62f, 0.64f, 0.69f, 0.90f);
		colors[ImGuiCol_WindowBg] = vec4(0.09f, 0.09f, 0.11f, 0.71f);
		colors[ImGuiCol_ChildBg] = vec4(0.00f, 0.00f, 0.00f, 0.12f);
		colors[ImGuiCol_PopupBg] = vec4(0.07f, 0.07f, 0.09f, 0.98f);
		colors[ImGuiCol_Border] = vec4(0.35f, 0.37f, 0.42f, 0.60f);
		colors[ImGuiCol_BorderShadow] = vec4(0.00f, 0.00f, 0.00f, 0.24f);
		colors[ImGuiCol_FrameBg] = vec4(0.05f, 0.05f, 0.05f, 0.78f);
		colors[ImGuiCol_FrameBgHovered] = vec4(0.15f, 0.16f, 0.20f, 0.54f);
		colors[ImGuiCol_FrameBgActive] = vec4(0.22f, 0.24f, 0.27f, 0.70f);
		colors[ImGuiCol_TitleBg] = vec4(0.00f, 0.00f, 0.00f, 1.00f);
		colors[ImGuiCol_TitleBgActive] = vec4(0.00f, 0.00f, 0.00f, 1.00f);
		colors[ImGuiCol_TitleBgCollapsed] = vec4(0.00f, 0.00f, 0.00f, 0.49f);
		colors[ImGuiCol_MenuBarBg] = vec4(0.12f, 0.12f, 0.15f, 1.00f);
		colors[ImGuiCol_ScrollbarBg] = vec4(0.05f, 0.05f, 0.05f, 0.40f);
		colors[ImGuiCol_ScrollbarGrab] = vec4(0.18f, 0.20f, 0.23f, 0.79f);
		colors[ImGuiCol_ScrollbarGrabHovered] = vec4(0.22f, 0.24f, 0.29f, 0.84f);
		colors[ImGuiCol_ScrollbarGrabActive] = vec4(0.38f, 0.42f, 0.51f, 0.54f);
		colors[ImGuiCol_CheckMark] = vec4(0.34f, 0.16f, 0.90f, 1.00f);
		colors[ImGuiCol_SliderGrab] = vec4(0.30f, 0.34f, 0.43f, 0.45f);
		colors[ImGuiCol_SliderGrabActive] = vec4(0.32f, 0.38f, 0.45f, 0.54f);
		colors[ImGuiCol_Button] = vec4(0.05f, 0.05f, 0.05f, 0.54f);
		colors[ImGuiCol_ButtonHovered] = vec4(0.15f, 0.16f, 0.19f, 0.70f);
		colors[ImGuiCol_ButtonActive] = vec4(0.34f, 0.16f, 0.90f, 1.00f);
		colors[ImGuiCol_Header] = vec4(0.00f, 0.00f, 0.00f, 0.52f);
		colors[ImGuiCol_HeaderHovered] = vec4(0.00f, 0.00f, 0.00f, 0.36f);
		colors[ImGuiCol_HeaderActive] = vec4(0.19f, 0.21f, 0.24f, 0.33f);
		colors[ImGuiCol_Separator] = vec4(0.23f, 0.25f, 0.30f, 0.29f);
		colors[ImGuiCol_SeparatorHovered] = vec4(0.35f, 0.38f, 0.43f, 0.29f);
		colors[ImGuiCol_SeparatorActive] = vec4(0.40f, 0.42f, 0.47f, 0.55f);
		colors[ImGuiCol_ResizeGrip] = vec4(0.32f, 0.33f, 0.36f, 0.29f);
		colors[ImGuiCol_ResizeGripHovered] = vec4(0.41f, 0.45f, 0.51f, 0.29f);
		colors[ImGuiCol_ResizeGripActive] = vec4(0.36f, 0.40f, 0.46f, 1.00f);
		colors[ImGuiCol_Tab] = vec4(0.00f, 0.00f, 0.00f, 0.52f);
		colors[ImGuiCol_TabHovered] = vec4(0.13f, 0.14f, 0.17f, 1.00f);
		colors[ImGuiCol_TabSelected] = vec4(0.25f, 0.27f, 0.33f, 0.36f);
		colors[ImGuiCol_TabDimmed] = vec4(0.00f, 0.00f, 0.00f, 0.52f);
		colors[ImGuiCol_TabDimmedSelected] = vec4(0.14f, 0.14f, 0.14f, 1.00f);
		colors[ImGuiCol_PlotLines] = vec4(0.28f, 0.00f, 1.00f, 1.00f);
		colors[ImGuiCol_PlotLinesHovered] = vec4(0.35f, 0.00f, 1.00f, 1.00f);
		colors[ImGuiCol_PlotHistogram] = vec4(0.23f, 0.00f, 1.00f, 1.00f);
		colors[ImGuiCol_PlotHistogramHovered] = vec4(0.32f, 0.00f, 1.00f, 1.00f);
		colors[ImGuiCol_TableHeaderBg] = vec4(0.00f, 0.00f, 0.00f, 0.52f);
		colors[ImGuiCol_TableBorderStrong] = vec4(0.00f, 0.00f, 0.00f, 0.52f);
		colors[ImGuiCol_TableBorderLight] = vec4(0.23f, 0.25f, 0.30f, 0.29f);
		colors[ImGuiCol_TableRowBg] = vec4(0.00f, 0.00f, 0.00f, 0.00f);
		colors[ImGuiCol_TableRowBgAlt] = vec4(1.00f, 1.00f, 1.00f, 0.06f);
		colors[ImGuiCol_TextSelectedBg] = vec4(0.20f, 0.22f, 0.23f, 1.00f);
		colors[ImGuiCol_DragDropTarget] = vec4(0.08f, 0.41f, 0.97f, 0.59f);
		colors[ImGuiCol_NavCursor] = vec4(0.30f, 0.00f, 1.00f, 1.00f);
		colors[ImGuiCol_NavWindowingHighlight] = vec4(0.37f, 0.00f, 1.00f, 0.70f);
		colors[ImGuiCol_NavWindowingDimBg] = vec4(0.28f, 0.00f, 1.00f, 0.20f);
		colors[ImGuiCol_ModalWindowDimBg] = vec4(0.35f, 0.00f, 1.00f, 0.35f);

		plotColors[ImPlotCol_Line] = vec4(0.34f, 0.16f, 0.90f, 1.00f);
		plotColors[ImPlotCol_Fill] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_MarkerOutline] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_MarkerFill] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_ErrorBar] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_FrameBg] = vec4(0.05f, 0.05f, 0.05f, 0.00f);
		plotColors[ImPlotCol_PlotBg] = vec4(0.09f, 0.09f, 0.11f, 0.71f);
		plotColors[ImPlotCol_PlotBorder] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_LegendBg] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_LegendBorder] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_LegendText] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_TitleText] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_InlayText] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_AxisText] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_AxisGrid] = vec4(0.25, 0.58f, 0.58f, 0.58f);
		plotColors[ImPlotCol_AxisTick] = vec4(0.25, 0.54f, 0.54f, 0.54f);
		plotColors[ImPlotCol_AxisBg] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_AxisBgHovered] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_AxisBgActive] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_Selection] = IMPLOT_AUTO_COL;
		plotColors[ImPlotCol_Crosshairs] = IMPLOT_AUTO_COL;

		style.WindowMenuButtonPosition = ImGuiDir_None;
		style.WindowPadding = vec2(10, 10);
		style.FramePadding = vec2(8, 8);
		style.CellPadding = vec2(6, 6);
		style.ItemSpacing = vec2(8, 8);
		style.ItemInnerSpacing = vec2(10, 10);
		style.TouchExtraPadding = vec2(0, 0);
		style.IndentSpacing = 25;
		style.ScrollbarSize = 16;
		style.GrabMinSize = 12;
		style.WindowBorderSize = 0;
		style.ChildBorderSize = 0;
		style.PopupBorderSize = 1;
		style.FrameBorderSize = 0;
		style.TabBorderSize = 0;
		style.SeparatorTextBorderSize = 1;
		style.WindowRounding = 0;
		style.ChildRounding = 0;
		style.FrameRounding = 0;
		style.PopupRounding = 0;
		style.ScrollbarRounding = 12;
		style.GrabRounding = 0;
		style.LogSliderDeadzone = 4;
		style.TabRounding = 0;

		plot.AnnotationPadding = vec2(2, 2);
		plot.Colormap = 0;
		plot.DigitalBitGap = 4;
		plot.DigitalBitHeight = 8;
		plot.ErrorBarSize = 5;
		plot.ErrorBarWeight = 1.5;
		plot.FillAlpha = 1;
		plot.FitPadding = vec2(0, 0);
		plot.LabelPadding = vec2(5, 5);
		plot.LegendInnerPadding = vec2(5, 5);
		plot.LegendPadding = vec2(10, 10);
		plot.LegendSpacing = vec2(5, 0);
		plot.LineWeight = 2;
		plot.MajorGridSize = vec2(1, 1);
		plot.MajorTickLen = vec2(10, 10);
		plot.MajorTickSize = vec2(1, 1);
		plot.Marker = -1;
		plot.MarkerSize = 4;
		plot.MarkerWeight = 1;
		plot.MinorAlpha = 0;
		plot.MinorGridSize = vec2(1, 1);
		plot.MinorTickLen = vec2(18, 10);
		plot.MinorTickSize = vec2(1, 1);
		plot.MousePosPadding = vec2(18, 10);
		plot.PlotBorderSize = 0;
		plot.PlotDefaultSize = vec2(400, 250);
		plot.PlotMinSize = vec2(200, 150);
		plot.PlotPadding = vec2(0, 0);
		plot.Use24HourClock = false;
		plot.UseISO8601 = false;
		plot.UseLocalTime = false;

		return theme;
	}

	// Dark greys and one blue, as Unreal has them.
	static ThemeStyle Program()
	{
		ThemeStyle theme;
		ImGuiStyle& style = theme.Style;

		style.WindowPadding = { 6, 6 };
		style.FramePadding = { 6, 4 };
		style.ItemSpacing = { 6, 4 };
		style.ItemInnerSpacing = { 5, 4 };
		style.CellPadding = { 6, 3 };
		style.IndentSpacing = 14;
		style.ScrollbarSize = 11;
		style.GrabMinSize = 9;
		style.WindowBorderSize = 1;
		style.ChildBorderSize = 1;
		style.PopupBorderSize = 1;
		style.FrameBorderSize = 1;
		style.TabBorderSize = 0;
		style.TabBarBorderSize = 1;
		style.TabBarOverlineSize = 2;
		style.WindowRounding = 4;
		style.ChildRounding = 3;
		style.FrameRounding = 4;
		style.PopupRounding = 4;
		style.ScrollbarRounding = 6;
		style.GrabRounding = 3;
		style.TabRounding = 4;
		style.WindowMenuButtonPosition = ImGuiDir_None;
		style.WindowTitleAlign = { 0.0f, 0.5f };
		style.SeparatorTextBorderSize = 1;
		style.DisabledAlpha = 0.45f;
		style.HoverDelayNormal = 0.5f;

		const auto grey = [](int value, float alpha = 1.0f)
		{
			return ImVec4(static_cast<float>(value) / 255.0f, static_cast<float>(value) / 255.0f,
				static_cast<float>(value) / 255.0f, alpha);
		};
		const ImVec4 accent = ImGui::ColorConvertU32ToFloat4(IM_COL32(0, 112, 224, 255));
		const ImVec4 bright(0.10f, 0.55f, 1.0f, 1.0f);
		ImVec4* c = style.Colors;

		c[ImGuiCol_Text] = grey(202);
		c[ImGuiCol_TextDisabled] = grey(118);
		c[ImGuiCol_WindowBg] = grey(36);
		c[ImGuiCol_ChildBg] = grey(26);
		c[ImGuiCol_PopupBg] = grey(32, 0.98f);
		c[ImGuiCol_Border] = grey(14);
		c[ImGuiCol_BorderShadow] = grey(0, 0.0f);
		c[ImGuiCol_FrameBg] = grey(15);
		c[ImGuiCol_FrameBgHovered] = grey(22);
		c[ImGuiCol_FrameBgActive] = grey(12);
		c[ImGuiCol_TitleBg] = grey(21);
		c[ImGuiCol_TitleBgActive] = grey(21);
		c[ImGuiCol_TitleBgCollapsed] = grey(21);
		c[ImGuiCol_MenuBarBg] = grey(21);
		c[ImGuiCol_ScrollbarBg] = grey(26, 0.0f);
		c[ImGuiCol_ScrollbarGrab] = grey(87);
		c[ImGuiCol_ScrollbarGrabHovered] = grey(128);
		c[ImGuiCol_ScrollbarGrabActive] = grey(150);
		c[ImGuiCol_CheckMark] = bright;
		c[ImGuiCol_SliderGrab] = grey(110);
		c[ImGuiCol_SliderGrabActive] = bright;
		c[ImGuiCol_Button] = grey(56);
		c[ImGuiCol_ButtonHovered] = grey(76);
		c[ImGuiCol_ButtonActive] = accent;
		c[ImGuiCol_Header] = grey(47);
		c[ImGuiCol_HeaderHovered] = grey(56);
		c[ImGuiCol_HeaderActive] = accent;
		c[ImGuiCol_Separator] = grey(20);
		c[ImGuiCol_SeparatorHovered] = accent;
		c[ImGuiCol_SeparatorActive] = bright;
		c[ImGuiCol_ResizeGrip] = grey(56, 0.4f);
		c[ImGuiCol_ResizeGripHovered] = accent;
		c[ImGuiCol_ResizeGripActive] = bright;
		c[ImGuiCol_Tab] = grey(21);
		c[ImGuiCol_TabHovered] = grey(47);
		c[ImGuiCol_TabSelected] = grey(36);
		c[ImGuiCol_TabSelectedOverline] = accent;
		c[ImGuiCol_TabDimmed] = grey(21);
		c[ImGuiCol_TabDimmedSelected] = grey(36);
		c[ImGuiCol_TabDimmedSelectedOverline] = grey(60);
		c[ImGuiCol_PlotHistogram] = accent;
		c[ImGuiCol_PlotLines] = bright;
		c[ImGuiCol_TableHeaderBg] = grey(47);
		c[ImGuiCol_TableBorderStrong] = grey(20);
		c[ImGuiCol_TableBorderLight] = grey(26);
		c[ImGuiCol_TableRowBg] = grey(0, 0.0f);
		c[ImGuiCol_TableRowBgAlt] = grey(255, 0.018f);
		c[ImGuiCol_TextSelectedBg] = ImVec4(accent.x, accent.y, accent.z, 0.55f);
		c[ImGuiCol_DragDropTarget] = bright;
		c[ImGuiCol_NavCursor] = bright;
		c[ImGuiCol_ModalWindowDimBg] = grey(0, 0.55f);
#ifdef IMGUI_HAS_DOCK
		style.DockingSeparatorSize = 3;
		c[ImGuiCol_DockingPreview] = ImVec4(accent.x, accent.y, accent.z, 0.6f);
		c[ImGuiCol_DockingEmptyBg] = grey(15);
#endif
		return theme;
	}

	ThemeStyle Theme::Style(ThemePreset preset)
	{
		return preset == ThemePreset::Program ? Program() : Overlay();
	}
}
