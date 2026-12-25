#include "Device.hpp"

#include "Engine/Core/Base/Log.hpp"

#ifdef GRAPHICS_API_DX9
	#include "Engine/Backend/DX9/Device.hpp"
#endif
#ifdef GRAPHICS_API_DX11
	#include "Engine/Backend/DX11/Device.hpp"
#endif

namespace IzEngine::RHI
{
	template <typename T>
	static Scope<Device> Start(const DeviceDesc& desc)
	{
		auto device = CreateScope<T>();
		if (!device->Initialize(desc))
			return nullptr;
		if (desc.ReadableDepth && !device->Caps.ReadableDepth)
		{
			Log::WriteLine(Channel::Error, "{} cannot read its depth buffer, which drawing a scene needs",
				device->Caps.Adapter);
			return nullptr;
		}
		return device;
	}

	Scope<Device> Device::Create(const DeviceDesc& desc)
	{
		switch (desc.Api)
		{
#ifdef GRAPHICS_API_DX9
		case Api::DX9:
			return Start<DX9Device>(desc);
#endif
#ifdef GRAPHICS_API_DX11
		case Api::DX11:
			return Start<DX11Device>(desc);
#endif
		default:
			Log::WriteLine(Channel::Error, "This build of the engine has no {} device",
				desc.Api == Api::DX9 ? "DX9" : "DX11");
			return nullptr;
		}
	}
}
