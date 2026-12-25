#include "Device.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Platform/Windows/Unicode.hpp"

namespace IzEngine::RHI
{
	void DX11Device::NameObject(ID3D11DeviceChild* object, const std::string& name)
	{
		if (object && !name.empty())
			object->SetPrivateData(WKPDID_D3DDebugObjectName, static_cast<UINT>(name.size()), name.data());
	}

	DX11Device::~DX11Device()
	{
		Self.reset();
		if (Context)
			Context->ClearState();

		Back.reset();
		Chain.Reset();

		// The window is free for the next device only once this has been carried out.
		if (Context)
			Context->Flush();
	}

	bool DX11Device::Initialize(const DeviceDesc& desc)
	{
		Api = Api::DX11;
		if (desc.Native)
		{
			Log::WriteLine(Channel::Error, "DX11: drawing through a game's own device is only there for DX9");
			return false;
		}
		UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
		if (desc.Debug)
			flags |= D3D11_CREATE_DEVICE_DEBUG;

		const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
		const D3D_DRIVER_TYPE type = desc.Software ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;

		HRESULT result =
			D3D11CreateDevice(nullptr, type, nullptr, flags, levels, 2, D3D11_SDK_VERSION, &Handle, nullptr, &Context);
		if (FAILED(result) && desc.Debug)
		{
			Log::WriteLine(Channel::Warning, "DX11: no validation layer on this PC");
			flags &= ~D3D11_CREATE_DEVICE_DEBUG;
			result = D3D11CreateDevice(nullptr, type, nullptr, flags, levels, 2, D3D11_SDK_VERSION, &Handle, nullptr,
				&Context);
		}
		if (FAILED(result))
		{
			Log::WriteLine(Channel::Error, "DX11: no device ({:#x})", static_cast<uint32_t>(result));
			return false;
		}
		if (SUCCEEDED(Handle.As(&Queue)))
		{
			Queue->SetMessageCountLimit(4096);
			D3D11_MESSAGE_SEVERITY quiet[] = { D3D11_MESSAGE_SEVERITY_INFO, D3D11_MESSAGE_SEVERITY_MESSAGE };
			D3D11_INFO_QUEUE_FILTER filter = {};

			filter.DenyList.NumSeverities = 2;
			filter.DenyList.pSeverityList = quiet;
			Queue->PushStorageFilter(&filter);
		}
		Com<IDXGIDevice1> dxgi;
		Com<IDXGIAdapter> adapter;

		Handle.As(&dxgi);
		dxgi->GetAdapter(&adapter);

		DXGI_ADAPTER_DESC about = {};
		adapter->GetDesc(&about);
		LARGE_INTEGER driver = {};
		adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver);

		Caps.Adapter = Unicode::Narrow(about.Description);
		Caps.Validated = (flags & D3D11_CREATE_DEVICE_DEBUG) != 0;
		Caps.Driver = std::format("{}.{}.{}.{}", HIWORD(driver.HighPart), LOWORD(driver.HighPart),
			HIWORD(driver.LowPart), LOWORD(driver.LowPart));
		Caps.Compute = true;
		Caps.Software = desc.Software;
		Caps.MixedTargets = true;
		Caps.BlockHDR = true;
		Caps.MaxTargets = 8;
		Caps.MaxTextureSize = D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;

		for (uint32_t i = 0; i < ConstantSlots; i++)
		{
			const CD3D11_BUFFER_DESC buffer(ConstantRegisters[i] * 16, D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC,
				D3D11_CPU_ACCESS_WRITE);
			if (FAILED(Handle->CreateBuffer(&buffer, nullptr, &Constants[i])))
				return false;
		}
		if (desc.Window)
		{
			Com<IDXGIFactory2> factory;
			adapter->GetParent(IID_PPV_ARGS(&factory));
			DXGI_SWAP_CHAIN_DESC1 chain = {};
			chain.Width = desc.Width;
			chain.Height = desc.Height;
			chain.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			chain.SampleDesc.Count = 1;
			chain.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
			chain.BufferCount = 2;
			chain.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

			if (FAILED(factory->CreateSwapChainForHwnd(Handle.Get(), static_cast<HWND>(desc.Window), &chain, nullptr,
					nullptr, &Chain)))
			{
				Log::WriteLine(Channel::Error, "DX11: no swap chain for the window");
				return false;
			}
			factory->MakeWindowAssociation(static_cast<HWND>(desc.Window), DXGI_MWA_NO_ALT_ENTER);
			CreateBackBuffer();
		}
		return true;
	}

	void DX11Device::CreateBackBuffer()
	{
		auto texture = CreateRef<DX11Texture>();
		Com<ID3D11Texture2D> buffer;

		if (FAILED(Chain->GetBuffer(0, IID_PPV_ARGS(&buffer))))
			return;

		D3D11_TEXTURE2D_DESC desc = {};
		buffer->GetDesc(&desc);
		texture->Desc = { "Back buffer", TextureKind::Flat, Format::RGBA8, desc.Width, desc.Height, 1, 1,
			TextureUse_Target };
		texture->Resource = buffer;
		texture->Targets.resize(1);
		Handle->CreateRenderTargetView(buffer.Get(), nullptr, &texture->Targets[0]);
		Back = texture;
	}

	void DX11Device::BeginFrame()
	{
		Forget();
		Stats = {};
		Stats.Textures = LiveTextures;
		Stats.Buffers = LiveBuffers;
		Stats.Programs = LivePrograms;
		Stats.TextureBytes = LiveTextureBytes;
		Stats.BufferBytes = LiveBufferBytes;

		DX11TimerFrame& frame = Frames[FrameIndex];
		CollectTimers(frame);
		if (!frame.Disjoint)
		{
			const D3D11_QUERY_DESC desc = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
			Handle->CreateQuery(&desc, &frame.Disjoint);
		}
		OpenTimers.clear();

		// The card is still busy with the frame these belong to; this one goes untimed.
		IsTiming = !frame.Pending;
		if (!IsTiming)
			return;

		frame.Used = 0;
		Context->Begin(frame.Disjoint.Get());
	}

	void DX11Device::EndFrame()
	{
		if (!IsTiming)
			return;

		IsTiming = false;
		DX11TimerFrame& frame = Frames[FrameIndex];
		Context->End(frame.Disjoint.Get());
		frame.Pending = true;
		FrameIndex = (FrameIndex + 1) % TimerFrames;
	}

	Ref<Texture> DX11Device::BackBuffer()
	{
		return Back;
	}

	void DX11Device::Resize(uint32_t width, uint32_t height)
	{
		if (!Chain || !width || !height)
			return;

		SetTargets({}, {});
		Back.reset();

		if (FAILED(Chain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)))
			Log::WriteLine(Channel::Error, "DX11: could not resize the window's buffers to {}x{}", width, height);
		CreateBackBuffer();
	}

	void DX11Device::Present(bool vsync)
	{
		if (Chain)
			Chain->Present(vsync ? 1 : 0, 0);
	}

	bool DX11Device::IsLost() const
	{
		return Handle->GetDeviceRemovedReason() != S_OK;
	}

	bool DX11Device::IsGone() const
	{
		return IsLost();
	}

	bool DX11Device::Restore(bool)
	{
		return !IsLost();
	}

	void DX11Device::BeforeReset() { }

	bool DX11Device::AfterReset()
	{
		return true;
	}

	std::vector<std::string> DX11Device::Messages()
	{
		std::vector<std::string> out;
		if (!Queue)
			return out;

		const UINT64 count = Queue->GetNumStoredMessagesAllowedByRetrievalFilter();
		for (UINT64 i = 0; i < count; i++)
		{
			SIZE_T size = 0;
			Queue->GetMessage(i, nullptr, &size);
			std::vector<uint8_t> storage(size);
			auto* message = reinterpret_cast<D3D11_MESSAGE*>(storage.data());

			if (SUCCEEDED(Queue->GetMessage(i, message, &size)) && message->Severity <= D3D11_MESSAGE_SEVERITY_WARNING)
				out.emplace_back(message->pDescription,
					message->DescriptionByteLength ? message->DescriptionByteLength - 1 : 0);
		}
		Queue->ClearStoredMessages();
		return out;
	}

	void* DX11Device::NativeDevice() const
	{
		return Handle.Get();
	}

	void* DX11Device::NativeContext() const
	{
		return Context.Get();
	}
}
