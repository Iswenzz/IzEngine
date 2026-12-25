#pragma once
#include "Volatile.hpp"

namespace IzEngine::RHI
{
	class DX9Texture : public Texture, public DX9Volatile
	{
	public:
		std::weak_ptr<DX9Device> Owner;
		ComPtr<IDirect3DBaseTexture9> Resource;
		ComPtr<IDirect3DSurface9> Surface;
		D3DFORMAT Native9 = D3DFMT_UNKNOWN;
		uint64_t Bytes = 0;
		bool Volatile = false;
		bool Window = false;

		~DX9Texture() override;
		void* Native() const override;
		bool IsAlive() const override;
		void Release() override;
		bool Recreate() override;
		ComPtr<IDirect3DSurface9> Level(uint32_t mip, uint32_t layer) const;
	};
}
