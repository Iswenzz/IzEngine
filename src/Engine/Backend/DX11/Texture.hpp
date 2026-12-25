#pragma once
#include "Base.hpp"

namespace IzEngine::RHI
{
	struct DX11Formats
	{
		DXGI_FORMAT Resource = DXGI_FORMAT_UNKNOWN;
		DXGI_FORMAT View = DXGI_FORMAT_UNKNOWN;
		DXGI_FORMAT Depth = DXGI_FORMAT_UNKNOWN;
	};

	class DX11Texture : public Texture
	{
	public:
		std::weak_ptr<DX11Device> Owner;
		Com<ID3D11Resource> Resource;
		Com<ID3D11ShaderResourceView> View;
		std::vector<Com<ID3D11RenderTargetView>> Targets;
		std::vector<Com<ID3D11DepthStencilView>> Depths;
		std::vector<Com<ID3D11UnorderedAccessView>> Storages;
		uint64_t Bytes = 0;

		~DX11Texture() override;
		void* Native() const override;
		bool IsAlive() const override;
	};
}
