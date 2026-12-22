#include "UI.hpp"

#include "Memory.hpp"
#include "Themes.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

#include "Engine/Core/IO/VFS.hpp"
#include "Engine/Core/System/Environment.hpp"
#include "Engine/Core/System/System.hpp"
#include "Engine/Core/System/Window.hpp"

namespace IzEngine
{
	// Only keys nothing else uses: a mouse button, a letter or Space as the menu key toggled the menu on every click or keystroke,
	// the one meant to rebind it included
	static bool IsMenuKey(InputEnum key)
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

		Screen = VirtualScreen(Window::Size);
		Size = Screen.VirtualToReal.y * Scale;

		Context = ImGui::CreateContext();
		PlotContext = ImPlot::CreateContext();
		UpdateContext();

		if (PersistLayout)
			Environment::Load(Serialized, "ui.json");

		KeyOpen = Bind(Key_F10);
		if (Serialized.contains("KeyOpen"))
			KeyOpen = Serialized["KeyOpen"];
		if (!IsMenuKey(KeyOpen.Input))
			KeyOpen = Bind(Key_F10);

		Add<UC::Themes>();
		Add<UC::Memory>();

		Setup();

		Active = true;

		// An app with the menu key off has no menu to announce, so it pushes no welcome at all.
		static bool welcomed = false;
		if (!welcomed && MenuKeyEnabled)
		{
			welcomed = true;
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

		static auto openSans = VFS::GetFile("Fonts/OpenSans-Regular.ttf");
		static auto faRegular = VFS::GetFile("Fonts/fa-regular-400.ttf");
		static auto faSolid = VFS::GetFile("Fonts/fa-solid-900.ttf");
		static auto faBrands = VFS::GetFile("Fonts/fa-brands-400.ttf");

		ImGui::GetStyle().FontScaleMain = Size / 2;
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

	void UI::Save()
	{
		for (const auto& [_, frame] : Frames)
			frame->Serialize(Serialized[frame->Name]);

		Serialized["KeyOpen"] = KeyOpen;
		if (PersistLayout)
			Environment::Save(Serialized, "ui.json");
	}

	void UI::Shutdown()
	{
		IZ_ASSERT(Active, "UI already shutdown.");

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
		{
			std::scoped_lock lock(InputMutex);
			ImGui::NewFrame();
		}
		ImGui::ComputeRainbow();
		Notifications::Render();

		if (Modal)
		{
			Open = true;
		}
		else
		{
			if (Input::IsPressed(Key_Escape))
				Open = false;

			// A key bound in the settings that the menu cannot use goes back to F10 at once
			if (!IsMenuKey(KeyOpen.Input))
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

	void UI::Resize(const vec2& size)
	{
		Screen = VirtualScreen(size);
		Size = Screen.VirtualToReal.y * Scale;

		if (Active)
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
