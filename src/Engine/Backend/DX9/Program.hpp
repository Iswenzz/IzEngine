#pragma once
#include "Volatile.hpp"

namespace IzEngine::RHI
{
	class DX9Program : public Program, public DX9Volatile
	{
	public:
		std::weak_ptr<DX9Device> Owner;
		ComPtr<IDirect3DVertexShader9> Vertex;
		ComPtr<IDirect3DPixelShader9> Pixel;
		ComPtr<IDirect3DVertexDeclaration9> Layout;

		~DX9Program() override;
		void Release() override;
		bool Recreate() override;
	};
}
