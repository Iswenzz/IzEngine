#pragma once
#include "Base.hpp"

namespace IzEngine::RHI
{
	class DX11Readback : public Readback
	{
	public:
		Com<ID3D11DeviceContext> Context;
		Com<ID3D11Texture2D> Staging;

		bool Read(std::vector<uint8_t>& pixels, bool wait) override;
	};
}
