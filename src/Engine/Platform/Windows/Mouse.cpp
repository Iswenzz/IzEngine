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

	// A raw input report already read, of any device.
	void Mouse::ProcessRaw(const void* input)
	{
		const RAWINPUT& raw = *static_cast<const RAWINPUT*>(input);
		if (raw.header.dwType != RIM_TYPEMOUSE)
			return;

		LastDelta = vec2{ raw.data.mouse.lLastX, raw.data.mouse.lLastY };
		Delta += LastDelta;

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
}
