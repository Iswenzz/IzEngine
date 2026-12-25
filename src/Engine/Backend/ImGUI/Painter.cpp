#include "Painter.hpp"

#ifdef GRAPHICS_API_DX9
	#include "Engine/Backend/DX9/Painter.hpp"
#endif
#ifdef GRAPHICS_API_DX11
	#include "Engine/Backend/DX11/Painter.hpp"
#endif

namespace IzEngine
{
	Scope<Painter> Painter::Create(RHI::Device& device)
	{
		switch (device.Api)
		{
#ifdef GRAPHICS_API_DX9
		case RHI::Api::DX9:
			return CreateScope<DX9Painter>(device);
#endif
#ifdef GRAPHICS_API_DX11
		case RHI::Api::DX11:
			return CreateScope<DX11Painter>(device);
#endif
		default:
			return nullptr;
		}
	}
}
