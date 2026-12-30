#include "Browser.hpp"

#include "Engine/Core/System/Environment.hpp"
#include "Engine/Renderer/Renderer.hpp"

namespace IzEngine
{
	void Browser::Initialize(bool multithreaded)
	{
		IZ_ASSERT(!Active, "Browser already initialized.");

		CefMainArgs args(GetModuleHandle(nullptr));
		App = new BrowserApp();
		Multithreaded = multithreaded;

		int code = CefExecuteProcess(args, App, nullptr);
		if (code >= 0)
			return;

		const auto pathResources = Environment::Path(Directory::Bin);
		const auto pathLocales = Environment::Path(Directory::Bin);
		const auto pathCache = Environment::Path(Directory::App) / "Cache";
		const auto pathLog = Environment::Path(Directory::App) / "Logs" / "cef.log";
		const auto pathSubProcess = Environment::Path(Directory::Bin) / "CEF.exe";

		CefSettings settings;
		settings.log_severity = LOGSEVERITY_DISABLE;
		settings.multi_threaded_message_loop = Multithreaded;
		settings.windowless_rendering_enabled = true;
		settings.no_sandbox = true;
		CefString(&settings.resources_dir_path).FromWString(pathResources.wstring());
		CefString(&settings.locales_dir_path).FromWString(pathLocales.wstring());
		CefString(&settings.cache_path).FromWString(pathCache.wstring());
		CefString(&settings.root_cache_path).FromWString(pathCache.wstring());
		CefString(&settings.log_file).FromWString(pathLog.wstring());
		CefString(&settings.browser_subprocess_path).FromWString(pathSubProcess.wstring());

		if (!CefInitialize(args, settings, App, nullptr))
			return;

		Active = true;
	}

	void Browser::Shutdown()
	{
		if (!Active)
			return;

		for (auto& instance : Instances)
			Stop(instance);

		Instances.clear();
		CefShutdown();
		Active = false;
	}

	Ref<BrowserInstance> Browser::Add(const std::string& id, const std::string& url, const vec2& position,
		const vec2& size, const vec2& frameSize)
	{
		IZ_ASSERT(!Get(id), "Browser instance already exists");

		auto instance = CreateRef<BrowserInstance>();
		instance->ID = id;
		instance->URL = url;
		instance->FrameSize = frameSize;
		instance->Window->Instance = instance.get();
		instance->Window->Name = id;
		instance->Window->SetRect(position, size);

		Instances.push_back(instance);
		Start(instance);
		return instance;
	}

	void Browser::Remove(const std::string& id)
	{
		auto it = std::ranges::find_if(Instances, [&](const Ref<BrowserInstance>& i) { return i->ID == id; });
		if (it == Instances.end())
			return;

		Stop(*it);
		Instances.erase(it);
	}

	Ref<BrowserInstance> Browser::Get(const std::string& id)
	{
		auto it = std::ranges::find_if(Instances, [&](const Ref<BrowserInstance>& i) { return i->ID == id; });
		return it != Instances.end() ? *it : nullptr;
	}

	void Browser::Start(const Ref<BrowserInstance>& instance)
	{
		if (!Active || instance->Open)
			return;

		instance->Client = new BrowserClient(instance);

		CefBrowserSettings browserSettings;
		browserSettings.windowless_frame_rate = 120;
		browserSettings.background_color = CefColorSetARGB(255, 255, 255, 255);

		CefWindowInfo windowInfo;
		windowInfo.SetAsWindowless(nullptr);

		CefBrowserHost::CreateBrowser(windowInfo, instance->Client, instance->URL, browserSettings, nullptr, nullptr);

		if (Multithreaded)
		{
			auto start = std::chrono::steady_clock::now();
			while (!instance->Client->IsOpened())
			{
				auto elapsed = std::chrono::steady_clock::now() - start;
				if (elapsed > std::chrono::seconds(3))
					break;

				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
		}
		else
		{
			CefDoMessageLoopWork();
		}
		instance->Open = true;
	}

	void Browser::Stop(const Ref<BrowserInstance>& instance)
	{
		if (!Active || !instance->Open)
			return;

		{
			// Not left to CEF, whose thread may be the last to let go of the page.
			std::scoped_lock lock(instance->PixelsMutex);
			instance->Texture = nullptr;
			instance->Pixels.clear();
		}
		if (!instance->Browser)
		{
			if (instance->Client)
				instance->Client->RequestClose();

			instance->Client = nullptr;
			instance->Open = false;
			return;
		}
		instance->Browser->GetHost()->CloseBrowser(true);
		instance->Browser = nullptr;

		if (Multithreaded)
		{
			auto start = std::chrono::steady_clock::now();
			while (!instance->Client->IsClosed())
			{
				auto elapsed = std::chrono::steady_clock::now() - start;
				if (elapsed > std::chrono::seconds(3))
					break;

				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
		}
		else
		{
			CefDoMessageLoopWork();
		}
		instance->Client = nullptr;
		instance->Open = false;
	}

	BrowserFrame::BrowserFrame()
	{
		SetFlags(ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
			| ImGuiWindowFlags_NoResize);
	}

	void BrowserFrame::OnRender()
	{
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 0, 0 });
		Begin();
		ImGui::PopStyleVar();

		PagePosition = ImGui::GetCursorScreenPos();
		PageSize = ImGui::GetContentRegionAvail();
		Hovered = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(PagePosition, PagePosition + PageSize, false);
		Focused = ImGui::IsWindowFocused();

		ImGui::GetWindowDrawList()->AddRectFilled(PagePosition, PagePosition + PageSize, IM_COL32_BLACK);

		if (Instance->Texture)
			ImGui::Image(reinterpret_cast<ImTextureID>(Instance->Texture->Native()), PageSize);

		End();
	}

	void Browser::Frame(const Ref<BrowserInstance>& instance)
	{
		if (!instance->Open || !instance->Show || !instance->Browser)
			return;

		instance->Window->OnRender();

		auto host = instance->Browser->GetHost();
		const vec2 position = instance->Window->PagePosition;
		const vec2 size = instance->Window->PageSize;

		if (size.x <= 0.0f || size.y <= 0.0f)
			return;

		uint32_t modifiers = 0;
		if (Input::IsDown(Key_Ctrl) || Input::IsDown(Key_RightCtrl))
			modifiers |= EVENTFLAG_CONTROL_DOWN;
		if (Input::IsDown(Key_Shift) || Input::IsDown(Key_RightShift))
			modifiers |= EVENTFLAG_SHIFT_DOWN;
		if (Input::IsDown(Key_Alt) || Input::IsDown(Key_RightAlt))
			modifiers |= EVENTFLAG_ALT_DOWN;

		// CEF takes a move for a hover unless the held buttons are among its flags.
		if (instance->LeftDown)
			modifiers |= EVENTFLAG_LEFT_MOUSE_BUTTON;
		if (instance->RightDown)
			modifiers |= EVENTFLAG_RIGHT_MOUSE_BUTTON;

		const vec2 relative = Mouse::Position - position;
		const bool hovered = instance->Window->Hovered;

		CefMouseEvent mouseEvent;
		mouseEvent.x = static_cast<int>(relative.x / size.x * instance->FrameSize.x);
		mouseEvent.y = static_cast<int>(relative.y / size.y * instance->FrameSize.y);
		mouseEvent.modifiers = modifiers;

		// A drag keeps reaching the page outside its window, and so does the release that ends it.
		if (hovered || instance->LeftDown || instance->RightDown)
			host->SendMouseMoveEvent(mouseEvent, false);

		// One down per press, not one per frame the button is held.
		const auto button = [&](InputEnum id, cef_mouse_button_type_t type, bool& down)
		{
			if (hovered && Input::IsPressed(id))
			{
				host->SendMouseClickEvent(mouseEvent, type, false, 1);
				down = true;
			}
			if (down && !Input::IsDown(id))
			{
				host->SendMouseClickEvent(mouseEvent, type, true, 1);
				down = false;
			}
		};
		button(Button_Left, MBT_LEFT, instance->LeftDown);
		button(Button_Right, MBT_RIGHT, instance->RightDown);

		if (hovered && Mouse::ScrollDelta)
			host->SendMouseWheelEvent(mouseEvent, 0, static_cast<int>(Mouse::ScrollDelta * WHEEL_DELTA));

		if (!instance->Window->Focused)
			return;

		for (const auto& info : Input::Inputs)
		{
			const InputEnum id = info.ID;
			if (!info.IsRegistered())
				continue;
			if (id == Button_Left || id == Button_Right || id == Button_Middle)
				continue;
			if (!Input::IsDown(id) && !Input::IsUp(id))
				continue;

			CefKeyEvent keyEvent;
			keyEvent.modifiers = modifiers;
			keyEvent.windows_key_code = info.OS;
			keyEvent.native_key_code = info.OS;

			if (Input::IsPressed(id))
			{
				keyEvent.type = KEYEVENT_RAWKEYDOWN;
				host->SendKeyEvent(keyEvent);
			}
			if (Input::IsUp(id))
			{
				keyEvent.type = KEYEVENT_KEYUP;
				host->SendKeyEvent(keyEvent);
			}
		}
		if (Keyboard::Char)
		{
			CefKeyEvent charEvent;
			charEvent.type = KEYEVENT_CHAR;
			charEvent.modifiers = modifiers;
			charEvent.windows_key_code = Keyboard::Char;
			charEvent.character = Keyboard::Char;
			host->SendKeyEvent(charEvent);
		}
	}

	void Browser::Frame()
	{
		if (!Multithreaded)
			CefDoMessageLoopWork();

		for (auto& instance : Instances)
		{
			Upload(instance);
			Frame(instance);
		}
	}

	void Browser::Upload(const Ref<BrowserInstance>& instance)
	{
		RHI::Device* device = Renderer::Device();
		std::scoped_lock lock(instance->PixelsMutex);

		if (!device || !instance->Open || instance->Pixels.empty())
			return;

		const uint32_t width = instance->PageWidth;
		const auto height = static_cast<uint32_t>(instance->Pixels.size() / width);
		const uint32_t pitch = width * 4;

		if (!instance->Texture || !instance->Texture->IsAlive() || instance->Texture->Desc.Width != width
			|| instance->Texture->Desc.Height != height)
		{
			const RHI::TextureData data = { instance->Pixels.data(), pitch, pitch * height };
			instance->Texture = device->CreateTexture(
				{ .Name = "Browser " + instance->ID, .Format = RHI::Format::BGRA8, .Width = width, .Height = height },
				{ &data, 1 });
		}
		else if (instance->DirtyTo > instance->DirtyFrom)
		{
			const RHI::Rect rows = { 0, instance->DirtyFrom, static_cast<int>(width),
				instance->DirtyTo - instance->DirtyFrom };
			const RHI::TextureData data = { &instance->Pixels[static_cast<size_t>(rows.Y) * width], pitch,
				pitch * static_cast<uint32_t>(rows.Height) };
			device->UpdateTexture(*instance->Texture, 0, 0, data, &rows);
		}
		instance->DirtyFrom = static_cast<int>(height);
		instance->DirtyTo = 0;
	}

	void Browser::SetURL(const Ref<BrowserInstance>& instance, const std::string& url)
	{
		instance->URL = url;

		if (!instance->Browser)
			return;

		if (const auto frame = instance->Browser->GetMainFrame())
			frame->LoadURL(url);
	}

	void BrowserApp::OnBeforeCommandLineProcessing(const CefString& processType, CefRefPtr<CefCommandLine> commandLine)
	{
		if (processType.empty())
		{
			commandLine->AppendSwitchWithValue("autoplay-policy", "no-user-gesture-required");
			commandLine->AppendSwitch("try-supported-channel-layouts");

			// Past the limit Chromium ends the whole application rather than its own processes.
			commandLine->AppendSwitch("disable-gpu-process-crash-limit");
		}
	}

	CefRefPtr<CefBrowserProcessHandler> BrowserApp::GetBrowserProcessHandler()
	{
		return this;
	}

	// Without the limit, a GPU process that cannot start is launched again some 70 times a second.
	void BrowserApp::OnBeforeChildProcessLaunch(CefRefPtr<CefCommandLine> commandLine)
	{
		if (commandLine->GetSwitchValue("type") != "gpu-process")
			return;

		if (std::chrono::steady_clock::now() - GPULaunch < std::chrono::seconds(2))
			std::this_thread::sleep_for(std::chrono::seconds(1));
		GPULaunch = std::chrono::steady_clock::now();
	}

	CefRefPtr<CefRenderHandler> BrowserClient::GetRenderHandler()
	{
		return this;
	}
	CefRefPtr<CefLifeSpanHandler> BrowserClient::GetLifeSpanHandler()
	{
		return this;
	}
	CefRefPtr<CefContextMenuHandler> BrowserClient::GetContextMenuHandler()
	{
		return this;
	}

	// An offscreen browser has no window to hang a menu off, so CEF would open a real one.
	void BrowserClient::OnBeforeContextMenu(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
		CefRefPtr<CefContextMenuParams> params, CefRefPtr<CefMenuModel> model)
	{
		model->Clear();
	}

	// A popup would come up as a separate top-level window, so it is kept in the page.
	bool BrowserClient::OnBeforePopup(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int popupId,
		const CefString& targetUrl, const CefString& targetFrameName, WindowOpenDisposition targetDisposition,
		bool userGesture, const CefPopupFeatures& popupFeatures, CefWindowInfo& windowInfo,
		CefRefPtr<CefClient>& client, CefBrowserSettings& settings, CefRefPtr<CefDictionaryValue>& extraInfo,
		bool* noJavascriptAccess)
	{
		if (frame && !targetUrl.empty())
			frame->LoadURL(targetUrl);
		return true;
	}

	void BrowserClient::GetViewRect(CefRefPtr<CefBrowser> browser, CefRect& rect)
	{
		rect = CefRect(0, 0, Instance->FrameSize.x, Instance->FrameSize.y);
	}

	// On a thread of CEF. The page is opaque whatever its alpha says.
	void BrowserClient::OnPaint(CefRefPtr<CefBrowser> browser, PaintElementType type, const RectList& dirtyRects,
		const void* buffer, int width, int height)
	{
		// A popup such as an open <select> paints in its own coordinates, and would land in the corner.
		if (type != PET_VIEW || !buffer || width <= 0 || height <= 0)
			return;

		std::scoped_lock lock(Instance->PixelsMutex);
		RectList painted = dirtyRects;
		const size_t size = static_cast<size_t>(width) * height;

		if (Instance->Pixels.size() != size || Instance->PageWidth != static_cast<uint32_t>(width))
		{
			Instance->Pixels.resize(size);
			Instance->PageWidth = width;
			painted = { CefRect(0, 0, width, height) };
		}
		const auto* source = static_cast<const uint32_t*>(buffer);
		for (const CefRect& rect : painted)
		{
			for (int y = rect.y; y < rect.y + rect.height; y++)
			{
				for (int x = rect.x; x < rect.x + rect.width; x++)
				{
					const size_t at = static_cast<size_t>(y) * width + x;
					Instance->Pixels[at] = source[at] | 0xFF000000;
				}
			}
			Instance->DirtyFrom = std::min(Instance->DirtyFrom, rect.y);
			Instance->DirtyTo = std::max(Instance->DirtyTo, rect.y + rect.height);
		}
	}

	void BrowserClient::OnAfterCreated(CefRefPtr<CefBrowser> browser)
	{
		std::scoped_lock lock(CreateMutex);

		if (CloseRequested)
		{
			browser->GetHost()->CloseBrowser(true);
			return;
		}
		Created = browser;
		Instance->Browser = browser;
		Opened.store(true);
		Closed.store(false);
	}

	// CefShutdown hangs or crashes with a browser still open. Stop may give up before CEF finished creating
	// one, so whichever of the two comes second closes it.
	void BrowserClient::RequestClose()
	{
		std::scoped_lock lock(CreateMutex);

		CloseRequested = true;
		if (Created)
			Created->GetHost()->CloseBrowser(true);
	}

	void BrowserClient::OnBeforeClose(CefRefPtr<CefBrowser> browser)
	{
		// CEF wants every reference to the browser gone by now.
		{
			std::scoped_lock lock(CreateMutex);
			Created = nullptr;
		}
		Opened.store(false);
		Closed.store(true);
	}

	bool BrowserClient::IsOpened()
	{
		return Opened.load();
	}

	bool BrowserClient::IsClosed()
	{
		return Closed.load();
	}
}
