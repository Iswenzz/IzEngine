#include "Input.hpp"

#include "Keyboard.hpp"
#include "Mouse.hpp"

namespace IzEngine
{
	void Input::Reset()
	{
		for (auto& input : Inputs)
		{
			input.PrevState = input.State;
			input.Pressed = false;

			if (input.State == INPUT_UP)
				input.State = INPUT_NONE;
		}
		Mouse::Delta = { 0, 0 };
		Mouse::ScrollDelta = 0;
		Keyboard::Char = 0;
	}

	// Raw input stops with the focus, so the release of anything held at that moment never comes.
	void Input::Release()
	{
		for (auto& input : Inputs)
			if (input.State == INPUT_DOWN)
				input.State = INPUT_UP;
	}

	const InputInfo* Input::Find(InputEnum input)
	{
		if (input <= Input_None || input >= Input_Count)
			return nullptr;

		const InputInfo& info = Inputs[input];
		return info.IsRegistered() ? &info : nullptr;
	}

	bool Input::IsUp(InputEnum input)
	{
		const auto info = Find(input);
		return info && info->State == INPUT_UP;
	}

	bool Input::IsDown(InputEnum input)
	{
		const auto info = Find(input);
		return info && info->State == INPUT_DOWN;
	}

	bool Input::IsPressed(InputEnum input)
	{
		const auto info = Find(input);
		return info && info->Pressed;
	}

	void Input::SetState(InputEnum input, int state)
	{
		if (!Find(input))
			return;

		InputInfo& info = Inputs[input];
		if (state == INPUT_DOWN && info.State != INPUT_DOWN)
			info.Pressed = true;

		info.State = state;
	}

	InputEnum Input::MapKey(int input)
	{
		if (input < 0 || input >= static_cast<int>(KeyboardOSToID.size()))
			return Input_None;

		return KeyboardOSToID[input];
	}

	InputEnum Input::MapMouse(int input)
	{
		const auto it = MouseOSToID.find(input);
		return it != MouseOSToID.end() ? it->second : Input_None;
	}

	const char* Input::GetName(InputEnum input)
	{
		const auto info = Find(input);
		return info ? info->Name.c_str() : "None";
	}

	// What to call them on the screen: "W A S D", or "Z Q S D" with a French keyboard.
	std::string Input::NamesAt(std::initializer_list<InputEnum> places)
	{
		std::string names;
		for (const InputEnum place : places)
			names += std::format("{}{}", names.empty() ? "" : " ", GetName(AtPlace(place)));
		return names;
	}
}
