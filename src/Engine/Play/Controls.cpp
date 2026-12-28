#include "Controls.hpp"

#include "Engine/Core/Input/Mouse.hpp"
#include "Engine/Plugins/Registry.hpp"

namespace IzEngine::Play
{
	static bool AddOwn()
	{
		Registry::Add(std::string(), Action{ "Fire", "What the thing in the hand does", { Button_Left } });
		Registry::Add(std::string(), Action{ "Aim", "The other thing it does", { Button_Right } });
		Registry::Add(std::string(), Action{ "Use", "Opens, takes or presses what is in front", { Key_E } });
		Registry::Add(std::string(), Action{ "Reload", "Fills it up again", { Key_R } });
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

	// Of the keyboard and the held mouse.
	Controls Controls::Read()
	{
		const auto any = [](std::span<const InputEnum> keys) {
			return std::ranges::any_of(keys, [](InputEnum key) { return Input::IsDown(key) || Input::IsPressed(key); });
		};
		const auto axis = [&](std::array<InputEnum, 2> more, std::array<InputEnum, 2> less)
		{ return static_cast<float>(any(more)) - static_cast<float>(any(less)); };

		Controls controls;
		controls.Move = { axis({ Key_D, Key_RightArrow }, { Key_A, Key_LeftArrow }),
			axis({ Key_W, Key_UpArrow }, { Key_S, Key_DownArrow }) };
		if (const float length = glm::length(controls.Move); length > 1.0f)
			controls.Move /= length;

		controls.Look = vec2(Mouse::HeldDelta.x, -Mouse::HeldDelta.y) * TurnSpeed;
		controls.Jump = any(std::array{ Key_Space });
		controls.Crouch = any(std::array{ Key_Ctrl, Key_C });
		controls.Sprint = any(std::array{ Key_Shift });
		for (const std::string& name : Actions::Names())
		{
			if (any(Actions::Find(name)->Keys))
				controls.Actions.insert(name);
		}
		return controls;
	}
}
