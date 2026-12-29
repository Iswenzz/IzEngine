#include "Renderer.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Backend/ImGUI/Painter.hpp"
#include "Engine/Core/System/Window.hpp"
#include "Engine/Renderer/2D/Draw2D.hpp"

namespace IzEngine
{
	static Scope<RHI::Device> Card;
	static Scope<Painter> Paint;
	static RHI::DeviceDesc Wanted;
	static Ref<RHI::Texture> Canvas;
	static Ref<RHI::Texture> Offscreen;

	bool Renderer::Initialize(const RHI::DeviceDesc& desc, const UIDesc& ui)
	{
		IZ_ASSERT(!Active, "Renderer already initialized.");
		IZ_ASSERT(Window::Handle, "Window is not initialized.");

		Wanted = desc;
		VSync = desc.VSync;

		if (!Wanted.Native && !Wanted.Window && !Window::IsHidden)
			Wanted.Window = Window::Handle;

		Card = Create();
		if (!Card)
			return false;

		UI::Initialize(ui);
		Active = true;

		if (!Prepare())
		{
			Shutdown();
			return false;
		}
		return true;
	}

	Scope<RHI::Device> Renderer::Create()
	{
		RHI::DeviceDesc desc = Wanted;
		if (!desc.Native)
		{
			desc.Width = desc.Width ? desc.Width : static_cast<uint32_t>(Window::Size.x);
			desc.Height = desc.Height ? desc.Height : static_cast<uint32_t>(Window::Size.y);
		}
		Scope<RHI::Device> device = RHI::Device::Create(desc);
		if (!device)
			Log::WriteLine(Channel::Error, "Failed to create the graphics device.");
		return device;
	}

	static void Release()
	{
		Draw2D::Shutdown();
		Paint = nullptr;
		Canvas = nullptr;
		Offscreen = nullptr;
		Card = nullptr;
	}

	bool Renderer::Prepare()
	{
		Paint = Painter::Create(*Card);
		return Paint && Draw2D::Initialize(*Card);
	}

	// A frame does this by itself after the driver crashed. Textures are gone, which IsAlive tells
	// whoever still holds one.
	bool Renderer::Restart()
	{
		if (!Active)
			return false;

		// ImGui forgets the window together with the painter.
		Paint = nullptr;
		UI::Restart();
		Release();
		Card = Create();

		if (Card && Prepare())
			return true;

		Release();
		return false;
	}

	void Renderer::Shutdown()
	{
		if (!Active)
			return;

		Active = false;
		Paint = nullptr;
		UI::Shutdown();
		Release();
	}

	RHI::Device* Renderer::Device()
	{
		return Card.get();
	}

	bool Renderer::Ready()
	{
		if (Card && Wanted.Native)
			return true;
		if (Window::IsMinimized)
			return false;
		if (!Card || Card->IsGone())
			return Restarts && Restart();

		const auto width = static_cast<uint32_t>(Window::Size.x);
		const auto height = static_cast<uint32_t>(Window::Size.y);
		Ref<RHI::Texture> back = Card->BackBuffer();
		const bool resized = back && (back->Desc.Width != width || back->Desc.Height != height);
		const bool lost = Card->IsLost();

		if (!lost && !resized)
			return true;

		Paint->Release();

		// Held on to, the old picture would keep the swap chain from being resized.
		back = nullptr;
		Canvas = nullptr;

		if (lost && !Card->Restore())
			return false;
		if (resized)
			Card->Resize(width, height);

		Paint->Recreate();
		return !Card->IsLost();
	}

	Ref<RHI::Texture> Renderer::Target()
	{
		if (!Window::IsHidden)
			return Card->BackBuffer();

		const auto width = static_cast<uint32_t>(Window::Size.x);
		const auto height = static_cast<uint32_t>(Window::Size.y);

		if (!Offscreen || Offscreen->Desc.Width != width || Offscreen->Desc.Height != height)
			Offscreen = Card->CreateTexture({ .Name = "Offscreen",
				.Width = width,
				.Height = height,
				.Use = RHI::TextureUse_Target | RHI::TextureUse_Sampled });
		return Offscreen;
	}

	void Renderer::Begin()
	{
		Card->BeginFrame();
		Canvas = Target();

		if (Canvas)
		{
			const RHI::TargetView target = { Canvas.get() };
			Card->SetTargets({ &target, 1 });
			if (!Wanted.Native)
				Card->ClearColor(0, Background);
		}
		Paint->BeginFrame();
		Draw2D::Begin(Window::Size);
		UI::Begin();
	}

	void Renderer::End()
	{
		UI::End();

		// A scene drawn meanwhile has left targets of its own.
		if (Canvas && !Wanted.Native)
		{
			const RHI::TargetView target = { Canvas.get() };
			Card->SetTargets({ &target, 1 });
		}
		Draw2D::End();
		Paint->Draw();
		Card->EndFrame();
		UI::DrawViewports();

		if (Wanted.Native || Window::IsHidden)
			return;

		Canvas = nullptr;
		Card->Present(VSync);
	}

	bool Renderer::Picture(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height)
	{
		const Ref<RHI::Readback> back = Offscreen ? Card->Read(*Offscreen) : nullptr;
		if (!back || back->Format != RHI::Format::RGBA8 || !back->Read(pixels, true))
			return false;

		width = back->Width;
		height = back->Height;
		return true;
	}

	void Renderer::Frame()
	{
		if (!Active)
			return;
		if (!Ready())
		{
			// A loop with nothing to draw would take a whole core.
			if (!Wanted.Native)
				std::this_thread::sleep_for(std::chrono::milliseconds(Card ? 10 : 250));
			return;
		}
		Begin();
		EventRendererRender event;
		Application::Dispatch(event);
		End();
	}

	// A frame's interface on its own, without touching the device, for a game that draws on another thread: Draw is what is
	// left of the frame.
	void Renderer::Build()
	{
		if (!Active || !Card)
			return;
		IZ_ASSERT(Wanted.Native, "Only on a game's device.");

		Paint->BeginFrame();
		Draw2D::Begin(Window::Size);
		UI::Begin();
		EventRendererRender event;
		Application::Dispatch(event);
		UI::End();
	}

	void Renderer::Draw()
	{
		if (!Active || !Card)
			return;

		Card->BeginFrame();
		Canvas = Target();
		if (Canvas)
		{
			const RHI::TargetView target = { Canvas.get() };
			Card->SetTargets({ &target, 1 });
		}
		Draw2D::End();
		Paint->Draw();
		Card->EndFrame();
		UI::DrawViewports();
	}

	void Renderer::BeforeReset()
	{
		if (!Active || !Card)
			return;

		Paint->Release();
		Card->BeforeReset();
	}

	bool Renderer::AfterReset()
	{
		if (!Active || !Card)
			return true;

		const bool complete = Card->AfterReset();
		Paint->Recreate();
		return complete;
	}
}
