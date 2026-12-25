#include "Shortcuts.hpp"

#include "Engine/Plugins/Command.hpp"
#include "Engine/Plugins/Registry.hpp"

namespace IzEngine
{
	static std::string Lower(std::string text)
	{
		std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return text;
	}

	static const std::map<std::string, ImGuiKey>& Keys()
	{
		static const std::map<std::string, ImGuiKey> keys = []
		{
			std::map<std::string, ImGuiKey> all;
			for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END; key++)
			{
				const auto value = static_cast<ImGuiKey>(key);
				if (value < ImGuiKey_GamepadStart || value > ImGuiKey_GamepadRStickDown)
					all[Lower(ImGui::GetKeyName(value))] = value;
			}
			all["`"] = ImGuiKey_GraveAccent;
			all[","] = ImGuiKey_Comma;
			all["."] = ImGuiKey_Period;
			all["/"] = ImGuiKey_Slash;
			all["-"] = ImGuiKey_Minus;
			all["="] = ImGuiKey_Equal;
			all["["] = ImGuiKey_LeftBracket;
			all["]"] = ImGuiKey_RightBracket;
			all["esc"] = ImGuiKey_Escape;
			all["del"] = ImGuiKey_Delete;
			return all;
		}();
		return keys;
	}

	ImGuiKeyChord Shortcuts::Parse(const std::string& text)
	{
		ImGuiKeyChord chord = 0;
		bool found = false;

		for (const auto part : std::views::split(text, '+'))
		{
			const std::string name = Lower(std::string(part.begin(), part.end()));
			if (name == "ctrl")
				chord |= ImGuiMod_Ctrl;
			else if (name == "shift")
				chord |= ImGuiMod_Shift;
			else if (name == "alt")
				chord |= ImGuiMod_Alt;
			else if (const auto it = Keys().find(name); it != Keys().end() && !found)
			{
				chord |= it->second;
				found = true;
			}
			else
				return 0;
		}
		return found ? chord : 0;
	}

	std::string Shortcuts::Name(ImGuiKeyChord chord)
	{
		std::string text;
		if (chord & ImGuiMod_Ctrl)
			text += "Ctrl+";
		if (chord & ImGuiMod_Alt)
			text += "Alt+";
		if (chord & ImGuiMod_Shift)
			text += "Shift+";

		const auto key = static_cast<ImGuiKey>(chord & ~ImGuiMod_Mask_);
		return key == ImGuiKey_None ? "" : key == ImGuiKey_GraveAccent ? text + "`" : text + ImGui::GetKeyName(key);
	}

	void Shortcuts::Apply(const nlohmann::json& chosen)
	{
		for (const Registered<Command>& command : Registry::All<Command>())
		{
			const auto [it, fresh] = Defaults.emplace(command.Item->Name, command.Item->Shortcut);
			const auto own = chosen.find(command.Item->Name);
			command.Item->Shortcut = own != chosen.end() && own->is_string() ? own->get<std::string>() : it->second;
		}
	}

	void Shortcuts::Set(nlohmann::json& chosen, const std::string& command, const std::string& shortcut)
	{
		chosen[command] = shortcut;
		Apply(chosen);
	}

	void Shortcuts::Reset(nlohmann::json& chosen, const std::string& command)
	{
		chosen.erase(command);
		Apply(chosen);
	}

	std::string Shortcuts::Default(const std::string& command)
	{
		const auto it = Defaults.find(command);
		return it != Defaults.end() ? it->second : "";
	}

	std::string Shortcuts::Conflict(const std::string& command, const std::string& shortcut)
	{
		const ImGuiKeyChord chord = Parse(shortcut);
		for (const Registered<Command>& other : Registry::All<Command>())
		{
			if (chord && other.Item->Name != command && Parse(other.Item->Shortcut) == chord)
				return other.Item->Name;
		}
		return "";
	}

	// Has to be called every frame for as long as the panel wants the key.
	void Shortcuts::Claim(ImGuiKeyChord chord)
	{
		Claimed.push_back(chord);
	}

	std::string Shortcuts::Pressed()
	{
		const std::vector<ImGuiKeyChord> taken = std::exchange(Claimed, {});
		if (ImGui::GetIO().WantTextInput || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
			return {};

		static std::unordered_map<std::string, ImGuiKeyChord> read;
		std::string pressed;

		for (const Registered<Command>& command : Registry::All<Command>())
		{
			if (command.Item->Shortcut.empty())
				continue;

			const auto [it, fresh] = read.try_emplace(command.Item->Shortcut, 0);
			if (fresh)
				it->second = Parse(it->first);
			if (it->second && !std::ranges::contains(taken, it->second)
				&& ImGui::IsKeyChordPressed(it->second, ImGuiInputFlags_None))
				pressed = command.Item->Name;
		}
		return pressed;
	}
}
