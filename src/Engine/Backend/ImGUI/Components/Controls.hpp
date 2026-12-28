#pragma once
#include "Engine/Backend/ImGUI/UI/Theme.hpp"
#include "Engine/Core/Reflection/Property.hpp"

namespace IzEngine
{
	struct PropertyEdit
	{
		bool Started = false;
		bool Changed = false;
		bool Finished = false;
		bool Reset = false;
	};

	// The parts an editor's panels are made of, in the look of Theme.
	class API Controls
	{
	public:
		static inline std::function<bool(const char* id, const std::string& kind, std::string& value, bool readOnly)>
			PickAsset;

		static bool IconButton(const char* icon, const char* tip, bool lit = false, float size = 0.0f);
		static bool TextButton(const char* icon, const char* label, const char* tip, bool lit = false);
		static bool EdgeTab(const char* icon, const std::string& title, ImGuiDir edge, bool lit = false);
		static bool Search(const char* id, std::string& text, const char* hint, float width = -1.0f);
		static bool Matches(const std::string& text, const std::string& search);
		static void Tip(const std::string& text);
		static void Quiet(const std::string& text);
		static bool Section(const char* id, const std::string& label, const char* icon = nullptr,
			bool* removed = nullptr);

		static bool BeginProperties(const char* id);
		static void EndProperties();
		static PropertyEdit Row(const Property& property, void* object, const void* defaults, bool mixed = false);
		static PropertyEdit Values(std::span<const Parameter> parameters, nlohmann::json& values);
		static PropertyEdit Vector(const char* id, float* values, float step, const char* format = "%.3f",
			float unset = 0.0f);

		static std::string Spaced(const std::string& name);
		static std::string Bytes(uint64_t bytes);
	};
}
