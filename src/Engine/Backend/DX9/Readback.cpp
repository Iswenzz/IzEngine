#include "Readback.hpp"
#include "Device.hpp"

namespace IzEngine::RHI
{
	bool DX9Readback::Read(std::vector<uint8_t>& pixels, bool wait)
	{
		D3DLOCKED_RECT locked = {};
		if (FAILED(Staging->LockRect(&locked, nullptr, D3DLOCK_READONLY | (wait ? 0 : D3DLOCK_DONOTWAIT))))
			return false;

		const uint32_t pitch = FormatInfo::Pitch(Format, Width);
		pixels.resize(static_cast<size_t>(pitch) * Height);
		for (uint32_t y = 0; y < Height; y++)
			std::memcpy(pixels.data() + static_cast<size_t>(y) * pitch,
				static_cast<const uint8_t*>(locked.pBits) + static_cast<size_t>(y) * locked.Pitch, pitch);

		Staging->UnlockRect();
		if (Swizzle)
		{
			for (size_t i = 0; i + 3 < pixels.size(); i += 4)
				std::swap(pixels[i], pixels[i + 2]);
		}
		return true;
	}

	Ref<Readback> DX9Device::Read(Texture& texture, uint32_t mip, uint32_t layer)
	{
		auto& source = static_cast<DX9Texture&>(texture);
		const ComPtr<IDirect3DSurface9> surface = source.Level(mip, layer);

		if (!surface)
			return nullptr;

		D3DSURFACE_DESC desc = {};
		surface->GetDesc(&desc);
		auto readback = CreateRef<DX9Readback>();
		readback->Width = desc.Width;
		readback->Height = desc.Height;
		readback->Format = texture.Desc.Format == Format::RG11B10F ? Format::RGBA16F : texture.Desc.Format;

		const bool bytes = desc.Format == D3DFMT_A8R8G8B8 || desc.Format == D3DFMT_X8R8G8B8;
		if (bytes)
			readback->Format = Format::RGBA8;

		readback->Swizzle = bytes;
		if (FAILED(Handle->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM,
				&readback->Staging, nullptr))
			|| FAILED(Handle->GetRenderTargetData(surface.Get(), readback->Staging.Get())))
			return nullptr;
		return readback;
	}
}
