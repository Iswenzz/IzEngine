#include "Painter.hpp"

#include "Engine/Platform/Windows/Base.hpp"

#include <d3d9.h>
#include <imgui.h>
#include <imgui_impl_dx9.h>

namespace IzEngine
{
	DX9Painter::DX9Painter(RHI::Device& device)
	{
		ImGui_ImplDX9_Init(static_cast<IDirect3DDevice9*>(device.NativeDevice()));
	}

	DX9Painter::~DX9Painter()
	{
		ImGui_ImplDX9_Shutdown();
	}

	void DX9Painter::BeginFrame()
	{
		ImGui_ImplDX9_NewFrame();
	}

	void DX9Painter::Draw()
	{
		ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
	}

	void DX9Painter::Release()
	{
		ImGui_ImplDX9_InvalidateDeviceObjects();
	}

	void DX9Painter::Recreate()
	{
		ImGui_ImplDX9_CreateDeviceObjects();
	}
}
