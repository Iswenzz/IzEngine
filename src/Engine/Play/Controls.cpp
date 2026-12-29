#include "Controls.hpp"

#include "Engine/Core/Input/Gamepad.hpp"
#include "Engine/Core/Input/Mouse.hpp"
#include "Engine/Plugins/Registry.hpp"

namespace IzEngine::Play
{
	static bool AddOwn()
	{
		Registry::Add(std::string(),
			Action{ "Fire", "What the thing in the hand does", { Button_Left, Key_GamepadR2 } });
		Registry::Add(std::string(), Action{ "Aim", "The other thing it does", { Button_Right, Key_GamepadL2 } });
		Registry::Add(std::string(),
			Action{ "Use", "Opens, takes or presses what is in front", { Key_E, Key_GamepadFaceLeft } });
		Registry::Add(std::string(), Action{ "Reload", "Fills it up again", { Key_R, Key_GamepadFaceUp } });
		return true;
	}

	const Action* Actions::Find(const std::string& name)
	{
		[[maybe_unused]] static const bool ready = AddOwn();
		const Action* found = nullptr;
		for (const Registered<Action>& action : Registry::All<Action>())
		{
			if (action.Item->Name == name)
				found = action.Item;
		}
		return found;
	}

	std::vector<std::string> Actions::Names()
	{
		Find({});
		std::vector<std::string> names;
		for (const Registered<Action>& action : Registry::All<Action>())
		{
			if (!std::ranges::contains(names, action.Item->Name))
				names.push_back(action.Item->Name);
		}
		return names;
	}

	// The key to press for one that a game names. That is its letter, as it stands in the game's own help, except where
	// walking takes this letter or left it: those are at the place where a US keyboard has them.
	static InputEnum Own(InputEnum key)
	{
		const auto walks = [key](InputEnum place) { return key == place || key == Input::AtPlace(place); };
		return std::ranges::any_of(std::array{ Key_W, Key_A, Key_S, Key_D }, walks) ? Input::AtPlace(key) : key;
	}

	// Of the keyboard, the held mouse and a gamepad.
	Controls Controls::Read(float delta)
	{
		Gamepad::Read();
		const auto any = [](std::span<const InputEnum> keys)
		{
			return std::ranges::any_of(keys,
				[](InputEnum named)
				{
					const InputEnum key = Own(named);
					return Input::IsDown(key) || Input::IsPressed(key);
				});
		};
		const auto axis = [&](std::array<InputEnum, 2> more, std::array<InputEnum, 2> less)
		{ return static_cast<float>(any(more)) - static_cast<float>(any(less)); };

		Controls controls;
		controls.Move = { axis({ Key_D, Key_RightArrow }, { Key_A, Key_LeftArrow }),
			axis({ Key_W, Key_UpArrow }, { Key_S, Key_DownArrow }) };
		controls.Move += Gamepad::LeftStick;
		if (const float length = glm::length(controls.Move); length > 1.0f)
			controls.Move /= length;

		// Slower near the middle, to aim.
		const vec2 stick = Gamepad::RightStick * glm::length(Gamepad::RightStick);
		controls.Look = vec2(Mouse::HeldDelta.x, -Mouse::HeldDelta.y) * TurnSpeed + stick * StickSpeed * delta;
		controls.Jump = any(std::array{ Key_Space, Key_GamepadFaceDown });
		controls.Crouch = any(std::array{ Key_Ctrl, Key_C, Key_GamepadFaceRight });
		controls.Sprint = any(std::array{ Key_Shift, Key_GamepadL3 });
		for (const std::string& name : Actions::Names())
		{
			if (any(Actions::Find(name)->Keys))
				controls.Actions.insert(name);
		}
		return controls;
	}
}
