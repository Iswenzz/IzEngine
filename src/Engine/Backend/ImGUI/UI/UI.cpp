#include "UI.hpp"

#include "Docking.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Core/System/Environment.hpp"
#include "Engine/Core/System/Window.hpp"

namespace IzEngine
{
	void UI::Initialize(const UIDesc& desc)
	{
		IZ_ASSERT(!Active, "UI already initialized.");
		IZ_ASSERT(Window::Handle, "Window is not initialized.");

		Desc = desc;
		Resize(Window::Size);

		Context = ImGui::CreateContext();
		PlotContext = ImPlot::CreateContext();
		UpdateContext();

		if (Desc.Persist)
			Environment::Load(Serialized, "ui.json");
		if (Desc.Overlay)
			LoadOverlay();

		Setup();
		Attach();

		Active = true;
		Open = !Desc.Overlay;
		Window::Filter = &UI::Process;

		if (Desc.Overlay && MenuKeyEnabled)
			Welcome();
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
		if (Desc.Docking)
		{
			io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
			io.ConfigViewportsNoTaskBarIcon = true;

			if (!Window::IsHidden)
				io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
		}
#endif
		const ThemePreset preset = Desc.Overlay ? ThemePreset::Overlay : ThemePreset::Program;
		Theme::LoadFonts(preset);
		ImGui::InitializeMarkdown();

		if (Desc.Overlay)
			ScaleFont();
		else
			Theme::Apply(preset, Window::GetDisplayScale());
	}

	// Over a game the text grows with the screen, as the HUD does.
	void UI::ScaleFont()
	{
		Theme::Scale = Size / 2;
		ImGui::GetStyle().FontScaleMain = Theme::Scale;
	}

	void UI::Save()
	{
		ForEach([](Frame& frame) { frame.Serialize(Serialized[frame.Name]); });
		if (Desc.Overlay)
		{
			Serialized["KeyOpen"] = KeyOpen;
			Serialized["HUD"] = { { "Scale", Draw2D::Screen.Scale }, { "SafeArea", Draw2D::Screen.SafeArea } };
		}
		if (Desc.Persist)
			Environment::Save(Serialized, "ui.json");
	}

	void UI::Shutdown()
	{
		IZ_ASSERT(Active, "UI already shutdown.");

		Window::Filter = nullptr;
		Save();

		ForEach([](Frame& frame) { frame.Release(); });
		Registry::RemovePlugin(Owner);

		UpdateContext();
		Detach();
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

	// After the graphics device was made again.
	void UI::Restart()
	{
		Detach();
		Attach();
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

		Follow();
		if (Window::IsHidden)
			ImGui::GetIO().DisplaySize = Window::Size;

		{
			std::scoped_lock lock(InputMutex);
			Docking::Begin();
			ImGui::NewFrame();
		}
		ImGui::ComputeRainbow();
		Notifications::Render();

		if (Desc.Overlay)
			Toggle();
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

		if (Active && Desc.Overlay)
		{
			Open = Modal != nullptr;
			ScaleFont();
		}
	}

	void UI::Dispatch(Event& event)
	{
		if (Modal)
		{
			Modal->OnEvent(event);
			return;
		}
		ForEach([&](Frame& frame) { frame.OnEvent(event); });
	}

	// By name, since one may add or remove others.
	void UI::ForEach(const std::function<void(Frame&)>& action)
	{
		std::vector<std::string> names;
		for (const Registered<Frame>& frame : Registry::All<Frame>())
			names.push_back(frame.Item->Name);

		for (const std::string& name : names)
		{
			if (Frame* frame = GetWindow(name))
				action(*frame);
		}
	}

	// As it was left. A layout saved by another version must not stop the game; one that applies halfway is given up.
	bool UI::Restore(Frame& frame)
	{
		const auto saved = Serialized.find(frame.Name);
		if (saved == Serialized.end())
			return true;

		try
		{
			frame.Deserialize(*saved);
			return true;
		}
		catch (const std::exception& e)
		{
			Log::WriteLine(Channel::Warning, "Discarding the saved layout of {}: {}", frame.Name, e.what());
			return false;
		}
	}

	std::string UI::Text(const std::string& key, const std::string& english)
	{
		return Translator ? Translator(key, english) : english;
	}

	// Input::AtPlace for the keys of ImGui, which has no name for everything that a keyboard may have there.
	ImGuiKey UI::KeyAt(InputEnum place)
	{
		const InputEnum key = Input::AtPlace(place);
		if (key >= Key_A && key <= Key_Z)
			return static_cast<ImGuiKey>(ImGuiKey_A + (key - Key_A));
		if (key == Key_Comma)
			return ImGuiKey_Comma;
		if (key == Key_Period)
			return ImGuiKey_Period;
		return place >= Key_A && place <= Key_Z ? static_cast<ImGuiKey>(ImGuiKey_A + (place - Key_A)) : ImGuiKey_None;
	}

	void UI::OpenWindow(const std::string& name)
	{
		if (Frame* frame = GetWindow(name))
		{
			frame->Open = true;
			Docking::Focus(name);
		}
	}

	Frame* UI::GetWindow(const std::string& name)
	{
		return Registry::Find<Frame>(name);
	}

	bool* UI::GetWindowState(const std::string& name)
	{
		Frame* frame = GetWindow(name);
		return frame ? &frame->Open : nullptr;
	}
}
