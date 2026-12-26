#include "Memory.hpp"
#include "Themes.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

// What the interface has only over a game: the key that opens it, the player's HUD and the windows of its menu.
namespace IzEngine
{
	constexpr float MinHUDScale = 0.5f;
	constexpr float MaxHUDScale = 2.0f;
	constexpr float MaxSafeArea = 0.15f;

	// Only keys nothing else uses: a mouse button, a letter or Space would toggle the menu on every click
	// or keystroke.
	static bool CanOpenMenu(InputEnum key)
	{
		switch (key)
		{
		case Key_F1:
		case Key_F2:
		case Key_F3:
		case Key_F4:
		case Key_F5:
		case Key_F6:
		case Key_F7:
		case Key_F8:
		case Key_F9:
		case Key_F10:
		case Key_F11:
		case Key_F12:
		case Key_Insert:
		case Key_Delete:
		case Key_Home:
		case Key_End:
		case Key_PageUp:
		case Key_PageDown:
		case Key_ScrollLock:
		case Key_Pause:
			return true;
		default:
			return false;
		}
	}

	// The menu's key, the HUD's size and the windows every overlay has.
	void UI::LoadOverlay()
	{
		KeyOpen = Bind(Key_F10);
		if (Serialized.contains("KeyOpen"))
			KeyOpen = Serialized["KeyOpen"];
		if (!CanOpenMenu(KeyOpen.Input))
			KeyOpen = Bind(Key_F10);
		if (Serialized.contains("HUD") && Serialized["HUD"].is_object())
		{
			const nlohmann::json& hud = Serialized["HUD"];
			Draw2D::Screen.Scale = std::clamp(hud.value("Scale", 1.0f), MinHUDScale, MaxHUDScale);
			Draw2D::Screen.SafeArea = std::clamp(hud.value("SafeArea", 0.0f), 0.0f, MaxSafeArea);
		}
		Add<UC::Themes>();
		Add<UC::Memory>();
	}

	void UI::Welcome()
	{
		static bool welcomed = false;
		if (std::exchange(welcomed, true))
			return;

		constexpr auto english = "{} — Press {} to open the menu";
		const std::string_view name = APPLICATION_NAME;
		const char* bound = Input::GetName(KeyOpen.Input);
		const std::string_view key = bound ? bound : "";
		std::string message;

		try
		{
			message = std::vformat(Text("engine.welcome", english), std::make_format_args(name, key));
		}
		catch (const std::format_error&)
		{
			message = std::vformat(english, std::make_format_args(name, key));
		}
		Notifications::Push(message, NotificationLevel::Info, 6.0f, 2.0f);
	}

	// Opens and closes the interface over a game, which gets a cursor of its own.
	void UI::Toggle()
	{
		if (Modal)
		{
			Open = true;
		}
		else
		{
			if (Input::IsPressed(Key_Escape))
				Open = false;

			if (!CanOpenMenu(KeyOpen.Input))
				KeyOpen = Bind(Key_F10);
			if (MenuKeyEnabled && KeyOpen.IsPressed())
				Open = !Open;
		}
		ImGui::GetIO().MousePos = Mouse::Position;
		ImGui::GetIO().MouseDrawCursor = UI::Open;
	}

	void UI::HUDMenu()
	{
		if (!ImGui::BeginSection(Text("engine.hud", "HUD")))
			return;

		ImGui::Property(Text("engine.hud.edit", "Move Elements"));
		ImGui::Switch("##edit", &DesignMode);
		ImGui::Property(Text("engine.hud.scale", "Scale"));
		ImGui::SliderFloat("##scale", &Draw2D::Screen.Scale, MinHUDScale, MaxHUDScale, "%.2f",
			ImGuiSliderFlags_AlwaysClamp);
		ImGui::Property(Text("engine.hud.safearea", "Safe Area"));
		ImGui::SliderFloat("##safearea", &Draw2D::Screen.SafeArea, 0.0f, MaxSafeArea, "%.2f",
			ImGuiSliderFlags_AlwaysClamp);
		ImGui::EndSection();
	}

	// Whether this key is the menu's, which the program then sees nothing of.
	bool UI::IsMenuKey(InputEnum key)
	{
		return Desc.Overlay && MenuKeyEnabled && key != Input_None && key == KeyOpen.Input;
	}

	void UI::OpenMenu()
	{
		Open = true;
	}
}
