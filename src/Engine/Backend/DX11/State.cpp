#include "Device.hpp"

namespace IzEngine::RHI
{
	ID3D11RasterizerState* DX11Device::Rasterizer(const RenderState& state)
	{
		const uint64_t key = static_cast<uint64_t>(state.Cull) | static_cast<uint64_t>(state.Wireframe) << 2
			| static_cast<uint64_t>(state.Scissor) << 3 | static_cast<uint64_t>(state.DepthClamp) << 4
			| (static_cast<uint64_t>(static_cast<uint32_t>(state.DepthBias)) & 0xFFFFFF) << 8
			| static_cast<uint64_t>(std::bit_cast<uint32_t>(state.SlopeBias)) << 32;
		Com<ID3D11RasterizerState>& entry = Rasterizers[key];

		if (!entry)
		{
			D3D11_RASTERIZER_DESC desc = {};
			desc.FillMode = state.Wireframe ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
			desc.CullMode = state.Cull == CullMode::None ? D3D11_CULL_NONE
				: state.Cull == CullMode::Back			 ? D3D11_CULL_BACK
														 : D3D11_CULL_FRONT;
			desc.FrontCounterClockwise = TRUE;
			desc.DepthBias = state.DepthBias;
			desc.SlopeScaledDepthBias = state.SlopeBias;
			desc.DepthClipEnable = !state.DepthClamp;
			desc.ScissorEnable = state.Scissor;
			Handle->CreateRasterizerState(&desc, &entry);
		}
		return entry.Get();
	}

	ID3D11DepthStencilState* DX11Device::DepthState(const RenderState& state)
	{
		const uint64_t key = static_cast<uint64_t>(state.Depth) | static_cast<uint64_t>(state.DepthTest) << 4
			| static_cast<uint64_t>(state.DepthWrite) << 5;
		Com<ID3D11DepthStencilState>& entry = DepthStates[key];

		if (!entry)
		{
			static constexpr D3D11_COMPARISON_FUNC functions[] = { D3D11_COMPARISON_ALWAYS, D3D11_COMPARISON_LESS,
				D3D11_COMPARISON_LESS_EQUAL, D3D11_COMPARISON_EQUAL, D3D11_COMPARISON_GREATER_EQUAL,
				D3D11_COMPARISON_GREATER };
			D3D11_DEPTH_STENCIL_DESC desc = {};

			desc.DepthEnable = state.DepthTest || state.DepthWrite;
			desc.DepthWriteMask = state.DepthWrite ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
			desc.DepthFunc = state.DepthTest ? functions[static_cast<size_t>(state.Depth)] : D3D11_COMPARISON_ALWAYS;
			Handle->CreateDepthStencilState(&desc, &entry);
		}
		return entry.Get();
	}

	ID3D11BlendState* DX11Device::Blend(const RenderState& state)
	{
		const uint32_t key = static_cast<uint32_t>(state.Blend) | static_cast<uint32_t>(state.ColorMask) << 8;
		Com<ID3D11BlendState>& entry = Blends[key];

		if (!entry)
		{
			D3D11_BLEND_DESC desc = {};
			D3D11_RENDER_TARGET_BLEND_DESC& target = desc.RenderTarget[0];

			target = { FALSE, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ZERO,
				D3D11_BLEND_OP_ADD, state.ColorMask };
			const auto blend = [&](D3D11_BLEND source, D3D11_BLEND destination)
			{
				target.BlendEnable = TRUE;
				target.SrcBlend = source;
				target.DestBlend = destination;
				target.SrcBlendAlpha = D3D11_BLEND_ZERO;
				target.DestBlendAlpha = D3D11_BLEND_ONE;
			};
			switch (state.Blend)
			{
			case BlendMode::Opaque:
				break;
			case BlendMode::Alpha:
				blend(D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA);
				break;
			case BlendMode::Premultiplied:
				blend(D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA);
				break;
			case BlendMode::Additive:
				blend(D3D11_BLEND_ONE, D3D11_BLEND_ONE);
				break;
			case BlendMode::Multiply:
				blend(D3D11_BLEND_DEST_COLOR, D3D11_BLEND_ZERO);
				break;
			case BlendMode::Overlay:
				blend(D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA);
				target.SrcBlendAlpha = D3D11_BLEND_ONE;
				target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
				break;
			case BlendMode::Decal:
				blend(D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA);
				target.RenderTargetWriteMask = 7;
				desc.IndependentBlendEnable = TRUE;

				for (int i = 1; i < 8; i++)
				{
					desc.RenderTarget[i] = target;
					desc.RenderTarget[i].RenderTargetWriteMask = i == 1 ? 7 : 0;
				}
				break;
			}
			Handle->CreateBlendState(&desc, &entry);
		}
		return entry.Get();
	}

	ID3D11SamplerState* DX11Device::SamplerState(const Sampler& sampler)
	{
		const uint32_t key = static_cast<uint32_t>(sampler.Filter) | static_cast<uint32_t>(sampler.U) << 4
			| static_cast<uint32_t>(sampler.V) << 8;
		Com<ID3D11SamplerState>& entry = Samplers[key];

		if (!entry)
		{
			static constexpr D3D11_TEXTURE_ADDRESS_MODE modes[] = { D3D11_TEXTURE_ADDRESS_WRAP,
				D3D11_TEXTURE_ADDRESS_MIRROR, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_BORDER };
			CD3D11_SAMPLER_DESC desc(D3D11_DEFAULT);

			desc.AddressU = modes[static_cast<size_t>(sampler.U)];
			desc.AddressV = modes[static_cast<size_t>(sampler.V)];
			desc.AddressW = desc.AddressU;
			desc.MaxLOD = D3D11_FLOAT32_MAX;
			desc.MaxAnisotropy = 16;

			switch (sampler.Filter)
			{
			case Filter::Point:
				desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
				break;
			case Filter::Linear:
				desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
				break;
			case Filter::Anisotropic:
				desc.Filter = D3D11_FILTER_ANISOTROPIC;
				break;
			case Filter::PointMagnify:
				desc.Filter = D3D11_FILTER_MIN_LINEAR_MAG_POINT_MIP_LINEAR;
				break;
			case Filter::Shadow:
				desc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
				desc.ComparisonFunc = D3D11_COMPARISON_GREATER_EQUAL;
				break;
			}
			Handle->CreateSamplerState(&desc, &entry);
		}
		return entry.Get();
	}

	void DX11Device::SetState(const RenderState& state)
	{
		if (CurrentState && *CurrentState == state)
			return;

		CurrentState = state;
		Context->RSSetState(Rasterizer(state));
		Context->OMSetDepthStencilState(DepthState(state), 0);
		Context->OMSetBlendState(Blend(state), nullptr, 0xFFFFFFFF);
	}
}
