#pragma once
#include "Base.hpp"

namespace IzEngine::RHI
{
	class DX11Buffer : public Buffer
	{
	public:
		std::weak_ptr<DX11Device> Owner;
		Com<ID3D11Buffer> Resource;
		Com<ID3D11ShaderResourceView> View;
		Com<ID3D11UnorderedAccessView> Storage;

		~DX11Buffer() override;
	};
}
