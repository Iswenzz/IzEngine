#include "Buffer.hpp"
#include "Device.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::RHI
{
	DX9Buffer::~DX9Buffer()
	{
		const auto owner = Owner.lock();
		if (!owner)
			return;

		owner->Volatiles.erase(this);
		owner->Resources.erase(this);
		owner->LiveBuffers--;
		owner->LiveBufferBytes -= Desc.Size;
	}

	void DX9Buffer::Release()
	{
		Vertices.Reset();
		Indices.Reset();
	}

	bool DX9Buffer::Recreate()
	{
		IDirect3DDevice9* device = Owner.lock()->Get();
		const DWORD usage = D3DUSAGE_WRITEONLY | (Desc.Dynamic ? D3DUSAGE_DYNAMIC : 0);
		const D3DPOOL pool = Desc.Dynamic ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED;

		if (Desc.Kind == BufferKind::Index)
			return SUCCEEDED(device->CreateIndexBuffer(Desc.Size, usage,
				Desc.Stride == 2 ? D3DFMT_INDEX16 : D3DFMT_INDEX32, pool, &Indices, nullptr));
		return SUCCEEDED(device->CreateVertexBuffer(Desc.Size, usage, 0, pool, &Vertices, nullptr));
	}

	void DX9Buffer::Write(const void* data, uint32_t size)
	{
		void* target = nullptr;
		const DWORD flags = Desc.Dynamic ? D3DLOCK_DISCARD : 0;

		if (Vertices && SUCCEEDED(Vertices->Lock(0, size, &target, flags)))
		{
			std::memcpy(target, data, size);
			Vertices->Unlock();
		}
		if (Indices && SUCCEEDED(Indices->Lock(0, size, &target, flags)))
		{
			std::memcpy(target, data, size);
			Indices->Unlock();
		}
	}

	Ref<Buffer> DX9Device::CreateBuffer(const BufferDesc& desc, const void* data)
	{
		if (!desc.Size || desc.Kind == BufferKind::Structured)
			return nullptr;

		auto buffer = CreateRef<DX9Buffer>();
		buffer->Desc = desc;
		buffer->Owner = Self;
		Resources.insert(buffer.get());
		LiveBuffers++;
		LiveBufferBytes += desc.Size;

		if (!buffer->Recreate())
		{
			Log::WriteLine(Channel::Error, "DX9: buffer {} of {} bytes failed", desc.Name, desc.Size);
			return nullptr;
		}
		if (desc.Dynamic)
			Volatiles.insert(buffer.get());
		if (data)
			buffer->Write(data, desc.Size);
		return buffer;
	}

	void DX9Device::UpdateBuffer(Buffer& buffer, const void* data, uint32_t size)
	{
		if (size && data)
			static_cast<DX9Buffer&>(buffer).Write(data, std::min(size, buffer.Desc.Size));
	}
}
