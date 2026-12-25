#include "Device.hpp"

namespace IzEngine::RHI
{
	void DX9Device::SetState(const RenderState& state)
	{
		if (CurrentState && *CurrentState == state)
			return;

		CurrentState = state;
		static constexpr D3DCMPFUNC functions[] = { D3DCMP_ALWAYS, D3DCMP_LESS, D3DCMP_LESSEQUAL, D3DCMP_EQUAL,
			D3DCMP_GREATEREQUAL, D3DCMP_GREATER };

		IDirect3DDevice9* device = Handle.Get();
		device->SetRenderState(D3DRS_CULLMODE,
			state.Cull == CullMode::None	   ? D3DCULL_NONE
				: state.Cull == CullMode::Back ? D3DCULL_CW
											   : D3DCULL_CCW);
		device->SetRenderState(D3DRS_FILLMODE, state.Wireframe ? D3DFILL_WIREFRAME : D3DFILL_SOLID);
		device->SetRenderState(D3DRS_SCISSORTESTENABLE, state.Scissor);
		device->SetRenderState(D3DRS_ZENABLE, state.DepthTest || state.DepthWrite ? D3DZB_TRUE : D3DZB_FALSE);
		device->SetRenderState(D3DRS_ZWRITEENABLE, state.DepthWrite);
		device->SetRenderState(D3DRS_ZFUNC,
			state.DepthTest ? functions[static_cast<size_t>(state.Depth)] : D3DCMP_ALWAYS);
		device->SetRenderState(D3DRS_DEPTHBIAS,
			std::bit_cast<DWORD>(static_cast<float>(state.DepthBias) / 16777216.0f));
		device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, std::bit_cast<DWORD>(state.SlopeBias));

		for (const D3DRENDERSTATETYPE mask :
			{ D3DRS_COLORWRITEENABLE, D3DRS_COLORWRITEENABLE1, D3DRS_COLORWRITEENABLE2, D3DRS_COLORWRITEENABLE3 })
			device->SetRenderState(mask, state.ColorMask);

		D3DBLEND source = D3DBLEND_ONE;
		D3DBLEND destination = D3DBLEND_ZERO;

		switch (state.Blend)
		{
		case BlendMode::Opaque:
			break;
		case BlendMode::Alpha:
		case BlendMode::Decal:
		case BlendMode::Overlay:
			source = D3DBLEND_SRCALPHA;
			destination = D3DBLEND_INVSRCALPHA;
			break;
		case BlendMode::Premultiplied:
			destination = D3DBLEND_INVSRCALPHA;
			break;
		case BlendMode::Additive:
			destination = D3DBLEND_ONE;
			break;
		case BlendMode::Multiply:
			source = D3DBLEND_DESTCOLOR;
			break;
		}
		device->SetRenderState(D3DRS_ALPHABLENDENABLE, state.Blend != BlendMode::Opaque);
		device->SetRenderState(D3DRS_SRCBLEND, source);
		device->SetRenderState(D3DRS_DESTBLEND, destination);
		device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, state.Blend != BlendMode::Opaque);
		device->SetRenderState(D3DRS_SRCBLENDALPHA,
			state.Blend == BlendMode::Overlay ? D3DBLEND_ONE : D3DBLEND_ZERO);
		device->SetRenderState(D3DRS_DESTBLENDALPHA,
			state.Blend == BlendMode::Overlay ? D3DBLEND_INVSRCALPHA : D3DBLEND_ONE);
	}
}
