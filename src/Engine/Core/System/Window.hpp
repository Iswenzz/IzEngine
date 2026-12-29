#pragma once
#include "Engine/Core/Common.hpp"

namespace IzEngine
{
	struct WindowDesc
	{
		std::string Title = "IzEngine";
		uint32_t Width = 1920;
		uint32_t Height = 1080;
		uint32_t MinWidth = 0;
		uint32_t MinHeight = 0;
		bool Maximized = false;
		bool Dark = true;
		bool Hidden = false; // Never on screen, as for tests and pictures.
		bool Fullscreen = false; // All over its screen, without a frame, and black until it is drawn on.
	};

	// Sees every message to the window first, and answers true for those the program gets nothing of.
	using WindowFilter = bool (*)(void* handle, int msg, uintptr_t arg1, uintptr_t arg2);

	// The window of the program: one it opens, or one that is there already, such as a game's.
	class API Window
	{
	public:
		static inline void* Handle = nullptr;
		static inline vec2 Position;
		static inline vec2 Size = { 1920, 1080 };

		static inline bool Open = false;
		static inline bool IsCapture = true;
		static inline bool IsHidden = false;
		static inline bool IsMinimized = false;
		static inline bool IsSwapped = false; // It is somebody else's.
		static inline std::optional<bool> AppliedCapture;

		static inline std::atomic<WindowFilter> Filter = nullptr;
		static inline std::function<bool()> OnClose; // Whether the window may close.
		static inline std::function<void(const std::vector<std::filesystem::path>& files)> OnDrop;
		static inline std::function<void()> OnEnd; // The system shuts down, and ends the program whatever it does.

		static bool Initialize(const WindowDesc& desc = {});
		static void Swap(void* handle);
		static void Shutdown();

		static intptr_t Update(void* handle, int msg, uintptr_t arg1, uintptr_t arg2);
		static bool Intercept(void* handle, int msg, uintptr_t arg1, uintptr_t arg2);
		static bool Frame();
		static void Close();
		static void Restore();
		static void BorderlessFullscreen();

		static int GetStyle();
		static void SetStyle(int value);
		static void SetTitle(const std::string& title);
		static void SetCapture(bool state);
		static void SetDarkMode(bool state);
		static float GetDisplayScale();
		static WindowDesc GetPlacement();
		static bool IsStyle(int value);
		static bool HasStyle(int value);
		static bool IsBehind();
		static bool IsCursorVisible();

	private:
		static inline WindowDesc Desc;

		static void Attach(void* handle);
	};
}
