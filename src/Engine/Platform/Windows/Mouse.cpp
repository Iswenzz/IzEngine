#include "Base.hpp"

#include "Engine/Core/Input/Input.hpp"
#include "Engine/Core/Input/Mouse.hpp"
#include "Engine/Core/System/Window.hpp"

namespace IzEngine
{
	void Mouse::Register()
	{
		IZ_ASSERT(Window::Handle, "Window is not initialized.");

		RAWINPUTDEVICE rid;
		rid.usUsagePage = 0x01;
		rid.usUsage = 0x02;
		rid.dwFlags = 0;
		rid.hwndTarget = reinterpret_cast<HWND>(Window::Handle);

		if (!RegisterRawInputDevices(&rid, 1, sizeof(rid)))
			Log::WriteLine(Channel::Error, "Failed to register raw input device.");
	}

	void Mouse::Process(uint64_t msg, uint64_t state)
	{
		IZ_ASSERT(Window::Handle, "Window is not initialized.");

		if (msg == WM_MOUSEMOVE)
		{
			const int x = static_cast<int16_t>(LOWORD(static_cast<DWORD>(state)));
			const int y = static_cast<int16_t>(HIWORD(static_cast<DWORD>(state)));

			Position = { x, y };
			return;
		}
		if (msg == WM_INPUT)
		{
			LastDelta = {};

			HWND hWnd = reinterpret_cast<HWND>(Window::Handle);
			HRAWINPUT hRaw = reinterpret_cast<HRAWINPUT>(state);
			RAWINPUT raw = { 0 };
			UINT size = 0;

			if (GetRawInputData(hRaw, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER)) == -1)
				return;
			if (size > sizeof(RAWINPUT))
				return;
			if (GetRawInputData(hRaw, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) != size)
				return;

			ProcessRaw(&raw);
		}
	}

	void Mouse::ProcessRaw(const void* input)
	{
		const RAWINPUT& raw = *static_cast<const RAWINPUT*>(input);
		if (raw.header.dwType != RIM_TYPEMOUSE)
			return;

		LastDelta = vec2{ raw.data.mouse.lLastX, raw.data.mouse.lLastY };
		Delta += LastDelta;
		IsAbsolute = raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE;
		HeldMoved += LastDelta;

		if (raw.data.mouse.usButtonFlags & RI_MOUSE_WHEEL)
			ScrollDelta += static_cast<short>(raw.data.mouse.usButtonData) / static_cast<float>(WHEEL_DELTA);

		if (raw.data.mouse.usButtonFlags & RI_MOUSE_BUTTON_1_DOWN)
			Input::SetState(Button_Left, INPUT_DOWN);
		if (raw.data.mouse.usButtonFlags & RI_MOUSE_BUTTON_1_UP)
			Input::SetState(Button_Left, INPUT_UP);

		if (raw.data.mouse.usButtonFlags & RI_MOUSE_BUTTON_2_DOWN)
			Input::SetState(Button_Right, INPUT_DOWN);
		if (raw.data.mouse.usButtonFlags & RI_MOUSE_BUTTON_2_UP)
			Input::SetState(Button_Right, INPUT_UP);

		if (raw.data.mouse.usButtonFlags & RI_MOUSE_BUTTON_3_DOWN)
			Input::SetState(Button_Middle, INPUT_DOWN);
		if (raw.data.mouse.usButtonFlags & RI_MOUSE_BUTTON_3_UP)
			Input::SetState(Button_Middle, INPUT_UP);
	}

	// Hides the cursor and keeps it in place, so that a drag never ends at the edge of the screen.
	void Mouse::Hold(bool state)
	{
		Taken = Taken && state;
		if (state == Held || Window::IsHidden)
			return;

		Held = state;
		HeldDelta = HeldMoved = {};

		if (!state)
		{
			ClipCursor(nullptr);
			while (ShowCursor(TRUE) < 0)
				;
			return;
		}
		POINT at = { 0 };
		GetCursorPos(&at);
		HeldAt = vec2(at.x, at.y);

		while (ShowCursor(FALSE) >= 0)
			;
		Pin();
	}

	// Holds it for a game, at a place of the screen: until it is let go, the interface hears nothing of it.
	void Mouse::Take(const vec2& at)
	{
		Hold(true);
		Taken = true;
		if (!Held)
			return;

		HeldAt = at;
		Pin();
	}

	bool Mouse::IsHeld()
	{
		return Held;
	}

	bool Mouse::IsTaken()
	{
		return Taken;
	}

	// Moved back alone, it would still be over something else in between, and a click would go there.
	void Mouse::Pin()
	{
		const RECT spot = { static_cast<LONG>(HeldAt.x), static_cast<LONG>(HeldAt.y), static_cast<LONG>(HeldAt.x) + 1,
			static_cast<LONG>(HeldAt.y) + 1 };
		ClipCursor(IsAbsolute ? nullptr : &spot);
		SetCursorPos(spot.left, spot.top);
	}

	// Once a frame. The cursor stops at the edges of the screen and Windows speeds it up, so the mouse itself is asked.
	// Lets go when another program comes to the front.
	void Mouse::Follow()
	{
		if (!Held)
			return;

		POINT at = { 0 };
		GetCursorPos(&at);
		const vec2 moved = std::exchange(HeldMoved, vec2(0.0f));
		HeldDelta = IsAbsolute ? vec2(at.x, at.y) - HeldAt : moved;

		// Windows forgets the pin whenever another window comes to the front.
		if (Window::IsBehind())
			Hold(false);
		else
			Pin();
	}
}
