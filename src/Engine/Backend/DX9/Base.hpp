#pragma once
#include "Engine/Platform/Windows/Base.hpp"
#include "Engine/Renderer/Device/Device.hpp"

#include <d3d9.h>
#include <wrl/client.h>

namespace IzEngine::RHI
{
	using Microsoft::WRL::ComPtr;

	constexpr D3DFORMAT DepthTexture = static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z'));

	class DX9Device;
}
