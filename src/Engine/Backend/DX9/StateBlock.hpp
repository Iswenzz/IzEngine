#pragma once
#include "Base.hpp"

namespace IzEngine::RHI
{
	class API DX9StateBlock
	{
	public:
		void Capture(IDirect3DDevice9* device);
		void Apply();
		void Release();

	private:
		ComPtr<IDirect3DStateBlock9> Block;
	};
}
