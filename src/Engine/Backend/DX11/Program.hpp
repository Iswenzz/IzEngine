#pragma once
#include "Base.hpp"

namespace IzEngine::RHI
{
	class DX11Program : public Program
	{
	public:
		std::weak_ptr<DX11Device> Owner;
		Com<ID3D11VertexShader> Vertex;
		Com<ID3D11PixelShader> Pixel;
		Com<ID3D11ComputeShader> Compute;
		Com<ID3D11InputLayout> Layout;

		~DX11Program() override;
	};
}
