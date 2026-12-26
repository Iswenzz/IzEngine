#pragma once

namespace IzEngine
{
	struct UIDesc
	{
		// Over a game, where a key opens and closes it. Without, the interface is the program and always open.
		bool Overlay = true;
		// Windows dock into each other and leave the main one, where ImGui was built with docking.
		bool Docking = false;
		// Windows, theme and HUD are kept in ui.json.
		bool Persist = true;
	};
}
