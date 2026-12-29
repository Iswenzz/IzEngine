#include "Base.hpp"

#include "Engine/Core/Input/Keyboard.hpp"
#include "Engine/Core/Input/Mouse.hpp"
#include "Engine/Core/System/Window.hpp"
#include "Unicode.hpp"

#include <dwmapi.h>
#include <shellapi.h>

namespace IzEngine
{
	constexpr COLORREF DarkCaption = RGB(21, 21, 21);

	static std::vector<std::filesystem::path> TakeFiles(HDROP drop)
	{
		std::vector<std::filesystem::path> files;
		for (UINT i = 0; i < DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0); i++)
		{
			std::wstring name(DragQueryFileW(drop, i, nullptr, 0) + 1, L'\0');
			DragQueryFileW(drop, i, name.data(), static_cast<UINT>(name.size()));
			name.pop_back();
			files.emplace_back(name);
		}
		DragFinish(drop);
		return files;
	}

	static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		return Window::Update(hwnd, static_cast<int>(msg), wParam, lParam);
	}

	// The program's own icon is the first of its resources.
	static HICON LoadProgramIcon(HINSTANCE instance)
	{
		const HICON icon = LoadIconW(instance, MAKEINTRESOURCEW(1));
		return icon ? icon : LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
	}

	bool Window::Initialize(const WindowDesc& desc)
	{
		Desc = desc;
		IsSwapped = false;
		IsHidden = desc.Hidden;
		SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

		WNDCLASSEXW wc = { 0 };
		wc.cbSize = sizeof(wc);
		wc.style = CS_CLASSDC;
		wc.lpfnWndProc = WndProc;
		wc.hInstance = GetModuleHandleW(nullptr);
		wc.hIcon = LoadProgramIcon(wc.hInstance);
		wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
		wc.hbrBackground = desc.Fullscreen ? static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))
			: desc.Dark					   ? CreateSolidBrush(DarkCaption)
										   : nullptr;
		wc.lpszClassName = L"IzEngine";
		RegisterClassExW(&wc);

		const bool fills = desc.Fullscreen && !desc.Hidden;
		RECT area = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
		if (!fills)
			SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
		const LONG roomWidth = area.right - area.left;
		const LONG roomHeight = area.bottom - area.top;
		const LONG width = fills ? roomWidth : desc.Hidden ? desc.Width : std::min<LONG>(desc.Width, roomWidth);
		const LONG height = fills ? roomHeight : desc.Hidden ? desc.Height : std::min<LONG>(desc.Height, roomHeight);

		const HWND hwnd = CreateWindowExW(0, wc.lpszClassName, Unicode::Widen(desc.Title).c_str(),
			desc.Hidden || fills ? WS_POPUP : WS_OVERLAPPEDWINDOW, area.left + (roomWidth - width) / 2,
			area.top + (roomHeight - height) / 2, width, height, nullptr, nullptr, wc.hInstance, nullptr);
		if (!hwnd)
		{
			Log::WriteLine(Channel::Error, "Failed to open the window.");
			return false;
		}
		Attach(hwnd);
		SetDarkMode(desc.Dark);
		DragAcceptFiles(hwnd, TRUE);

		if (!desc.Hidden)
			ShowWindow(hwnd, desc.Maximized ? SW_SHOWMAXIMIZED : SW_SHOWDEFAULT);
		return true;
	}

	// Takes over a window of somebody else's, who goes on handling its messages and closes it.
	void Window::Swap(void* handle)
	{
		IsSwapped = true;
		IsHidden = false;
		Attach(handle);
	}

	void Window::Attach(void* handle)
	{
		const HWND hwnd = reinterpret_cast<HWND>(handle);
		Handle = handle;
		Open = handle;
		IsMinimized = false;

		RECT rect = { 0 };
		GetWindowRect(hwnd, &rect);
		Position = vec2(rect.left, rect.top);
		GetClientRect(hwnd, &rect);
		Size = vec2(rect.right, rect.bottom);

		Input::Initialize();
		Keyboard::Register();
		Mouse::Register();
	}

	void Window::Shutdown()
	{
		Mouse::Hold(false);
		if (Handle && !IsSwapped)
			DestroyWindow(reinterpret_cast<HWND>(Handle));

		Handle = nullptr;
		Open = false;
		OnClose = {};
		OnDrop = {};
		OnEnd = {};
	}

	intptr_t Window::Update(void* handle, int msg, uintptr_t arg1, uintptr_t arg2)
	{
		const HWND hwnd = reinterpret_cast<HWND>(handle);
		const WPARAM wParam = arg1;
		const LPARAM lParam = arg2;

		switch (msg)
		{
		case WM_INPUT:
			Mouse::Process(msg, lParam);
			Keyboard::Process(msg, lParam);
			break;

		case WM_MOUSEMOVE:
			Mouse::Process(msg, lParam);
			break;

		case WM_CHAR:
			Keyboard::Process(msg, wParam);
			break;

		case WM_MOVE:
			Position = vec2(static_cast<int16_t>(LOWORD(lParam)), static_cast<int16_t>(HIWORD(lParam)));
			break;

		case WM_SIZE:
			IsMinimized = wParam == SIZE_MINIMIZED;
			if (IsMinimized)
				break;

			Size = vec2(LOWORD(lParam), HIWORD(lParam));
			break;

		case WM_GETMINMAXINFO:
			reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = { static_cast<LONG>(Desc.MinWidth),
				static_cast<LONG>(Desc.MinHeight) };
			return 0;

		case WM_DROPFILES:
			if (OnDrop)
				OnDrop(TakeFiles(reinterpret_cast<HDROP>(wParam)));
			return 0;

		case WM_CLOSE:
			Close();
			return 0;

		case WM_ENDSESSION:
			if (wParam && OnEnd)
				OnEnd();
			return 0;
		}
		// Windows shows its own cursor again over an answer of zero.
		if (Intercept(hwnd, msg, wParam, lParam))
			return msg == WM_SETCURSOR;
		return DefWindowProcW(hwnd, msg, wParam, lParam);
	}

	// What a hooked window's owner asks with each message: whether it stays with the engine.
	bool Window::Intercept(void* handle, int msg, uintptr_t arg1, uintptr_t arg2)
	{
		if (msg == WM_KILLFOCUS)
			Input::Release();

		const WindowFilter filter = Filter;
		return filter && filter(handle, msg, arg1, arg2);
	}

	// Takes what the system has sent. False once the window is closed.
	bool Window::Frame()
	{
		const HWND hwnd = reinterpret_cast<HWND>(Handle);

		MSG msg = { 0 };
		while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
		Mouse::Follow();

		if (!IsHidden && AppliedCapture != IsCapture)
		{
			SetWindowDisplayAffinity(hwnd, IsCapture ? WDA_NONE : WDA_EXCLUDEFROMCAPTURE);
			AppliedCapture = IsCapture;
		}
		return Open;
	}

	void Window::Restore()
	{
		if (IsHidden)
			return;

		const HWND hwnd = reinterpret_cast<HWND>(Handle);
		if (IsIconic(hwnd))
			ShowWindow(hwnd, SW_RESTORE);
		if (IsBehind())
			SetForegroundWindow(hwnd);
	}

	void Window::BorderlessFullscreen()
	{
		const HWND hwnd = reinterpret_cast<HWND>(Window::Handle);
		MONITORINFO monitor = { sizeof(monitor) };
		GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor);
		const RECT& screen = monitor.rcMonitor;
		Size = vec2(screen.right - screen.left, screen.bottom - screen.top);

		SetStyle(WS_POPUP | WS_VISIBLE);
		SetWindowPos(hwnd, nullptr, screen.left, screen.top, static_cast<int>(Size.x), static_cast<int>(Size.y),
			SWP_NOZORDER | SWP_FRAMECHANGED);
	}

	int Window::GetStyle()
	{
		const HWND hwnd = reinterpret_cast<HWND>(Window::Handle);
		return GetWindowLongPtr(hwnd, GWL_STYLE);
	}

	void Window::SetStyle(int value)
	{
		const HWND hwnd = reinterpret_cast<HWND>(Window::Handle);
		SetWindowLongPtr(hwnd, GWL_STYLE, value);
	}

	void Window::SetTitle(const std::string& title)
	{
		if (title == Desc.Title)
			return;

		Desc.Title = title;
		SetWindowTextW(reinterpret_cast<HWND>(Handle), Unicode::Widen(title).c_str());
	}

	void Window::SetDarkMode(bool state)
	{
		const HWND hwnd = reinterpret_cast<HWND>(Window::Handle);
		const BOOL dark = state;
		const COLORREF caption = state ? DarkCaption : DWMWA_COLOR_DEFAULT;

		// Before Windows 10 20H1 the attribute had another number.
		if (FAILED(DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark))))
			DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE - 1, &dark, sizeof(dark));
		DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
	}

	// Of the monitor the window is on, or the main one while there is no window.
	float Window::GetDisplayScale()
	{
		if (IsHidden)
			return 1.0f;

		const HWND hwnd = reinterpret_cast<HWND>(Handle);
		return static_cast<float>(hwnd ? GetDpiForWindow(hwnd) : GetDpiForSystem()) / 96.0f;
	}

	WindowDesc Window::GetPlacement()
	{
		WindowDesc desc = Desc;
		WINDOWPLACEMENT place = { 0 };

		place.length = sizeof(place);
		if (GetWindowPlacement(reinterpret_cast<HWND>(Handle), &place))
		{
			desc.Width = place.rcNormalPosition.right - place.rcNormalPosition.left;
			desc.Height = place.rcNormalPosition.bottom - place.rcNormalPosition.top;
			desc.Maximized = place.showCmd == SW_SHOWMAXIMIZED || place.flags & WPF_RESTORETOMAXIMIZED;
		}
		return desc;
	}

	// Another program has the keyboard. Panels torn off into windows of their own still count as this one.
	bool Window::IsBehind()
	{
		const HWND front = GetForegroundWindow();
		if (IsHidden || !front)
			return false;

		DWORD process = 0;
		GetWindowThreadProcessId(front, &process);
		return process != GetCurrentProcessId();
	}

	bool Window::IsCursorVisible()
	{
		CURSORINFO cursor = { 0 };
		cursor.cbSize = sizeof(CURSORINFO);
		GetCursorInfo(&cursor);
		return cursor.flags & CURSOR_SHOWING;
	}
}
