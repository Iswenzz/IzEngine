#include "Gamepad.hpp"

namespace IzEngine
{
	constexpr float Middle = 0.2f; // Worn sticks do not come back to zero,
	constexpr float Edge = 0.95f;  // and few reach one in every direction.
	constexpr float Pushed = 0.5f;

	static vec2 Settle(const vec2& stick)
	{
		const float length = glm::length(stick);
		if (!(length > Middle))
			return vec2(0.0f);
		return stick / length * std::min((length - Middle) / (Edge - Middle), 1.0f);
	}

	// Once for each frame of a program that wants it. Nothing else asks the system for gamepads.
	void Gamepad::Read()
	{
		GamepadState state;
		IsConnected = Ask(state);
		Take(IsConnected ? state : GamepadState());
	}

	void Gamepad::Take(const GamepadState& state)
	{
		LeftStick = Settle(state.LeftStick);
		RightStick = Settle(state.RightStick);

		const auto set = [](InputEnum key, bool held)
		{
			if (held != Input::IsDown(key))
				Input::SetState(key, held ? INPUT_DOWN : INPUT_UP);
		};
		for (int key = Key_GamepadStart; key <= Key_GamepadR3; key++)
			set(static_cast<InputEnum>(key), std::ranges::contains(state.Held, static_cast<InputEnum>(key)));

		set(Key_GamepadL2, state.LeftTrigger > Pushed);
		set(Key_GamepadR2, state.RightTrigger > Pushed);
		set(Key_GamepadLStickLeft, LeftStick.x < -Pushed);
		set(Key_GamepadLStickRight, LeftStick.x > Pushed);
		set(Key_GamepadLStickUp, LeftStick.y > Pushed);
		set(Key_GamepadLStickDown, LeftStick.y < -Pushed);
		set(Key_GamepadRStickLeft, RightStick.x < -Pushed);
		set(Key_GamepadRStickRight, RightStick.x > Pushed);
		set(Key_GamepadRStickUp, RightStick.y > Pushed);
		set(Key_GamepadRStickDown, RightStick.y < -Pushed);
	}
}
