#pragma once
#include "Engine/Backend/ImGUI/Components/Frame.hpp"

namespace IzEngine
{
	// A window put away in the strip at an edge of the screen.
	struct CollapsedWindow
	{
		DockSide Edge = DockSide::None;
		uint32_t Node = 0; // The dock node it was in, together with the others that were put away with it.
	};

	// Arranges the windows that have a side, where the interface was started with docking.
	class API Docking
	{
	public:
		static inline std::function<void()>
			Footer; // Drawn behind the names in the bottom strip, which then always stays.

		static bool IsOn();
		static void Begin();
		static void Space(bool hidden = false);

		static void Place(const Frame& frame);
		static void Focus(const std::string& name);
		static void Reset(const std::vector<std::string>& front = {}, const std::vector<DockSide>& away = {});

		static void Collapse(const std::string& name);
		static void Expand(const std::string& name);
		static void Peek(const std::string& name);
		static bool IsCollapsed(const std::string& name);
		static bool IsPeeked(const std::string& name);
		static bool BeginPeek(Frame& frame);

		static std::string Save();
		static void Load(const std::string& layout);

	private:
		static constexpr int SettlingFrames = 3;

		static inline std::string Loaded;
		static inline std::deque<std::string> Wanted;
		static inline std::vector<DockSide> Away; // Sides that begin in their strip once it is built.
		static inline bool Rebuild = false;
		static inline int Settling = 0; // Frames until windows that were just docked can be brought to the front.
		static inline std::map<std::string, CollapsedWindow> Collapsed;
		static inline std::string Peeked;
		static inline bool HadStrips = false;
		static inline bool Peeking = false;

		static uint32_t Find(DockSide side);
		static void Build(uint32_t space);
		static void DrawStrip(DockSide edge);
		static void DrawButtons(uint32_t space);
		static void ReadCollapsed(const std::string& layout);
	};
}
