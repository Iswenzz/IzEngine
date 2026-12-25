#pragma once
#include "Base.hpp"

namespace IzEngine::RHI
{
	class DX9Readback : public Readback
	{
	public:
		ComPtr<IDirect3DSurface9> Staging;
		bool Swizzle = false;

		bool Read(std::vector<uint8_t>& pixels, bool wait) override;
	};
}
