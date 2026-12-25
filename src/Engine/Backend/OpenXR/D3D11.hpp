#pragma once
#include "Direct3D.hpp"

namespace IzEngine
{
	class API XRD3D11 : public XRGraphics
	{
	public:
		ID3D11Device* Device = nullptr;
		ID3D11DeviceContext* Context = nullptr;

		const char* Extension() const override;
		bool Initialize(XrInstance instance, XrSystemId system, std::string& error) override;
		void Shutdown() override;
		const void* Binding() const override;
		std::span<const XRFormat> Formats() const override;
		bool Images(XrSwapchain swapchain, std::vector<uint64_t>& images) override;

	private:
		XrGraphicsBindingD3D11KHR SessionBinding{ XR_TYPE_GRAPHICS_BINDING_D3D11_KHR };

		bool CreateDevice(LUID adapter, D3D_FEATURE_LEVEL level, std::string& error);
	};
}
