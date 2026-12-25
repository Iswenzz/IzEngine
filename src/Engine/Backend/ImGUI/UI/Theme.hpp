#pragma once
#include "Engine/Backend/ImGUI/Base.hpp"

namespace IzEngine
{
	// The look of a program that is all interface, such as an editor: dark greys and one blue, as Unreal has them.
	class API Theme
	{
	public:
		static constexpr ImU32 Accent = IM_COL32(0, 112, 224, 255);
		static constexpr ImU32 Good = IM_COL32(86, 180, 92, 255);
		static constexpr ImU32 Warn = IM_COL32(232, 170, 54, 255);
		static constexpr ImU32 Bad = IM_COL32(232, 74, 62, 255);
		static constexpr ImU32 Quiet = IM_COL32(140, 140, 140, 255);
		static constexpr ImU32 AxisX = IM_COL32(224, 62, 54, 255);
		static constexpr ImU32 AxisY = IM_COL32(112, 188, 46, 255);
		static constexpr ImU32 AxisZ = IM_COL32(44, 126, 235, 255);

		static inline ImFont* Regular = nullptr;
		static inline ImFont* Bold = nullptr;
		static inline ImFont* Mono = nullptr;
		static inline float Scale = 1.0f;

		static void LoadFonts();
		static void Apply(float scale);
		static const char* Icon(const std::string& name);
		static float Px(float size);
	};
}
