#include "Themes.hpp"

namespace IzEngine::UC
{
	Themes::Themes() : Frame("Themes")
	{
		const ThemeStyle theme = Theme::Style(ThemePreset::Overlay);
		Style = theme.Style;
		PlotStyle = theme.Plot;
	}

	void Themes::Initialize()
	{
		Theme::Apply({ Style, PlotStyle });
	}

	void Themes::Reset()
	{
		ThemeStyle theme = Theme::Style(ThemePreset::Overlay);

		// The font follows the size of the screen, not the theme.
		theme.Style.FontSizeBase = Style.FontSizeBase;
		theme.Style.FontScaleMain = Style.FontScaleMain;
		theme.Style.FontScaleDpi = Style.FontScaleDpi;
		Theme::Apply(theme);
	}

	void Themes::Content()
	{
		Style = ImGui::GetStyle();
		PlotStyle = ImPlot::GetStyle();

		UI::HUDMenu();
		if (ImGui::Button(UI::Text("engine.theme.default", "Default Theme").c_str()))
			Reset();

		ImGui::Separator();

		// Both editors name their tabs and fields alike: without a scope each, ImGui reports conflicting ids
		ImGui::PushID("ImGui");
		ImGui::ShowStyleEditor();
		ImGui::PopID();

		ImGui::Separator();
		ImGui::PushID("ImPlot");
		ImPlot::ShowStyleEditor();
		ImGui::PopID();
	}

	void Themes::OnRender()
	{
		Begin();
		Content();
		End();
	}
}
