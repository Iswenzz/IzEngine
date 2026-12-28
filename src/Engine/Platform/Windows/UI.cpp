#include "Base.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Core/Input/Mouse.hpp"
#include "Engine/Core/System/Window.hpp"

#include <imgui_impl_win32.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND window, UINT msg, WPARAM wParam, LPARAM lParam);

namespace IzEngine
{
	void UI::Attach()
	{
		ImGui_ImplWin32_Init(Window::Handle);
	}

	void UI::Detach()
	{
		ImGui_ImplWin32_Shutdown();
	}

	// The time, the mouse and the size of the window, for the frame that begins.
	void UI::Follow()
	{
		ImGui_ImplWin32_NewFrame();

		// ImGui asks for the cursor by itself as well. Nowhere is the last word of this frame.
		if (Mouse::IsTaken())
			ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
	}

	// A release is none of them: ImGui may have seen the press.
	static bool IsMouse(int msg)
	{
		switch (msg)
		{
		case WM_MOUSEMOVE:
		case WM_NCMOUSEMOVE:
		case WM_LBUTTONDOWN:
		case WM_LBUTTONDBLCLK:
		case WM_RBUTTONDOWN:
		case WM_RBUTTONDBLCLK:
		case WM_MBUTTONDOWN:
		case WM_MBUTTONDBLCLK:
		case WM_XBUTTONDOWN:
		case WM_XBUTTONDBLCLK:
		case WM_MOUSEWHEEL:
		case WM_MOUSEHWHEEL:
			return true;
		}
		return false;
	}

	// The window's messages as ImGui's input. True for what is the interface's alone.
	bool UI::Process(void* handle, int msg, uintptr_t arg1, uintptr_t arg2)
	{
		// The menu key's own messages go no further. Only those: a dropped release would leave ImGui with a modifier
		// that is down for good.
		switch (msg)
		{
		case WM_KEYDOWN:
		case WM_KEYUP:
		case WM_SYSKEYDOWN:
		case WM_SYSKEYUP:
			if (IsMenuKey(Input::MapKey(static_cast<int>(arg1))))
				return true;
			break;
		}
		if (!Open || (Mouse::IsTaken() && IsMouse(msg)))
			return false;

		{
			std::scoped_lock lock(InputMutex);
			if (ImGui_ImplWin32_WndProcHandler(reinterpret_cast<HWND>(handle), msg, arg1, arg2))
				return true;
		}
		// Alt and F10 would start the system menu's loop, which swallows every key until it is left.
		switch (msg)
		{
		case WM_SYSKEYDOWN:
		case WM_SYSKEYUP:
			return arg1 == VK_MENU || arg1 == VK_F10;
		case WM_SYSCHAR:
			return true;
		case WM_SYSCOMMAND:
			return (arg1 & 0xFFF0) == SC_KEYMENU || (Window::IsSwapped && (arg1 & 0xFFF0) == SC_MOUSEMENU);
		}
		return false;
	}
}
