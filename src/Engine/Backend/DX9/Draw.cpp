#include "Device.hpp"

namespace IzEngine::RHI
{
	constexpr UINT HalfPixelRegister = 255;

	void DX9Device::SetTargets(std::span<const TargetView> colors, const TargetView& depth)
	{
		const uint32_t count = static_cast<uint32_t>(std::min<size_t>(colors.size(), Caps.MaxTargets));

		// A texture still bound as input reads as black once it is a target.
		for (uint32_t slot = 0; slot < 16; slot++)
		{
			const bool used = BoundTextures[slot]
				&& (BoundTextures[slot] == depth.Texture
					|| std::ranges::any_of(colors,
						[&](const TargetView& view) { return view.Texture == BoundTextures[slot]; }));
			if (used)
			{
				Handle->SetTexture(slot, nullptr);
				BoundTextures[slot] = nullptr;
			}
		}
		ComPtr<IDirect3DSurface9> first;
		for (uint32_t i = 0; i < count; i++)
		{
			ComPtr<IDirect3DSurface9> surface;
			if (auto* texture = static_cast<DX9Texture*>(colors[i].Texture))
				surface = texture->Level(colors[i].Mip, colors[i].Layer);
			if (!i)
				first = surface;
			if (i || surface)
				Handle->SetRenderTarget(i, surface.Get());
		}
		for (uint32_t i = std::max(count, 1u); i < Caps.MaxTargets; i++)
			Handle->SetRenderTarget(i, nullptr);

		ComPtr<IDirect3DSurface9> depthSurface;
		if (auto* texture = static_cast<DX9Texture*>(depth.Texture))
			depthSurface = texture->Level(0, 0);
		if (!first && depthSurface)
		{
			// Shader model 3 always draws colour somewhere: a NULL-format target of the same size costs nothing.
			Ref<Texture>& dummy = NullTargets[{ depth.Texture->Desc.Width, depth.Texture->Desc.Height }];
			if (!dummy)
			{
				auto texture = CreateRef<DX9Texture>();
				texture->Desc = { "Null target", TextureKind::Flat, Format::RGBA8, depth.Texture->Desc.Width,
					depth.Texture->Desc.Height, 1, 1, TextureUse_Target };
				texture->Native9 = static_cast<D3DFORMAT>(MAKEFOURCC('N', 'U', 'L', 'L'));
				texture->Volatile = true;
				texture->Owner = Self;
				LiveTextures++;

				if (texture->Recreate())
					Volatiles.insert(texture.get());
				dummy = texture;
			}
			first = static_cast<DX9Texture*>(dummy.get())->Level(0, 0);
			Handle->SetRenderTarget(0, first.Get());
		}
		Handle->SetDepthStencilSurface(depthSurface.Get());
		TargetCount = count;

		const TargetView& size = count && colors[0].Texture ? colors[0] : depth;
		if (size.Texture)
			SetViewport({ 0, 0, static_cast<int>(std::max(1u, size.Texture->Desc.Width >> size.Mip)),
				static_cast<int>(std::max(1u, size.Texture->Desc.Height >> size.Mip)) });
	}

	void DX9Device::ClearColor(uint32_t index, const vec4& color)
	{
		ComPtr<IDirect3DSurface9> surface;
		if (index >= std::max(TargetCount, 1u) || FAILED(Handle->GetRenderTarget(index, &surface)) || !surface)
			return;

		const D3DCOLOR value = D3DCOLOR_COLORVALUE(std::clamp(color.x, 0.0f, 1.0f), std::clamp(color.y, 0.0f, 1.0f),
			std::clamp(color.z, 0.0f, 1.0f), std::clamp(color.w, 0.0f, 1.0f));
		Handle->ColorFill(surface.Get(), nullptr, value);
	}

	void DX9Device::ClearDepth(float depth)
	{
		Handle->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, depth, 0);
	}

	// Pixel centres sit on whole coordinates here and on halves in DX11; every vertex shader adds this offset.
	void DX9Device::SetViewport(const Rect& rect)
	{
		const D3DVIEWPORT9 viewport = { static_cast<DWORD>(std::max(rect.X, 0)),
			static_cast<DWORD>(std::max(rect.Y, 0)), static_cast<DWORD>(std::max(rect.Width, 1)),
			static_cast<DWORD>(std::max(rect.Height, 1)), 0.0f, 1.0f };
		Handle->SetViewport(&viewport);
		const float half[4] = { -1.0f / static_cast<float>(viewport.Width), 1.0f / static_cast<float>(viewport.Height),
			0.0f, 0.0f };
		Handle->SetVertexShaderConstantF(HalfPixelRegister, half, 1);
	}

	void DX9Device::SetScissor(const Rect& rect)
	{
		const RECT scissor = { rect.X, rect.Y, rect.X + rect.Width, rect.Y + rect.Height };
		Handle->SetScissorRect(&scissor);
	}

	void DX9Device::SetProgram(Program* program)
	{
		auto* target = static_cast<DX9Program*>(program);
		if (target == CurrentProgram)
			return;

		CurrentProgram = target;
		if (!target)
			return;

		Handle->SetVertexShader(target->Vertex.Get());
		Handle->SetPixelShader(target->Pixel.Get());

		if (target->Layout)
			Handle->SetVertexDeclaration(target->Layout.Get());
	}

	void DX9Device::SetTopology(Topology topology)
	{
		static constexpr D3DPRIMITIVETYPE types[] = { D3DPT_TRIANGLELIST, D3DPT_TRIANGLESTRIP, D3DPT_LINELIST,
			D3DPT_POINTLIST };
		Primitive = types[static_cast<size_t>(topology)];
	}

	void DX9Device::SetVertexBuffer(uint32_t slot, Buffer* buffer, uint32_t offset)
	{
		if (slot >= StreamSlots)
			return;

		Streams[slot] = { static_cast<DX9Buffer*>(buffer), offset };
	}

	void DX9Device::SetIndexBuffer(Buffer* buffer)
	{
		IndexSource = static_cast<DX9Buffer*>(buffer);
		Handle->SetIndices(IndexSource ? IndexSource->Indices.Get() : nullptr);
	}

	void DX9Device::SetConstants(uint32_t slot, const void* data, uint32_t size)
	{
		if (slot >= ConstantSlots)
			return;

		const UINT registers = std::min((size + 15) / 16, ConstantRegisters[slot]);
		Handle->SetVertexShaderConstantF(ConstantBase[slot], static_cast<const float*>(data), registers);
		Handle->SetPixelShaderConstantF(ConstantBase[slot], static_cast<const float*>(data), registers);
	}

	void DX9Device::SetTexture(uint32_t slot, Texture* texture, const Sampler& sampler)
	{
		if (slot >= 16)
			return;

		auto* target = static_cast<DX9Texture*>(texture);
		if (BoundTextures[slot] != target)
		{
			BoundTextures[slot] = target;
			Handle->SetTexture(slot, target ? target->Resource.Get() : nullptr);
		}
		if (!target || (BoundSamplers[slot] && *BoundSamplers[slot] == sampler))
			return;

		BoundSamplers[slot] = sampler;
		static constexpr D3DTEXTUREADDRESS modes[] = { D3DTADDRESS_WRAP, D3DTADDRESS_MIRROR, D3DTADDRESS_CLAMP,
			D3DTADDRESS_BORDER };
		D3DTEXTUREFILTERTYPE magnify = D3DTEXF_LINEAR;
		D3DTEXTUREFILTERTYPE minify = D3DTEXF_LINEAR;
		D3DTEXTUREFILTERTYPE mips = D3DTEXF_LINEAR;

		switch (sampler.Filter)
		{
		case Filter::Point:
		case Filter::Shadow:
			magnify = minify = mips = D3DTEXF_POINT;
			break;
		case Filter::Anisotropic:
			minify = D3DTEXF_ANISOTROPIC;
			break;
		case Filter::PointMagnify:
			magnify = D3DTEXF_POINT;
			break;
		case Filter::Linear:
			break;
		}
		Handle->SetSamplerState(slot, D3DSAMP_ADDRESSU, modes[static_cast<size_t>(sampler.U)]);
		Handle->SetSamplerState(slot, D3DSAMP_ADDRESSV, modes[static_cast<size_t>(sampler.V)]);
		Handle->SetSamplerState(slot, D3DSAMP_ADDRESSW, modes[static_cast<size_t>(sampler.U)]);
		Handle->SetSamplerState(slot, D3DSAMP_MAGFILTER, magnify);
		Handle->SetSamplerState(slot, D3DSAMP_MINFILTER, minify);
		Handle->SetSamplerState(slot, D3DSAMP_MIPFILTER, mips);
		Handle->SetSamplerState(slot, D3DSAMP_MAXANISOTROPY, 16);
		Handle->SetSamplerState(slot, D3DSAMP_BORDERCOLOR, 0);
	}

	// Another texture may be made where this one was.
	void DX9Device::Unbind(const DX9Texture* texture)
	{
		for (uint32_t slot = 0; slot < std::size(BoundTextures); slot++)
		{
			if (BoundTextures[slot] != texture)
				continue;

			Handle->SetTexture(slot, nullptr);
			BoundTextures[slot] = nullptr;
		}
	}

	void DX9Device::SetBuffer(uint32_t, Buffer*) { }

	void DX9Device::SetStorage(uint32_t, Texture*, uint32_t) { }

	void DX9Device::SetStorage(uint32_t, Buffer*) { }

	static UINT PrimitiveCount(D3DPRIMITIVETYPE type, uint32_t count)
	{
		switch (type)
		{
		case D3DPT_TRIANGLELIST:
			return count / 3;
		case D3DPT_TRIANGLESTRIP:
			return count > 2 ? count - 2 : 0;
		case D3DPT_LINELIST:
			return count / 2;
		default:
			return count;
		}
	}

	void DX9Device::Draw(uint32_t vertices, uint32_t first)
	{
		const UINT primitives = PrimitiveCount(Primitive, vertices);
		if (!CurrentProgram || !primitives || !Streams[0].Buffer)
			return;

		Handle->SetStreamSourceFreq(0, 1);
		Handle->SetStreamSource(0, Streams[0].Buffer->Vertices.Get(), Streams[0].Offset,
			Streams[0].Buffer->Desc.Stride);

		for (uint32_t slot = 1; slot < StreamSlots; slot++)
		{
			Handle->SetStreamSourceFreq(slot, 1);
			Handle->SetStreamSource(slot, nullptr, 0, 0);
		}
		Handle->DrawPrimitive(Primitive, first, primitives);
		Stats.DrawCalls++;
		Stats.Triangles += primitives;
	}

	void DX9Device::DrawIndexed(uint32_t indices, uint32_t first, uint32_t instances, uint32_t firstInstance)
	{
		const UINT primitives = PrimitiveCount(Primitive, indices);
		if (!CurrentProgram || !primitives || !instances || !Streams[0].Buffer || !IndexSource)
			return;

		const bool instanced = Streams[1].Buffer != nullptr;
		for (uint32_t slot = 0; slot < StreamSlots; slot++)
		{
			const DX9Stream& stream = Streams[slot];
			if (!stream.Buffer)
			{
				Handle->SetStreamSourceFreq(slot, 1);
				Handle->SetStreamSource(slot, nullptr, 0, 0);
				continue;
			}
			const uint32_t stride = stream.Buffer->Desc.Stride;
			const uint32_t offset = stream.Offset + (slot == 1 ? firstInstance * stride : 0);

			Handle->SetStreamSource(slot, stream.Buffer->Vertices.Get(), offset, stride);
			const UINT frequency = !instanced ? 1u
				: slot == 1					  ? D3DSTREAMSOURCE_INSTANCEDATA | 1u
											  : D3DSTREAMSOURCE_INDEXEDDATA | instances;
			Handle->SetStreamSourceFreq(slot, frequency);
		}
		const UINT vertices = Streams[0].Buffer->Desc.Size / std::max(Streams[0].Buffer->Desc.Stride, 1u);
		Handle->DrawIndexedPrimitive(Primitive, 0, 0, vertices, first, primitives);
		Stats.DrawCalls++;
		Stats.Instances += instances;
		Stats.Triangles += primitives * instances;
	}

	void DX9Device::Dispatch(uint32_t, uint32_t, uint32_t) { }

	void DX9Device::Forget()
	{
		CurrentProgram = nullptr;
		CurrentState.reset();

		for (uint32_t slot = 0; slot < 16; slot++)
		{
			Handle->SetTexture(slot, nullptr);
			BoundTextures[slot] = nullptr;
			BoundSamplers[slot].reset();
			Handle->SetSamplerState(slot, D3DSAMP_SRGBTEXTURE, FALSE);
			Handle->SetSamplerState(slot, D3DSAMP_MIPMAPLODBIAS, 0);
			Handle->SetSamplerState(slot, D3DSAMP_MAXMIPLEVEL, 0);
			Handle->SetRenderState(
				static_cast<D3DRENDERSTATETYPE>(slot < 8 ? D3DRS_WRAP0 + slot : D3DRS_WRAP8 + slot - 8), 0);
		}
		for (const D3DRENDERSTATETYPE mask :
			{ D3DRS_COLORWRITEENABLE, D3DRS_COLORWRITEENABLE1, D3DRS_COLORWRITEENABLE2, D3DRS_COLORWRITEENABLE3 })
			Handle->SetRenderState(mask, 0xF);

		Handle->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		Handle->SetRenderState(D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD);
		Handle->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
		Handle->SetRenderState(D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF);
		Handle->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
		Handle->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
		Handle->SetRenderState(D3DRS_LIGHTING, FALSE);
		Handle->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		Handle->SetRenderState(D3DRS_STENCILENABLE, FALSE);
		Handle->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
		Handle->SetRenderState(D3DRS_CLIPPING, TRUE);
		Handle->SetRenderState(D3DRS_FOGENABLE, FALSE);
	}
}
