#include "Painter.hpp"

#include "Engine/Platform/Windows/Base.hpp"

#include <d3d11.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>

namespace IzEngine
{
	DX11Painter::DX11Painter(RHI::Device& device)
	{
		ImGui_ImplDX11_Init(static_cast<ID3D11Device*>(device.NativeDevice()),
			static_cast<ID3D11DeviceContext*>(device.NativeContext()));
	}

	DX11Painter::~DX11Painter()
	{
		ImGui_ImplDX11_Shutdown();
	}

	void DX11Painter::BeginFrame()
	{
		ImGui_ImplDX11_NewFrame();
	}

	void DX11Painter::Draw()
	{
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
	}

	// Only a DX9 device has to let go of its resources for a resize.
	void DX11Painter::Release() { }

	void DX11Painter::Recreate() { }
}
