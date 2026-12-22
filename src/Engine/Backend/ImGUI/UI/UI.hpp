#pragma once
#include "Engine/Backend/ImGUI/Base.hpp"
#include "Engine/Backend/ImGUI/Components/Frame.hpp"

#include "Engine/Core/Input/Bind.hpp"
#include "Engine/Core/Input/Keyboard.hpp"
#include "Engine/Core/Input/Mouse.hpp"

namespace IzEngine
{
	class API UI
	{
	public:
		static inline std::unordered_map<std::string, Ref<Frame>> Frames;
		static inline nlohmann::json Serialized;
		static inline bool PersistLayout = true;
		static inline Bind KeyOpen;
		static inline bool MenuKeyEnabled = true;

		// ImGui's input queue: filled by the thread of the window, read by the one that renders. Recursive, since
		// ImGui's handler can send the window another message.
		static inline std::recursive_mutex InputMutex;

		static inline Frame* Modal = nullptr;
		static inline bool Active = false;
		static inline bool Open = false;
		static inline bool DesignMode = false;
		static inline VirtualScreen Screen;
		static inline float Size = 1.0f;

		// The engine's own few strings, by key and English text. An app with translated text answers with its own.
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
		static void Resize(const vec2& size);
		static void Dispatch(Event& event);

		static std::string Text(const std::string& key, const std::string& english);

		static void OpenMenu();
		static void OpenWindow(const std::string& name);
		static Ref<Frame> GetWindow(const std::string& name);
		static bool* GetWindowState(const std::string& name);

		template <class T = Frame>
		static void Add()
		{
			auto frame = CreateRef<T>();

			// A layout saved by another version must not stop the game from starting; a half applied
			// one is thrown away for the defaults.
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

		static void* Allocator(size_t size, void* data);
		static void Free(void* ptr, void* data);

		static void MarkdownLink(ImGui::MarkdownLinkCallbackData data);
		static ImGui::MarkdownImageData MarkdownImage(ImGui::MarkdownLinkCallbackData data);
		static void MarkdownFormat(const ImGui::MarkdownFormatInfo& info, bool start);
	};
}
