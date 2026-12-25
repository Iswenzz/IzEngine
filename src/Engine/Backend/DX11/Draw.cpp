#include "Device.hpp"

namespace IzEngine::RHI
{
	// The runtime silently unbinds a texture that is both read and written, so whatever is about to be
	// drawn into leaves the texture slots first.
	void DX11Device::Unbind(ID3D11Resource* resource)
	{
		const auto reads = [resource](ID3D11ShaderResourceView* view)
		{
			Com<ID3D11Resource> bound;
			if (view)
				view->GetResource(&bound);
			return view && bound.Get() == resource;
		};
		for (uint32_t slot = 0; slot < TextureSlots; slot++)
		{
			if (reads(WantedViews[slot].Get()))
				WantedViews[slot].Reset();
			if (reads(BoundViews[slot]))
				ApplyView(slot, nullptr);
		}
	}

	void DX11Device::ApplyView(uint32_t slot, ID3D11ShaderResourceView* view)
	{
		BoundViews[slot] = view;
		Context->PSSetShaderResources(slot, 1, &view);
		Context->VSSetShaderResources(slot, 1, &view);
		Context->CSSetShaderResources(slot, 1, &view);
	}

	// Left until the draw, so that a pass may name what it reads before it lets go of what the last one wrote.
	void DX11Device::BindViews(bool compute)
	{
		if (compute && (BoundTargetCount || BoundDepth))
			SetTargets({}, {});

		for (uint32_t slot = 0; slot < StorageSlots && !compute; slot++)
		{
			if (BoundStorage[slot])
				BindStorage(slot, nullptr, nullptr);
		}
		for (uint32_t slot = 0; slot < TextureSlots; slot++)
		{
			if (BoundViews[slot] != WantedViews[slot].Get())
				ApplyView(slot, WantedViews[slot].Get());
		}
	}

	void DX11Device::BindStorage(uint32_t slot, ID3D11Resource* resource, ID3D11UnorderedAccessView* view)
	{
		if (slot >= StorageSlots)
			return;
		if (resource)
			Unbind(resource);

		BoundStorage[slot] = resource;
		Context->CSSetUnorderedAccessViews(slot, 1, &view, nullptr);
	}

	void DX11Device::SetTargets(std::span<const TargetView> colors, const TargetView& depth)
	{
		ID3D11RenderTargetView* targets[8] = {};
		const uint32_t count = static_cast<uint32_t>(std::min<size_t>(colors.size(), 8));

		for (uint32_t i = 0; i < count; i++)
		{
			auto* texture = static_cast<DX11Texture*>(colors[i].Texture);
			if (!texture)
				continue;

			const size_t index = static_cast<size_t>(colors[i].Layer) * texture->Desc.Mips + colors[i].Mip;
			if (index >= texture->Targets.size())
				continue;

			Unbind(texture->Resource.Get());
			targets[i] = texture->Targets[index].Get();
		}
		ID3D11DepthStencilView* view = nullptr;
		if (auto* texture = static_cast<DX11Texture*>(depth.Texture); texture && depth.Layer < texture->Depths.size())
		{
			Unbind(texture->Resource.Get());
			view = texture->Depths[depth.Layer].Get();
		}
		std::ranges::copy(targets, BoundTargets);
		BoundTargetCount = count;
		BoundDepth = view;
		Context->OMSetRenderTargets(count, targets, view);

		const TargetView& size = count && colors[0].Texture ? colors[0] : depth;
		if (size.Texture)
			SetViewport({ 0, 0, static_cast<int>(std::max(1u, size.Texture->Desc.Width >> size.Mip)),
				static_cast<int>(std::max(1u, size.Texture->Desc.Height >> size.Mip)) });
	}

	void DX11Device::ClearColor(uint32_t index, const vec4& color)
	{
		if (index < BoundTargetCount && BoundTargets[index])
			Context->ClearRenderTargetView(BoundTargets[index], &color.x);
	}

	void DX11Device::ClearDepth(float depth)
	{
		if (BoundDepth)
			Context->ClearDepthStencilView(BoundDepth, D3D11_CLEAR_DEPTH, depth, 0);
	}

	void DX11Device::SetViewport(const Rect& rect)
	{
		const D3D11_VIEWPORT viewport = { static_cast<float>(rect.X), static_cast<float>(rect.Y),
			static_cast<float>(rect.Width), static_cast<float>(rect.Height), 0.0f, 1.0f };
		Context->RSSetViewports(1, &viewport);
	}

	void DX11Device::SetScissor(const Rect& rect)
	{
		const D3D11_RECT scissor = { rect.X, rect.Y, rect.X + rect.Width, rect.Y + rect.Height };
		Context->RSSetScissorRects(1, &scissor);
	}

	void DX11Device::SetProgram(Program* program)
	{
		auto* target = static_cast<DX11Program*>(program);
		if (target == CurrentProgram)
			return;

		CurrentProgram = target;
		if (!target)
			return;
		if (target->Compute)
		{
			Context->CSSetShader(target->Compute.Get(), nullptr, 0);
			return;
		}
		Context->VSSetShader(target->Vertex.Get(), nullptr, 0);
		Context->PSSetShader(target->Pixel.Get(), nullptr, 0);
		Context->IASetInputLayout(target->Layout.Get());
	}

	void DX11Device::SetTopology(Topology topology)
	{
		static constexpr D3D11_PRIMITIVE_TOPOLOGY topologies[] = { D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST,
			D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP, D3D11_PRIMITIVE_TOPOLOGY_LINELIST,
			D3D11_PRIMITIVE_TOPOLOGY_POINTLIST };
		const D3D11_PRIMITIVE_TOPOLOGY value = topologies[static_cast<size_t>(topology)];

		if (value != BoundTopology)
			Context->IASetPrimitiveTopology(value);
		BoundTopology = value;
	}

	void DX11Device::SetVertexBuffer(uint32_t slot, Buffer* buffer, uint32_t offset)
	{
		ID3D11Buffer* resource = buffer ? static_cast<DX11Buffer*>(buffer)->Resource.Get() : nullptr;
		const UINT stride = buffer ? buffer->Desc.Stride : 0;
		Context->IASetVertexBuffers(slot, 1, &resource, &stride, &offset);
	}

	void DX11Device::SetIndexBuffer(Buffer* buffer)
	{
		Context->IASetIndexBuffer(buffer ? static_cast<DX11Buffer*>(buffer)->Resource.Get() : nullptr,
			buffer && buffer->Desc.Stride == 2 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT, 0);
	}

	void DX11Device::SetConstants(uint32_t slot, const void* data, uint32_t size)
	{
		D3D11_MAPPED_SUBRESOURCE mapped = {};
		if (slot >= ConstantSlots
			|| FAILED(Context->Map(Constants[slot].Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
			return;

		std::memcpy(mapped.pData, data, std::min(size, ConstantRegisters[slot] * 16));
		Context->Unmap(Constants[slot].Get(), 0);
	}

	void DX11Device::SetTexture(uint32_t slot, Texture* texture, const Sampler& sampler)
	{
		if (slot >= TextureSlots)
			return;

		WantedViews[slot] = texture ? static_cast<DX11Texture*>(texture)->View.Get() : nullptr;
		if (slot >= SamplerSlots)
			return;

		ID3D11SamplerState* state = SamplerState(sampler);
		if (BoundSamplers[slot] == state)
			return;

		BoundSamplers[slot] = state;
		Context->PSSetSamplers(slot, 1, &state);
		Context->VSSetSamplers(slot, 1, &state);
		Context->CSSetSamplers(slot, 1, &state);
	}

	void DX11Device::SetBuffer(uint32_t slot, Buffer* buffer)
	{
		if (slot < TextureSlots)
			WantedViews[slot] = buffer ? static_cast<DX11Buffer*>(buffer)->View.Get() : nullptr;
	}

	void DX11Device::SetStorage(uint32_t slot, Texture* texture, uint32_t mip)
	{
		if (auto* target = static_cast<DX11Texture*>(texture); target && mip < target->Storages.size())
			BindStorage(slot, target->Resource.Get(), target->Storages[mip].Get());
		else
			BindStorage(slot, nullptr, nullptr);
	}

	void DX11Device::SetStorage(uint32_t slot, Buffer* buffer)
	{
		if (auto* target = static_cast<DX11Buffer*>(buffer))
			BindStorage(slot, target->Resource.Get(), target->Storage.Get());
		else
			BindStorage(slot, nullptr, nullptr);
	}

	void DX11Device::Draw(uint32_t vertices, uint32_t first)
	{
		if (!CurrentProgram || !vertices)
			return;

		BindViews(false);
		Context->Draw(vertices, first);
		Stats.DrawCalls++;
		Stats.Triangles += vertices / 3;
	}

	void DX11Device::DrawIndexed(uint32_t indices, uint32_t first, uint32_t instances, uint32_t firstInstance)
	{
		if (!CurrentProgram || !indices || !instances)
			return;

		BindViews(false);
		Context->DrawIndexedInstanced(indices, instances, first, 0, firstInstance);
		Stats.DrawCalls++;
		Stats.Instances += instances;
		Stats.Triangles += indices / 3 * instances;
	}

	void DX11Device::Dispatch(uint32_t x, uint32_t y, uint32_t z)
	{
		if (!CurrentProgram)
			return;

		BindViews(true);
		Context->Dispatch(x, y, z);
		Stats.Dispatches++;
	}

	// Needed after other code, such as ImGui's backend, has used the context.
	void DX11Device::Forget()
	{
		CurrentProgram = nullptr;
		CurrentState.reset();

		// Drawing with none set takes the device away.
		BoundTopology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
		Context->IASetPrimitiveTopology(BoundTopology);
		std::ranges::fill(BoundViews, nullptr);

		for (Com<ID3D11ShaderResourceView>& view : WantedViews)
			view.Reset();

		std::ranges::fill(BoundSamplers, SamplerState({}));
		Context->PSSetSamplers(0, SamplerSlots, BoundSamplers);
		Context->VSSetSamplers(0, SamplerSlots, BoundSamplers);
		Context->CSSetSamplers(0, SamplerSlots, BoundSamplers);

		ID3D11ShaderResourceView* none[TextureSlots] = {};
		Context->PSSetShaderResources(0, TextureSlots, none);
		Context->VSSetShaderResources(0, TextureSlots, none);
		Context->CSSetShaderResources(0, TextureSlots, none);
		Context->GSSetShader(nullptr, nullptr, 0);

		ID3D11Buffer* constants[ConstantSlots] = {};
		for (uint32_t i = 0; i < ConstantSlots; i++)
			constants[i] = Constants[i].Get();

		Context->VSSetConstantBuffers(0, ConstantSlots, constants);
		Context->PSSetConstantBuffers(0, ConstantSlots, constants);
		Context->CSSetConstantBuffers(0, ConstantSlots, constants);
	}
}
