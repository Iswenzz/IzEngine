#pragma once
#include "Engine/Backend/ImGUI/Base.hpp"

namespace IzEngine
{
	// Which key runs which command. A command brings its own; what the user chose, by command name, wins.
	class API Shortcuts
	{
	public:
		static ImGuiKeyChord Parse(const std::string& text);
		static std::string Name(ImGuiKeyChord chord);
		static void Apply(const nlohmann::json& chosen);
		static void Set(nlohmann::json& chosen, const std::string& command, const std::string& shortcut);
		static void Reset(nlohmann::json& chosen, const std::string& command);
		static std::string Default(const std::string& command);
		static std::string Conflict(const std::string& command, const std::string& shortcut);
		static void Claim(ImGuiKeyChord chord);
		static std::string Pressed();

	private:
		static inline std::unordered_map<std::string, std::string> Defaults;
		static inline std::vector<ImGuiKeyChord> Claimed;
	};
}
