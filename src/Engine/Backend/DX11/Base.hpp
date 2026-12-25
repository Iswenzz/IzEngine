#pragma once
#include "Engine/Platform/Windows/Base.hpp"
#include "Engine/Renderer/Device/Device.hpp"

#include <d3d11_1.h>
#include <d3d11sdklayers.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

namespace IzEngine::RHI
{
	template <typename T>
	using Com = Microsoft::WRL::ComPtr<T>;

	class DX11Device;
}
