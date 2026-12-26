#include "Theme.hpp"

#include "Engine/Backend/ImGUI/Components/Components.hpp"
#include "Engine/Core/IO/VFS.hpp"
#include "Engine/Core/System/Environment.hpp"

namespace IzEngine
{
	constexpr float OverlayFontSize = 16.0f;
	// Small light text on a dark ground is as strong as the system draws it.
	constexpr float ProgramFontContrast = 1.3f;

	// From the program's resources. The atlas goes on reading the file, so each is kept.
	static ImFont* AddFont(const std::string& name, float size, ImFontConfig config = {})
	{
		static std::map<std::string, File> files;
		File& file = files[name];

		if (file.Data.empty())
			file = VFS::GetFile("Fonts/" + name);
		if (file.Data.empty())
		{
			Log::WriteLine(Channel::Error, "Missing font resource: {}", name);
			return nullptr;
		}
		config.FontDataOwnedByAtlas = false;
		return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(file.Data.data(), static_cast<int>(file.Data.size()), size,
			&config);
	}

	static void LoadOverlayFonts()
	{
		ImFontAtlas& fonts = *ImGui::GetIO().Fonts;
		const float iconSize = OverlayFontSize * 0.8f;

		ImFontConfig icons;
		icons.MergeMode = true;
		icons.GlyphMinAdvanceX = iconSize;

		fonts.Clear();
		Theme::Regular = AddFont("OpenSans-Regular.ttf", 0.0f);

		if (!Theme::Regular)
			Theme::Regular = fonts.AddFontDefault();

		for (const char* name : { "fa-regular-400.ttf", "fa-solid-900.ttf", "fa-brands-400.ttf" })
			AddFont(name, iconSize, icons);

		Theme::Bold = Theme::Mono = Theme::Regular;
		ImGui::H1 = AddFont("OpenSans-Regular.ttf", OverlayFontSize * 4.0f);
		ImGui::H2 = AddFont("OpenSans-Regular.ttf", OverlayFontSize * 3.0f);
		ImGui::H3 = AddFont("OpenSans-Regular.ttf", OverlayFontSize * 2.0f);
	}

	// The system's own, in the look of its programs, where it has them.
	static void LoadProgramFonts()
	{
		ImFontAtlas& fonts = *ImGui::GetIO().Fonts;
		const auto load = [&](const char* name, float size)
		{
			std::error_code code;
			const std::filesystem::path path = Environment::Fonts() / name;
			ImFontConfig letters;
			letters.RasterizerMultiply = ProgramFontContrast;

			ImFont* font = std::filesystem::exists(path, code)
				? fonts.AddFontFromFileTTF(path.string().c_str(), size, &letters)
				: AddFont("OpenSans-Regular.ttf", size, letters);

			if (!font)
				font = fonts.AddFontDefault();

			ImFontConfig icons;
			icons.MergeMode = true;
			icons.GlyphMinAdvanceX = size * 1.1f;
			icons.GlyphOffset.y = 1.0f;
			AddFont("fa-solid-900.ttf", size * 0.88f, icons);
			return font;
		};
		Theme::Regular = load("segoeui.ttf", 15.0f);
		Theme::Bold = load("seguisb.ttf", 15.0f);
		Theme::Mono = load("consola.ttf", 14.0f);
		ImGui::H1 = ImGui::H2 = ImGui::H3 = Theme::Bold;
	}

	void Theme::LoadFonts(ThemePreset preset)
	{
		preset == ThemePreset::Program ? LoadProgramFonts() : LoadOverlayFonts();
	}

	void Theme::Apply(ThemePreset preset, float scale)
	{
		ThemeStyle theme = Style(preset);
		theme.Style.ScaleAllSizes(scale);
		theme.Style.FontScaleMain = scale;

		Scale = scale;
		Apply(theme);
	}

	void Theme::Apply(const ThemeStyle& theme)
	{
		if (!ImGui::GetCurrentContext())
			return;

		ImGui::GetStyle() = theme.Style;
		ImPlot::GetStyle() = theme.Plot;
	}

	// The colour of what is pressed or chosen.
	ImU32 Theme::Accent()
	{
		return ImGui::ColorConvertFloat4ToU32(ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
	}

	// Whole pixels: otherwise rows differ in height and a long list scrolls to the wrong one.
	float Theme::Px(float size)
	{
		return std::round(size * Scale);
	}
}
