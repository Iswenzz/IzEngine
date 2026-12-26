#pragma once

namespace IzEngine
{
	struct UIDesc
	{
		bool Overlay = true;  // Over a game, opened by a key. Without it the interface is always open.
		bool Docking = false; // Windows dock into each other and leave the main one, if ImGui was built with docking.
		bool Persist = true;  // Windows, theme and HUD are kept in ui.json.
	};
}
