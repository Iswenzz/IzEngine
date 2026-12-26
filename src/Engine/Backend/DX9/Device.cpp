#include "Device.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::RHI
{
	DX9Device::~DX9Device()
	{
		Self.reset();

		// Whatever is still held somewhere must not keep the device alive, nor stand in the way of its next reset.
		for (DX9Volatile* resource : Resources)
			resource->Release();

		DX9Guest::ReleaseAll();
		Back.reset();
		NullTargets.clear();

		for (DX9TimerFrame& frame : Frames)
			frame = {};

		Handle.Reset();
		Factory.Reset();

		if (OwnWindow)
			DestroyWindow(OwnWindow);
	}

	IDirect3DDevice9* DX9Device::Get() const
	{
		return Handle.Get();
	}

	bool DX9Device::Initialize(const DeviceDesc& desc)
	{
		Api = Api::DX9;
		if (desc.Software)
		{
			Log::WriteLine(Channel::Error, "DX9: there is no software renderer");
			return false;
		}
		if (desc.Native ? !Attach(static_cast<IDirect3DDevice9*>(desc.Native)) : !Create(desc))
			return false;

		D3DADAPTER_IDENTIFIER9 about = {};
		Factory->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &about);
		D3DCAPS9 caps = {};
		Handle->GetDeviceCaps(&caps);
		Caps.Adapter = about.Description;
		Caps.Driver =
			std::format("{}.{}.{}.{}", HIWORD(about.DriverVersion.HighPart), LOWORD(about.DriverVersion.HighPart),
				HIWORD(about.DriverVersion.LowPart), LOWORD(about.DriverVersion.LowPart));
		Caps.MaxTargets = std::min<uint32_t>(caps.NumSimultaneousRTs, 4);
		Caps.MaxTextureSize = caps.MaxTextureWidth;
		Caps.ReadableDepth = SUCCEEDED(Factory->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8,
			D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, DepthTexture));
		RgbaTextures = SUCCEEDED(Factory->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 0,
			D3DRTYPE_TEXTURE, D3DFMT_A8B8G8R8));

		if (!Attached)
			WrapBackBuffer(nullptr);
		return true;
	}

	bool DX9Device::Create(const DeviceDesc& desc)
	{
		Factory.Attach(Direct3DCreate9(D3D_SDK_VERSION));
		if (!Factory)
			return false;

		HWND window = static_cast<HWND>(desc.Window);
		HasWindow = window != nullptr;
		if (!window)
		{
			OwnWindow =
				CreateWindowExA(0, "STATIC", "IzEngine", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
			window = OwnWindow;
		}
		Parameters.BackBufferWidth = std::max(desc.Width, 8u);
		Parameters.BackBufferHeight = std::max(desc.Height, 8u);
		Parameters.BackBufferFormat = D3DFMT_X8R8G8B8;
		Parameters.BackBufferCount = 1;
		Parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
		Parameters.hDeviceWindow = window;
		Parameters.Windowed = TRUE;
		Parameters.PresentationInterval = desc.VSync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;

		const DWORD flags = D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE
			| (desc.Threaded ? D3DCREATE_MULTITHREADED : 0);
		const HRESULT result =
			Factory->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window, flags, &Parameters, &Handle);

		if (FAILED(result))
		{
			Log::WriteLine(Channel::Error, "DX9: no device ({:#x})", static_cast<uint32_t>(result));
			return false;
		}
		return true;
	}

	// Its owner goes on using it: every frame of ours puts back what it had set, and it resets between
	// BeforeReset and AfterReset.
	bool DX9Device::Attach(IDirect3DDevice9* device)
	{
		Handle = device;
		ComPtr<IDirect3DSwapChain9> chain;
		if (FAILED(device->GetDirect3D(&Factory)) || FAILED(device->GetSwapChain(0, &chain))
			|| FAILED(chain->GetPresentParameters(&Parameters)))
			return false;

		Attached = HasWindow = true;
		return true;
	}

	IDirect3D9* DX9Device::Direct3D() const
	{
		return Factory.Get();
	}

	const D3DPRESENT_PARAMETERS& DX9Device::Presentation() const
	{
		return Parameters;
	}

	void DX9Device::SaveState()
	{
		Saved.Block.Capture(Handle.Get());
		for (uint32_t i = 0; i < Caps.MaxTargets; i++)
			Handle->GetRenderTarget(i, Saved.Targets[i].ReleaseAndGetAddressOf());

		Handle->GetDepthStencilSurface(Saved.Depth.ReleaseAndGetAddressOf());
		Handle->GetViewport(&Saved.Viewport);
	}

	void DX9Device::RestoreState()
	{
		for (uint32_t i = 0; i < Caps.MaxTargets; i++)
		{
			if (i || Saved.Targets[i])
				Handle->SetRenderTarget(i, Saved.Targets[i].Get());
			Saved.Targets[i].Reset();
		}
		Handle->SetDepthStencilSurface(Saved.Depth.Get());
		Saved.Depth.Reset();
		Handle->SetViewport(&Saved.Viewport);
		Saved.Block.Apply();
	}

	void DX9Device::WrapBackBuffer(const ComPtr<IDirect3DSurface9>& surface)
	{
		auto texture = CreateRef<DX9Texture>();
		texture->Surface = surface;
		if (!surface)
			Handle->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &texture->Surface);

		D3DSURFACE_DESC desc = {};
		if (texture->Surface)
			texture->Surface->GetDesc(&desc);

		texture->Desc = { "Back buffer", TextureKind::Flat, Format::BGRA8, desc.Width, desc.Height, 1, 1,
			TextureUse_Target };
		texture->Window = true;
		Back = texture;
	}

	void DX9Device::BeginFrame()
	{
		if (Attached)
		{
			SaveState();
			WrapBackBuffer(Saved.Targets[0]);
		}
		// The scene on a game's device is the game's. Clients draw from its EndScene, which ours would run into again.
		InScene = !Attached && SUCCEEDED(Handle->BeginScene());
		Forget();
		Stats = {};
		Stats.Textures = LiveTextures;
		Stats.Buffers = LiveBuffers;
		Stats.Programs = LivePrograms;
		Stats.TextureBytes = LiveTextureBytes;
		Stats.BufferBytes = LiveBufferBytes;

		DX9TimerFrame& frame = Frames[FrameIndex];
		CollectTimers(frame);
		if (!frame.Frequency)
			Handle->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ, &frame.Frequency);

		frame.Used = 0;
		OpenTimers.clear();
	}

	void DX9Device::EndFrame()
	{
		DX9TimerFrame& frame = Frames[FrameIndex];
		if (frame.Frequency)
			frame.Frequency->Issue(D3DISSUE_END);

		frame.Pending = true;
		FrameIndex = (FrameIndex + 1) % TimerFrames;

		if (InScene)
			Handle->EndScene();

		InScene = false;
		if (!Attached)
			return;

		RestoreState();

		// What is bound now is the game's: no texture of ours that goes before the next frame may unbind it.
		std::ranges::fill(BoundTextures, nullptr);
		static_cast<DX9Texture&>(*Back).Release();
		Back.reset();
	}

	Ref<Texture> DX9Device::BackBuffer()
	{
		return HasWindow ? Back : nullptr;
	}

	void DX9Device::Resize(uint32_t width, uint32_t height)
	{
		if (!HasWindow || Attached || !width || !height)
			return;

		Parameters.BackBufferWidth = width;
		Parameters.BackBufferHeight = height;
		Restore(true);
	}

	void DX9Device::Present(bool vsync)
	{
		if (Attached)
			return;

		const UINT interval = vsync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
		if (HasWindow && Handle->Present(nullptr, nullptr, nullptr, nullptr) == D3DERR_DEVICELOST)
			Lost = true;
		if (HasWindow && Parameters.PresentationInterval != interval)
		{
			// Takes a reset, which comes with the next frame, once everything is let go of.
			Parameters.PresentationInterval = interval;
			Lost = true;
		}
	}

	bool DX9Device::IsLost() const
	{
		return Lost || Handle->TestCooperativeLevel() != D3D_OK;
	}

	bool DX9Device::IsGone() const
	{
		return false;
	}

	// A reset fails until everything in the default pool is let go of.
	void DX9Device::BeforeReset()
	{
		Forget();
		for (uint32_t i = 1; i < Caps.MaxTargets; i++)
			Handle->SetRenderTarget(i, nullptr);

		Handle->SetDepthStencilSurface(nullptr);
		for (uint32_t slot = 0; slot < StreamSlots; slot++)
		{
			Handle->SetStreamSource(slot, nullptr, 0, 0);
			Streams[slot] = {};
		}
		Handle->SetIndices(nullptr);
		IndexSource = nullptr;
		Saved = {};

		if (Back)
			static_cast<DX9Texture&>(*Back).Release();

		for (DX9TimerFrame& frame : Frames)
			frame = {};

		NullTargets.clear();
		for (DX9Volatile* resource : Volatiles)
			resource->Release();
		DX9Guest::ReleaseAll();
	}

	bool DX9Device::AfterReset()
	{
		Lost = false;
		Generation++;

		if (Attached)
		{
			ComPtr<IDirect3DSwapChain9> chain;
			if (SUCCEEDED(Handle->GetSwapChain(0, &chain)))
				chain->GetPresentParameters(&Parameters);
		}
		else
			WrapBackBuffer(nullptr);

		bool complete = true;
		for (DX9Volatile* resource : Volatiles)
			complete &= resource->Recreate();
		return complete;
	}

	bool DX9Device::Restore(bool force)
	{
		const HRESULT state = Handle->TestCooperativeLevel();
		if (Attached || state == D3DERR_DEVICELOST || (state == D3D_OK && !force && !Lost))
			return state == D3D_OK;

		BeforeReset();
		const HRESULT result = Handle->Reset(&Parameters);
		if (FAILED(result))
		{
			Lost = true;
			Log::WriteLine(Channel::Error, "DX9: reset failed ({:#x})", static_cast<uint32_t>(result));
			return false;
		}
		return AfterReset();
	}

	std::vector<std::string> DX9Device::Messages()
	{
		return {};
	}

	void* DX9Device::NativeDevice() const
	{
		return Handle.Get();
	}

	void* DX9Device::NativeContext() const
	{
		return nullptr;
	}
}
