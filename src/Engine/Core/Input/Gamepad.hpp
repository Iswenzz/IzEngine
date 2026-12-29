#pragma once
#include "Input.hpp"

#include "Engine/Core/Math/Math.hpp"

namespace IzEngine
{
	// As the system says it, sticks to the right and up.
	struct GamepadState
	{
		std::vector<InputEnum> Held;
		vec2 LeftStick = vec2(0.0f);
		vec2 RightStick = vec2(0.0f);
		float LeftTrigger = 0.0f;
		float RightTrigger = 0.0f;
	};

	// The first gamepad there is. Its buttons, sticks and triggers are keys of Input as well.
	class API Gamepad
	{
	public:
		static inline bool IsConnected = false;
		static inline vec2 LeftStick = vec2(0.0f); // One at most, and nothing near the middle.
		static inline vec2 RightStick = vec2(0.0f);

		static void Read();
		static void Take(const GamepadState& state);

	private:
		static bool Ask(GamepadState& state);
	};
}
