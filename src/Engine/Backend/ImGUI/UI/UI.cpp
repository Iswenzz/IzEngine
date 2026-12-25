#include "UI.hpp"

#include "Memory.hpp"
#include "Theme.hpp"
#include "Themes.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

#include "Engine/Core/IO/VFS.hpp"
#include "Engine/Core/System/Environment.hpp"
#include "Engine/Core/System/System.hpp"
#include "Engine/Core/System/Window.hpp"

namespace IzEngine
{
	constexpr float MinHUDScale = 0.5f;
	constexpr float MaxHUDScale = 2.0f;
	constexpr float MaxSafeArea = 0.15f;

	// Only keys nothing else uses: a mouse button, a letter or Space would toggle the menu on every click
	// or keystroke.
	static bool CanOpenMenu(InputEnum key)
	{
		switch (key)
		{
		case Key_F1: case Key_F2: case Key_F3: case Key_F4: case Key_F5: case Key_F6:
		case Key_F7: case Key_F8: case Key_F9: case Key_F10: case Key_F11: case Key_F12:
		case Key_Insert: case Key_Delete: case Key_Home: case Key_End: case Key_PageUp: case Key_PageDown:
		case Key_ScrollLock: case Key_Pause:
			return true;
		default:
			return false;
		}
	}

	void UI::Initialize()
	{
		IZ_ASSERT(!Active, "UI already initialized.");
		IZ_ASSERT(Window::Handle, "Window is not initialized.");

		Resize(Window::Size);

		Context = ImGui::CreateContext();
		PlotContext = ImPlot::CreateContext();
		UpdateContext();

		if (PersistLayout)
			Environment::Load(Serialized, "ui.json");
		if (Overlay)
			LoadOverlay();

		Setup();

		Active = true;
		Open = !Overlay;
		Window::Filter = &UI::Process;

		if (Overlay && MenuKeyEnabled)
			Welcome();
	}

	// The menu's key, the HUD's size and the windows every overlay has.
	void UI::LoadOverlay()
	{
		KeyOpen = Bind(Key_F10);
		if (Serialized.contains("KeyOpen"))
			KeyOpen = Serialized["KeyOpen"];
		if (!CanOpenMenu(KeyOpen.Input))
			KeyOpen = Bind(Key_F10);
		if (Serialized.contains("HUD") && Serialized["HUD"].is_object())
		{
			const nlohmann::json& hud = Serialized["HUD"];
			Draw2D::Screen.Scale = std::clamp(hud.value("Scale", 1.0f), MinHUDScale, MaxHUDScale);
			Draw2D::Screen.SafeArea = std::clamp(hud.value("SafeArea", 0.0f), 0.0f, MaxSafeArea);
		}
		Add<UC::Themes>();
		Add<UC::Memory>();
	}

	void UI::Welcome()
	{
		static bool welcomed = false;
		if (std::exchange(welcomed, true))
			return;

		constexpr auto english = "{} — Press {} to open the menu";
		const std::string_view name = APPLICATION_NAME;
		const char* bound = Input::GetName(KeyOpen.Input);
		const std::string_view key = bound ? bound : "";
		std::string message;

		try
		{
			message = std::vformat(Text("engine.welcome", english), std::make_format_args(name, key));
		}
		catch (const std::format_error&)
		{
			message = std::vformat(english, std::make_format_args(name, key));
		}
		Notifications::Push(message, NotificationLevel::Info, 6.0f, 2.0f);
	}

	void UI::UpdateContext()
	{
		ImGui::SetAllocatorFunctions(Allocator, Free, &Data);
		ImGui::SetCurrentContext(Context);
		ImPlot::SetImGuiContext(Context);
		ImPlot::SetCurrentContext(PlotContext);
	}

	void UI::Setup()
	{
		ImGuiIO& io = ImGui::GetIO();
		io.IniFilename = nullptr;
		io.ConfigWindowsMoveFromTitleBarOnly = true;
#ifdef IMGUI_HAS_DOCK
		if (Docking)
		{
			io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
			io.ConfigViewportsNoTaskBarIcon = true;

			if (!Window::IsHidden)
				io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
		}
#endif
		if (Overlay)
		{
			LoadFonts();
			ImGui::GetStyle().FontScaleMain = Size / 2;
		}
		else
		{
			Theme::LoadFonts();
			Theme::Apply(Window::GetDisplayScale());
		}
		ImGui::MarkConfig.linkIcon = ICON_FA_LINK;
		ImGui::MarkConfig.linkCallback = MarkdownLink;
		ImGui::MarkConfig.imageCallback = MarkdownImage;
		ImGui::MarkConfig.formatCallback = MarkdownFormat;
		ImGui::MarkConfig.tooltipCallback = nullptr;
		ImGui::MarkConfig.headingFormats[0] = { ImGui::H1, true };
		ImGui::MarkConfig.headingFormats[1] = { ImGui::H2, true };
		ImGui::MarkConfig.headingFormats[2] = { ImGui::H3, false };
		ImGui::MarkConfig.userData = nullptr;
	}

	void UI::LoadFonts()
	{
		ImGuiIO& io = ImGui::GetIO();
		static auto openSans = VFS::GetFile("Fonts/OpenSans-Regular.ttf");
		static auto faRegular = VFS::GetFile("Fonts/fa-regular-400.ttf");
		static auto faSolid = VFS::GetFile("Fonts/fa-solid-900.ttf");
		static auto faBrands = VFS::GetFile("Fonts/fa-brands-400.ttf");

		const float fontSize = 16;
		const float iconSize = fontSize * 0.8;

		static ImFontConfig config;
		config.FontDataOwnedByAtlas = false;

		static ImFontConfig iconConfig;
		iconConfig.MergeMode = true;
		iconConfig.GlyphMinAdvanceX = iconSize;
		iconConfig.FontDataOwnedByAtlas = false;

		const auto addFont = [&](File& file, float size, ImFontConfig* cfg) -> ImFont*
		{
			if (file.Data.empty())
			{
				Log::WriteLine(Channel::Error, "Missing font resource: {}", file.Path.string());
				return nullptr;
			}
			return io.Fonts->AddFontFromMemoryTTF(file.Data.data(), static_cast<int>(file.Data.size()), size, cfg);
		};

		io.Fonts->Clear();
		addFont(openSans, 0, &config);
		addFont(faRegular, iconSize, &iconConfig);
		addFont(faSolid, iconSize, &iconConfig);
		addFont(faBrands, iconSize, &iconConfig);

		if (!io.Fonts->Fonts.empty())
		{
			ImGui::H1 = addFont(openSans, fontSize * 4, &config);
			ImGui::H2 = addFont(openSans, fontSize * 3, &config);
			ImGui::H3 = addFont(openSans, fontSize * 2, &config);
		}
		if (io.Fonts->Fonts.empty())
			io.Fonts->AddFontDefault();
	}

	void UI::Save()
	{
		for (const auto& [_, frame] : Frames)
			frame->Serialize(Serialized[frame->Name]);

		if (Overlay)
		{
			Serialized["KeyOpen"] = KeyOpen;
			Serialized["HUD"] = { { "Scale", Draw2D::Screen.Scale }, { "SafeArea", Draw2D::Screen.SafeArea } };
		}
		if (PersistLayout)
			Environment::Save(Serialized, "ui.json");
	}

	void UI::Shutdown()
	{
		IZ_ASSERT(Active, "UI already shutdown.");

		Window::Filter = nullptr;
		Save();

		for (const auto& [_, frame] : Frames)
			frame->Release();

		Frames.clear();

		UpdateContext();
		ImGui::DestroyContext(Context);
		ImPlot::DestroyContext(PlotContext);
		Context = nullptr;
		PlotContext = nullptr;

		// Their times are on the clock of the context that just went.
		Notifications::Clear();

		Modal = nullptr;
		Open = false;
		Active = false;
	}

	double UI::Time()
	{
		return GImGui->Time;
	}

	float UI::DeltaTime()
	{
		return ImGui::GetIO().DeltaTime;
	}

	int UI::DeltaTimeMS()
	{
		return ImGui::GetIO().DeltaTime * 1000;
	}

	void* UI::Allocator(size_t size, void* data)
	{
		return malloc(size);
	}

	void UI::Free(void* ptr, void* data)
	{
		free(ptr);
	}

	void UI::Begin()
	{
		if (Screen.Size != Window::Size)
			Resize(Window::Size);
		if (Window::IsHidden)
			ImGui::GetIO().DisplaySize = Window::Size;

		{
			std::scoped_lock lock(InputMutex);
			ImGui::NewFrame();
		}
		ImGui::ComputeRainbow();
		Notifications::Render();

		if (Overlay)
			Toggle();
	}

	// Opens and closes the interface over a game, which gets a cursor of its own.
	void UI::Toggle()
	{
		if (Modal)
		{
			Open = true;
		}
		else
		{
			if (Input::IsPressed(Key_Escape))
				Open = false;

			if (!CanOpenMenu(KeyOpen.Input))
				KeyOpen = Bind(Key_F10);
			if (MenuKeyEnabled && KeyOpen.IsPressed())
				Open = !Open;
		}
		ImGui::GetIO().MousePos = Mouse::Position;
		ImGui::GetIO().MouseDrawCursor = UI::Open;
	}

	void UI::End()
	{
		ImGui::Render();
	}

	// The windows that were torn off the main one.
	void UI::DrawViewports()
	{
#ifdef IMGUI_HAS_VIEWPORT
		if (!(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable))
			return;

		ImGui::UpdatePlatformWindows();
		ImGui::RenderPlatformWindowsDefault();
#endif
	}

	void UI::Resize(const vec2& size)
	{
		Screen.Size = size;
		Draw2D::Screen.Size = size;
		Size = Screen.PixelsPerUnit() * Scale;

		if (Active && Overlay)
		{
			Open = Modal != nullptr;
			ImGui::GetStyle().FontScaleMain = Size / 2;
		}
	}

	void UI::Dispatch(Event& event)
	{
		if (Modal)
		{
			Modal->OnEvent(event);
			return;
		}
		for (const auto& [_, frame] : Frames)
			frame->OnEvent(event);
	}

	std::string UI::Text(const std::string& key, const std::string& english)
	{
		return Translator ? Translator(key, english) : english;
	}

	void UI::HUDMenu()
	{
		if (!ImGui::BeginSection(Text("engine.hud", "HUD")))
			return;

		ImGui::Property(Text("engine.hud.edit", "Move Elements"));
		ImGui::Switch("##edit", &DesignMode);
		ImGui::Property(Text("engine.hud.scale", "Scale"));
		ImGui::SliderFloat("##scale", &Draw2D::Screen.Scale, MinHUDScale, MaxHUDScale, "%.2f",
			ImGuiSliderFlags_AlwaysClamp);
		ImGui::Property(Text("engine.hud.safearea", "Safe Area"));
		ImGui::SliderFloat("##safearea", &Draw2D::Screen.SafeArea, 0.0f, MaxSafeArea, "%.2f",
			ImGuiSliderFlags_AlwaysClamp);
		ImGui::EndSection();
	}

	// Whether this key is the menu's, which the program then sees nothing of.
	bool UI::IsMenuKey(InputEnum key)
	{
		return Overlay && MenuKeyEnabled && key != Input_None && key == KeyOpen.Input;
	}

	void UI::OpenMenu()
	{
		Open = true;
	}

	void UI::OpenWindow(const std::string& name)
	{
		if (const auto frame = GetWindow(name))
			frame->Open = true;
	}

	Ref<Frame> UI::GetWindow(const std::string& name)
	{
		const auto it = Frames.find(name);
		return it != Frames.end() ? it->second : nullptr;
	}

	bool* UI::GetWindowState(const std::string& name)
	{
		const auto frame = GetWindow(name);
		return frame ? &frame->Open : nullptr;
	}

	void UI::MarkdownLink(ImGui::MarkdownLinkCallbackData data)
	{
		std::string url(data.link, data.linkLength);
		if (!data.isImage)
			System::Shell(url);
	}

	ImGui::MarkdownImageData UI::MarkdownImage(ImGui::MarkdownLinkCallbackData data)
	{
		ImTextureRef image = ImGui::GetIO().Fonts->TexID;
		ImGui::MarkdownImageData imageData;

		imageData.isValid = true;
		imageData.useLinkCallback = false;
		imageData.user_texture_id = image.GetTexID();
		imageData.size = { 40.0f, 20.0f };

		const auto contentSize = ImGui::GetContentRegionAvail();
		if (imageData.size.x > contentSize.x)
		{
			const float ratio = imageData.size.y / imageData.size.x;
			imageData.size.x = contentSize.x;
			imageData.size.y = contentSize.x * ratio;
		}
		return imageData;
	}

	void UI::MarkdownFormat(const ImGui::MarkdownFormatInfo& info, bool start)
	{
		ImGui::defaultMarkdownFormatCallback(info, start);

		switch (info.type)
		{
		case ImGui::MarkdownFormatType::LINK:
			start ? ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive])
				  : ImGui::PopStyleColor();
			break;
		}
	}
}
