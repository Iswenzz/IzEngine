#pragma once
#include "Volatile.hpp"

namespace IzEngine::RHI
{
	class DX9Buffer : public Buffer, public DX9Volatile
	{
	public:
		std::weak_ptr<DX9Device> Owner;
		ComPtr<IDirect3DVertexBuffer9> Vertices;
		ComPtr<IDirect3DIndexBuffer9> Indices;

		~DX9Buffer() override;
		void Release() override;
		bool Recreate() override;
		void Write(const void* data, uint32_t size);
	};

	struct DX9Stream
	{
		DX9Buffer* Buffer = nullptr;
		uint32_t Offset = 0;
	};
}
