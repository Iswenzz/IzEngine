#pragma once
#include "Engine/Backend/ImGUI/Components/Frame.hpp"

namespace IzEngine
{
	// Arranges the windows that have a side, where the interface was started with docking.
	class API Docking
	{
	public:
		static bool IsOn();
		static void Begin();
		static void Space(bool hidden = false);

		static void Place(const Frame& frame);
		static void Focus(const std::string& name);
		static void Reset(const std::vector<std::string>& front = {});

		static std::string Save();
		static void Load(const std::string& layout);

	private:
		static constexpr int SettlingFrames = 3;

		static inline std::string Loaded;
		static inline std::deque<std::string> Wanted;
		static inline bool Rebuild = false;
		// Frames until windows that were just docked can be brought to the front.
		static inline int Settling = 0;

		static uint32_t Find(DockSide side);
		static void Build(uint32_t space);
	};
}
