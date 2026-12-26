#pragma once
#include "UIDesc.hpp"

#include "Engine/Backend/ImGUI/Base.hpp"
#include "Engine/Backend/ImGUI/Components/Frame.hpp"

#include "Engine/Core/Input/Bind.hpp"
#include "Engine/Core/Input/Keyboard.hpp"
#include "Engine/Core/Input/Mouse.hpp"
#include "Engine/Plugins/Registry.hpp"
#include "Engine/Renderer/Drawing/Draw2D.hpp"

namespace IzEngine
{
	class API UI
	{
	public:
		// Of the windows no plugin has added.
		static constexpr const char* Owner = "Interface";

		static inline UIDesc Desc;
		static inline nlohmann::json Serialized;
		static inline Bind KeyOpen;
		static inline bool MenuKeyEnabled = true;

		// Filled by the window's thread, read by the one that renders. Recursive, since ImGui's handler can send
		// the window another message.
		static inline std::recursive_mutex InputMutex;

		static inline Frame* Modal = nullptr;
		static inline bool Active = false;
		static inline bool Open = false;
		static inline bool DesignMode = false;
		static inline Canvas Screen;
		static inline float Size = 1.0f;

		// By key and English text. An app with translated text answers with its own.
		static inline std::function<std::string(const std::string& key, const std::string& english)> Translator;

		static void Initialize(const UIDesc& desc = {});
		static void UpdateContext();
		static void Setup();
		static void Save();
		static void Shutdown();
		static void Restart();

		static double Time();
		static float DeltaTime();
		static int DeltaTimeMS();

		static void Begin();
		static void End();
		static void DrawViewports();
		static void Resize(const vec2& size);
		static void Dispatch(Event& event);
		static bool Process(void* handle, int msg, uintptr_t arg1, uintptr_t arg2);

		static std::string Text(const std::string& key, const std::string& english);

		static void HUDMenu();
		static bool IsMenuKey(InputEnum key);
		static void OpenMenu();
		static void OpenWindow(const std::string& name);
		static Frame* GetWindow(const std::string& name);
		static bool* GetWindowState(const std::string& name);

		// With a plugin as its owner, a window goes when the plugin does.
		template <class T = Frame>
		static T* Add(const std::string& owner = Owner)
		{
			Scope<T> frame = CreateScope<T>();
			if (!Restore(*frame))
				frame = CreateScope<T>();
			frame->Initialize();

			T* added = frame.get();
			Registry::Add<Frame>(owner, std::move(frame));
			return added;
		}

	private:
		static inline void* Data = nullptr;
		static inline ImGuiContext* Context = nullptr;
		static inline ImPlotContext* PlotContext = nullptr;
		static inline float Scale = 1.0f;

		static void Attach();
		static void Detach();
		static void Follow();
		static bool Restore(Frame& frame);
		static void ForEach(const std::function<void(Frame&)>& action);
		static void LoadOverlay();
		static void Welcome();
		static void ScaleFont();
		static void Toggle();

		static void* Allocator(size_t size, void* data);
		static void Free(void* ptr, void* data);
	};
}
