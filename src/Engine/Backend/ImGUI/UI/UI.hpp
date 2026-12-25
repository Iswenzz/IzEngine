#pragma once
#include "Engine/Backend/ImGUI/Base.hpp"
#include "Engine/Backend/ImGUI/Components/Frame.hpp"

#include "Engine/Core/Input/Bind.hpp"
#include "Engine/Core/Input/Keyboard.hpp"
#include "Engine/Core/Input/Mouse.hpp"
#include "Engine/Renderer/Drawing/Draw2D.hpp"

namespace IzEngine
{
	class API UI
	{
	public:
		static inline std::unordered_map<std::string, Ref<Frame>> Frames;
		static inline nlohmann::json Serialized;
		static inline bool PersistLayout = true;
		// Over a game, where a key opens and closes it. Without, the interface is the program and always open.
		static inline bool Overlay = true;
		// Windows dock into each other and leave the main one, where ImGui was built with docking.
		static inline bool Docking = false;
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

		static void Initialize();
		static void UpdateContext();
		static void Setup();
		static void Save();
		static void Shutdown();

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
		static Ref<Frame> GetWindow(const std::string& name);
		static bool* GetWindowState(const std::string& name);

		template <class T = Frame>
		static void Add()
		{
			auto frame = CreateRef<T>();

			// A layout saved by another version must not stop the game; a half applied one is reset to the defaults.
			if (Serialized.contains(frame->Name))
			{
				try
				{
					frame->Deserialize(Serialized[frame->Name]);
				}
				catch (const std::exception& e)
				{
					Log::WriteLine(Channel::Warning, "Discarding the saved layout of {}: {}", frame->Name, e.what());
					frame = CreateRef<T>();
				}
			}
			frame->Initialize();

			Frames[frame->Name] = frame;
		}

	private:
		static inline void* Data = nullptr;
		static inline ImGuiContext* Context = nullptr;
		static inline ImPlotContext* PlotContext = nullptr;
		static inline float Scale = 1.0f;

		static void LoadOverlay();
		static void LoadFonts();
		static void Welcome();
		static void Toggle();

		static void* Allocator(size_t size, void* data);
		static void Free(void* ptr, void* data);

		static void MarkdownLink(ImGui::MarkdownLinkCallbackData data);
		static ImGui::MarkdownImageData MarkdownImage(ImGui::MarkdownLinkCallbackData data);
		static void MarkdownFormat(const ImGui::MarkdownFormatInfo& info, bool start);
	};
}
