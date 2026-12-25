#include "Buffer.hpp"
#include "Device.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::RHI
{
	DX11Buffer::~DX11Buffer()
	{
		const auto owner = Owner.lock();
		if (!owner)
			return;

		owner->LiveBuffers--;
		owner->LiveBufferBytes -= Desc.Size;
	}

	Ref<Buffer> DX11Device::CreateBuffer(const BufferDesc& desc, const void* data)
	{
		if (!desc.Size)
			return nullptr;

		auto buffer = CreateRef<DX11Buffer>();
		buffer->Desc = desc;
		D3D11_BUFFER_DESC info = {};
		info.ByteWidth = desc.Size;
		info.Usage = desc.Dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
		info.CPUAccessFlags = desc.Dynamic ? D3D11_CPU_ACCESS_WRITE : 0;

		switch (desc.Kind)
		{
		case BufferKind::Vertex:
			info.BindFlags = D3D11_BIND_VERTEX_BUFFER;
			break;
		case BufferKind::Index:
			info.BindFlags = D3D11_BIND_INDEX_BUFFER;
			break;
		case BufferKind::Structured:
			info.BindFlags = D3D11_BIND_SHADER_RESOURCE | (desc.Storage ? D3D11_BIND_UNORDERED_ACCESS : 0);
			info.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
			info.StructureByteStride = desc.Stride;
			break;
		}
		const D3D11_SUBRESOURCE_DATA initial = { data, 0, 0 };
		const HRESULT result = Handle->CreateBuffer(&info, data ? &initial : nullptr, &buffer->Resource);

		if (FAILED(result))
		{
			Log::WriteLine(Channel::Error, "DX11: buffer {} of {} bytes failed ({:#x})", desc.Name, desc.Size,
				static_cast<uint32_t>(result));
			return nullptr;
		}
		NameObject(buffer->Resource.Get(), desc.Name);
		if (desc.Kind == BufferKind::Structured)
		{
			Handle->CreateShaderResourceView(buffer->Resource.Get(), nullptr, &buffer->View);
			if (desc.Storage)
				Handle->CreateUnorderedAccessView(buffer->Resource.Get(), nullptr, &buffer->Storage);
		}
		buffer->Owner = Self;
		LiveBuffers++;
		LiveBufferBytes += desc.Size;
		return buffer;
	}

	// Replaces a dynamic buffer's contents, or the first bytes of a static one.
	void DX11Device::UpdateBuffer(Buffer& buffer, const void* data, uint32_t size)
	{
		auto& target = static_cast<DX11Buffer&>(buffer);
		size = std::min(size, buffer.Desc.Size);
		if (!size)
			return;
		if (buffer.Desc.Dynamic)
		{
			D3D11_MAPPED_SUBRESOURCE mapped = {};
			if (FAILED(Context->Map(target.Resource.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
				return;

			std::memcpy(mapped.pData, data, size);
			Context->Unmap(target.Resource.Get(), 0);
			return;
		}
		const D3D11_BOX box = { 0, 0, 0, size, 1, 1 };
		Context->UpdateSubresource(target.Resource.Get(), 0, &box, data, 0, 0);
	}
}
