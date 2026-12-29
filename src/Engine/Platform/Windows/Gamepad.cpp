#include "Base.hpp"

#include "Engine/Core/Input/Gamepad.hpp"
#include "Engine/Core/System/DynamicLibrary.hpp"

#include <Xinput.h>

namespace IzEngine
{
	using Clock = std::chrono::steady_clock;

	constexpr std::chrono::seconds LookAgain(2); // Asking for one that is not there takes long.

	// Loaded when it is first asked for: programs without games do not need it.
	static decltype(&XInputGetState) Asker()
	{
		std::string error;
		void* library = DynamicLibrary::Load(DynamicLibrary::SystemFolder() / "xinput1_4.dll",
			DynamicLibrary::SystemFolder(), error);
		return library ? reinterpret_cast<decltype(&XInputGetState)>(DynamicLibrary::Symbol(library, "XInputGetState"))
					   : nullptr;
	}

	static vec2 Stick(SHORT x, SHORT y)
	{
		return glm::max(vec2(x, y) / 32767.0f, vec2(-1.0f));
	}

	bool Gamepad::Ask(GamepadState& state)
	{
		static const auto ask = Asker();
		static DWORD which = 0;
		static Clock::time_point again;
		if (!ask || (!IsConnected && Clock::now() < again))
			return false;

		XINPUT_STATE raw = {};
		bool found = IsConnected && ask(which, &raw) == ERROR_SUCCESS;
		for (DWORD i = 0; !found && i < XUSER_MAX_COUNT; i++)
		{
			found = ask(i, &raw) == ERROR_SUCCESS;
			which = i;
		}
		if (!found)
		{
			again = Clock::now() + LookAgain;
			return false;
		}
		static constexpr std::pair<WORD, InputEnum> Buttons[] = {
			{ XINPUT_GAMEPAD_START, Key_GamepadStart },
			{ XINPUT_GAMEPAD_BACK, Key_GamepadBack },
			{ XINPUT_GAMEPAD_X, Key_GamepadFaceLeft },
			{ XINPUT_GAMEPAD_B, Key_GamepadFaceRight },
			{ XINPUT_GAMEPAD_Y, Key_GamepadFaceUp },
			{ XINPUT_GAMEPAD_A, Key_GamepadFaceDown },
			{ XINPUT_GAMEPAD_DPAD_LEFT, Key_GamepadDpadLeft },
			{ XINPUT_GAMEPAD_DPAD_RIGHT, Key_GamepadDpadRight },
			{ XINPUT_GAMEPAD_DPAD_UP, Key_GamepadDpadUp },
			{ XINPUT_GAMEPAD_DPAD_DOWN, Key_GamepadDpadDown },
			{ XINPUT_GAMEPAD_LEFT_SHOULDER, Key_GamepadL1 },
			{ XINPUT_GAMEPAD_RIGHT_SHOULDER, Key_GamepadR1 },
			{ XINPUT_GAMEPAD_LEFT_THUMB, Key_GamepadL3 },
			{ XINPUT_GAMEPAD_RIGHT_THUMB, Key_GamepadR3 },
		};
		for (const auto& [bit, key] : Buttons)
		{
			if (raw.Gamepad.wButtons & bit)
				state.Held.push_back(key);
		}
		state.LeftStick = Stick(raw.Gamepad.sThumbLX, raw.Gamepad.sThumbLY);
		state.RightStick = Stick(raw.Gamepad.sThumbRX, raw.Gamepad.sThumbRY);
		state.LeftTrigger = static_cast<float>(raw.Gamepad.bLeftTrigger) / 255.0f;
		state.RightTrigger = static_cast<float>(raw.Gamepad.bRightTrigger) / 255.0f;
		return true;
	}
}
