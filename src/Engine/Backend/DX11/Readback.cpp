#include "Readback.hpp"
#include "Device.hpp"

namespace IzEngine::RHI
{
	bool DX11Readback::Read(std::vector<uint8_t>& pixels, bool wait)
	{
		D3D11_MAPPED_SUBRESOURCE mapped = {};
		const HRESULT result =
			Context->Map(Staging.Get(), 0, D3D11_MAP_READ, wait ? 0 : D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);

		if (FAILED(result))
			return false;

		const uint32_t pitch = FormatInfo::Pitch(Format, Width);
		const uint32_t rows = FormatInfo::Rows(Format, Height);

		pixels.resize(static_cast<size_t>(pitch) * rows);
		for (uint32_t y = 0; y < rows; y++)
			std::memcpy(pixels.data() + static_cast<size_t>(y) * pitch,
				static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch, pitch);

		Context->Unmap(Staging.Get(), 0);
		return true;
	}

	Ref<Readback> DX11Device::Read(Texture& texture, uint32_t mip, uint32_t layer)
	{
		auto& source = static_cast<DX11Texture&>(texture);
		auto readback = CreateRef<DX11Readback>();

		readback->Width = std::max(1u, texture.Desc.Width >> mip);
		readback->Height = std::max(1u, texture.Desc.Height >> mip);
		readback->Format = texture.Desc.Format;
		readback->Context = Context;

		D3D11_TEXTURE2D_DESC desc = {};
		Com<ID3D11Texture2D> flat;

		if (FAILED(source.Resource.As(&flat)))
			return nullptr;

		flat->GetDesc(&desc);
		desc.Width = readback->Width;
		desc.Height = readback->Height;
		desc.MipLevels = 1;
		desc.ArraySize = 1;
		desc.Usage = D3D11_USAGE_STAGING;
		desc.BindFlags = 0;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		desc.MiscFlags = 0;

		if (FAILED(Handle->CreateTexture2D(&desc, nullptr, &readback->Staging)))
			return nullptr;

		Context->CopySubresourceRegion(readback->Staging.Get(), 0, 0, 0, 0, flat.Get(),
			D3D11CalcSubresource(mip, layer, texture.Desc.Mips), nullptr);
		return readback;
	}
}
