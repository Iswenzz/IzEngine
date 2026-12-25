#include "Theme.hpp"

#include "Engine/Backend/ImGUI/Fonts/IconsFontAwesome6.hpp"
#include "Engine/Core/IO/VFS.hpp"
#include "Engine/Core/System/Environment.hpp"

namespace IzEngine
{
	void Theme::LoadFonts()
	{
		static File openSans = VFS::GetFile("Fonts/OpenSans-Regular.ttf");
		static File icons = VFS::GetFile("Fonts/fa-solid-900.ttf");

		ImGuiIO& io = ImGui::GetIO();
		const auto add = [&io](File& file, float size, ImFontConfig config = {}) -> ImFont*
		{
			config.FontDataOwnedByAtlas = false;
			return file.Data.empty() ? nullptr
									 : io.Fonts->AddFontFromMemoryTTF(file.Data.data(),
										   static_cast<int>(file.Data.size()), size, &config);
		};
		const auto load = [&](const char* name, float size) -> ImFont*
		{
			std::error_code code;
			const std::filesystem::path path = Environment::Fonts() / name;
			ImFont* font = std::filesystem::exists(path, code)
				? io.Fonts->AddFontFromFileTTF(path.string().c_str(), size)
				: add(openSans, size);

			if (!font)
				font = io.Fonts->AddFontDefault();

			ImFontConfig config;
			config.MergeMode = true;
			config.GlyphMinAdvanceX = size * 1.1f;
			config.GlyphOffset.y = 1.0f;
			add(icons, size * 0.88f, config);
			return font;
		};
		Regular = load("segoeui.ttf", 15.0f);
		Bold = load("seguisb.ttf", 15.0f);
		Mono = load("consola.ttf", 14.0f);
	}

	void Theme::Apply(float scale)
	{
		Scale = scale;
		ImGuiStyle& style = ImGui::GetStyle();
		style = ImGuiStyle();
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
		style.ScaleAllSizes(scale);
		style.FontScaleMain = scale;

		const auto grey = [](int value, float alpha = 1.0f)
		{
			return ImVec4(static_cast<float>(value) / 255.0f, static_cast<float>(value) / 255.0f,
				static_cast<float>(value) / 255.0f, alpha);
		};
		const ImVec4 accent = ImGui::ColorConvertU32ToFloat4(Accent);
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
		style.DockingSeparatorSize = 3 * scale;
		c[ImGuiCol_DockingPreview] = ImVec4(accent.x, accent.y, accent.z, 0.6f);
		c[ImGuiCol_DockingEmptyBg] = grey(15);
#endif
	}

	// Whole pixels: otherwise rows differ in height and a long list scrolls to the wrong one.
	float Theme::Px(float size)
	{
		return std::round(size * Scale);
	}

	const char* Theme::Icon(const std::string& name)
	{
		static const std::unordered_map<std::string_view, const char*> icons = {
			{ "arrow-left", ICON_FA_ARROW_LEFT },
			{ "arrows-to-dot", ICON_FA_ARROWS_TO_DOT },
			{ "bolt", ICON_FA_BOLT },
			{ "border-all", ICON_FA_BORDER_ALL },
			{ "box", ICON_FA_BOX },
			{ "box-open", ICON_FA_BOX_OPEN },
			{ "bug", ICON_FA_BUG },
			{ "camera", ICON_FA_CAMERA },
			{ "chart-line", ICON_FA_CHART_LINE },
			{ "check", ICON_FA_CHECK },
			{ "children", ICON_FA_CHILDREN },
			{ "circle", ICON_FA_CIRCLE },
			{ "circle-check", ICON_FA_CIRCLE_CHECK },
			{ "circle-info", ICON_FA_CIRCLE_INFO },
			{ "circle-play", ICON_FA_CIRCLE_PLAY },
			{ "circle-stop", ICON_FA_CIRCLE_STOP },
			{ "circle-xmark", ICON_FA_CIRCLE_XMARK },
			{ "clock-rotate-left", ICON_FA_CLOCK_ROTATE_LEFT },
			{ "cloud", ICON_FA_CLOUD },
			{ "code", ICON_FA_CODE },
			{ "copy", ICON_FA_COPY },
			{ "copyright", ICON_FA_COPYRIGHT },
			{ "crosshairs", ICON_FA_CROSSHAIRS },
			{ "cube", ICON_FA_CUBE },
			{ "cubes", ICON_FA_CUBES },
			{ "database", ICON_FA_DATABASE },
			{ "dice", ICON_FA_DICE },
			{ "download", ICON_FA_DOWNLOAD },
			{ "droplet", ICON_FA_DROPLET },
			{ "expand", ICON_FA_EXPAND },
			{ "eye", ICON_FA_EYE },
			{ "eye-slash", ICON_FA_EYE_SLASH },
			{ "file", ICON_FA_FILE },
			{ "file-export", ICON_FA_FILE_EXPORT },
			{ "file-import", ICON_FA_FILE_IMPORT },
			{ "film", ICON_FA_FILM },
			{ "filter", ICON_FA_FILTER },
			{ "fire", ICON_FA_FIRE },
			{ "flag", ICON_FA_FLAG },
			{ "floppy-disk", ICON_FA_FLOPPY_DISK },
			{ "folder", ICON_FA_FOLDER },
			{ "folder-open", ICON_FA_FOLDER_OPEN },
			{ "folder-tree", ICON_FA_FOLDER_TREE },
			{ "forward", ICON_FA_FORWARD },
			{ "gamepad", ICON_FA_GAMEPAD },
			{ "gear", ICON_FA_GEAR },
			{ "globe", ICON_FA_GLOBE },
			{ "hammer", ICON_FA_HAMMER },
			{ "image", ICON_FA_IMAGE },
			{ "images", ICON_FA_IMAGES },
			{ "key", ICON_FA_KEY },
			{ "keyboard", ICON_FA_KEYBOARD },
			{ "layer-group", ICON_FA_LAYER_GROUP },
			{ "lightbulb", ICON_FA_LIGHTBULB },
			{ "link", ICON_FA_LINK },
			{ "list", ICON_FA_LIST },
			{ "list-check", ICON_FA_LIST_CHECK },
			{ "location-dot", ICON_FA_LOCATION_DOT },
			{ "lock", ICON_FA_LOCK },
			{ "lock-open", ICON_FA_LOCK_OPEN },
			{ "magnet", ICON_FA_MAGNET },
			{ "magnifying-glass", ICON_FA_MAGNIFYING_GLASS },
			{ "map", ICON_FA_MAP },
			{ "maximize", ICON_FA_MAXIMIZE },
			{ "message", ICON_FA_MESSAGE },
			{ "mountain", ICON_FA_MOUNTAIN },
			{ "music", ICON_FA_MUSIC },
			{ "object-group", ICON_FA_OBJECT_GROUP },
			{ "palette", ICON_FA_PALETTE },
			{ "paperclip", ICON_FA_PAPERCLIP },
			{ "paste", ICON_FA_PASTE },
			{ "pause", ICON_FA_PAUSE },
			{ "pen", ICON_FA_PEN },
			{ "person", ICON_FA_PERSON },
			{ "play", ICON_FA_PLAY },
			{ "plug", ICON_FA_PLUG },
			{ "plus", ICON_FA_PLUS },
			{ "puzzle-piece", ICON_FA_PUZZLE_PIECE },
			{ "question", ICON_FA_QUESTION },
			{ "robot", ICON_FA_ROBOT },
			{ "rotate", ICON_FA_ROTATE },
			{ "rotate-left", ICON_FA_ROTATE_LEFT },
			{ "rotate-right", ICON_FA_ROTATE_RIGHT },
			{ "ruler", ICON_FA_RULER },
			{ "screwdriver-wrench", ICON_FA_SCREWDRIVER_WRENCH },
			{ "server", ICON_FA_SERVER },
			{ "shapes", ICON_FA_SHAPES },
			{ "shield", ICON_FA_SHIELD },
			{ "sliders", ICON_FA_SLIDERS },
			{ "stamp", ICON_FA_STAMP },
			{ "stop", ICON_FA_STOP },
			{ "sun", ICON_FA_SUN },
			{ "table-cells", ICON_FA_TABLE_CELLS },
			{ "tag", ICON_FA_TAG },
			{ "terminal", ICON_FA_TERMINAL },
			{ "trash", ICON_FA_TRASH },
			{ "tree", ICON_FA_TREE },
			{ "triangle-exclamation", ICON_FA_TRIANGLE_EXCLAMATION },
			{ "up-down-left-right", ICON_FA_UP_DOWN_LEFT_RIGHT },
			{ "up-right-and-down-left-from-center", ICON_FA_UP_RIGHT_AND_DOWN_LEFT_FROM_CENTER },
			{ "up-right-from-square", ICON_FA_UP_RIGHT_FROM_SQUARE },
			{ "upload", ICON_FA_UPLOAD },
			{ "user", ICON_FA_USER },
			{ "users", ICON_FA_USERS },
			{ "vector-square", ICON_FA_VECTOR_SQUARE },
			{ "video", ICON_FA_VIDEO },
			{ "volume-high", ICON_FA_VOLUME_HIGH },
			{ "wrench", ICON_FA_WRENCH },
			{ "xmark", ICON_FA_XMARK },
		};
		const auto it = icons.find(name);
		return it != icons.end() ? it->second : ICON_FA_SQUARE;
	}
}
