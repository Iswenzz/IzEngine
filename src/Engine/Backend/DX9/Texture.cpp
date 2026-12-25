#include "Texture.hpp"
#include "Device.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::RHI
{
	DX9Texture::~DX9Texture()
	{
		const auto owner = Owner.lock();
		if (!owner)
			return;

		owner->Volatiles.erase(this);
		owner->Resources.erase(this);
		owner->Unbind(this);
		owner->LiveTextures--;
		owner->LiveTextureBytes -= Bytes;
	}

	bool DX9Texture::IsAlive() const
	{
		return !Owner.expired();
	}

	void* DX9Texture::Native() const
	{
		return Resource.Get();
	}

	void DX9Texture::Release()
	{
		Resource.Reset();
		Surface.Reset();
	}

	bool DX9Texture::Recreate()
	{
		IDirect3DDevice9* device = Owner.lock()->Get();
		DWORD usage = 0;

		if (Desc.Use & TextureUse_Target)
			usage |= D3DUSAGE_RENDERTARGET;
		if (Desc.Use & TextureUse_Depth)
			usage |= D3DUSAGE_DEPTHSTENCIL;
		if (Desc.Use & TextureUse_AutoMips)
			usage |= D3DUSAGE_AUTOGENMIPMAP;
		if (Desc.Use & TextureUse_Dynamic)
			usage |= D3DUSAGE_DYNAMIC;

		const D3DPOOL pool = Volatile ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED;
		const UINT levels = Desc.Use & TextureUse_AutoMips ? 0 : Desc.Mips;

		HRESULT result = E_FAIL;
		if (Desc.Kind == TextureKind::Cube)
		{
			ComPtr<IDirect3DCubeTexture9> cube;
			result = device->CreateCubeTexture(Desc.Width, levels, usage, Native9, pool, &cube, nullptr);
			Resource = cube;
		}
		else if (Desc.Kind == TextureKind::Flat)
		{
			ComPtr<IDirect3DTexture9> flat;
			result = device->CreateTexture(Desc.Width, Desc.Height, levels, usage, Native9, pool, &flat, nullptr);
			Resource = flat;
		}
		if (FAILED(result))
			Log::WriteLine(Channel::Error, "DX9: texture {} ({}x{}) failed ({:#x})", Desc.Name, Desc.Width, Desc.Height,
				static_cast<uint32_t>(result));
		return SUCCEEDED(result);
	}

	ComPtr<IDirect3DSurface9> DX9Texture::Level(uint32_t mip, uint32_t layer) const
	{
		if (Surface)
			return Surface;

		ComPtr<IDirect3DSurface9> surface;
		if (!Resource)
			return surface;
		if (Desc.Kind == TextureKind::Cube)
			static_cast<IDirect3DCubeTexture9*>(Resource.Get())
				->GetCubeMapSurface(static_cast<D3DCUBEMAP_FACES>(layer), mip, &surface);
		else
			static_cast<IDirect3DTexture9*>(Resource.Get())->GetSurfaceLevel(mip, &surface);
		return surface;
	}

	D3DFORMAT DX9Device::FormatOf(Format format, bool target) const
	{
		switch (format)
		{
		case Format::R8:
			return target ? D3DFMT_A8R8G8B8 : D3DFMT_L8;
		case Format::RG8:
			return target ? D3DFMT_A8R8G8B8 : D3DFMT_A8L8;
		case Format::RGBA8:
			return !target && RgbaTextures ? D3DFMT_A8B8G8R8 : D3DFMT_A8R8G8B8;
		case Format::BGRA8:
			return D3DFMT_A8R8G8B8;
		case Format::RGB10A2:
			return D3DFMT_A2B10G10R10;
		case Format::RG11B10F:
		case Format::RGBA16F:
			return D3DFMT_A16B16G16R16F;
		case Format::R16F:
			return D3DFMT_R16F;
		case Format::RG16F:
			return D3DFMT_G16R16F;
		case Format::R32F:
			return D3DFMT_R32F;
		case Format::RG32F:
			return D3DFMT_G32R32F;
		case Format::RGBA32F:
			return D3DFMT_A32B32G32R32F;
		case Format::BC1:
			return D3DFMT_DXT1;
		case Format::BC2:
			return D3DFMT_DXT3;
		case Format::BC3:
			return D3DFMT_DXT5;
		case Format::BC4:
			return static_cast<D3DFORMAT>(MAKEFOURCC('A', 'T', 'I', '1'));
		case Format::BC5:
			return static_cast<D3DFORMAT>(MAKEFOURCC('A', 'T', 'I', '2'));
		case Format::Depth32F:
		case Format::Depth24:
			return DepthTexture;
		default:
			return D3DFMT_UNKNOWN;
		}
	}

	Ref<Texture> DX9Device::CreateTexture(const TextureDesc& desc, std::span<const TextureData> data)
	{
		const bool drawn = desc.Use & (TextureUse_Target | TextureUse_Depth | TextureUse_AutoMips);
		auto texture = CreateRef<DX9Texture>();

		texture->Desc = desc;
		texture->Native9 = FormatOf(desc.Format, desc.Use & TextureUse_Target);
		texture->Volatile = drawn || desc.Use & TextureUse_Dynamic;

		if (texture->Native9 == D3DFMT_UNKNOWN || !desc.Width || !desc.Height
			|| (desc.Kind != TextureKind::Flat && desc.Kind != TextureKind::Cube))
			return nullptr;

		texture->Owner = Self;
		Resources.insert(texture.get());
		LiveTextures++;

		if (!texture->Recreate())
			return nullptr;
		if (texture->Volatile)
			Volatiles.insert(texture.get());

		const uint32_t faces = desc.Kind == TextureKind::Cube ? 6 : 1;
		for (uint32_t mip = 0; mip < desc.Mips; mip++)
			texture->Bytes +=
				FormatInfo::Size(desc.Format, std::max(1u, desc.Width >> mip), std::max(1u, desc.Height >> mip))
				* faces;

		LiveTextureBytes += texture->Bytes;
		if (data.size() == static_cast<size_t>(faces) * desc.Mips && !drawn)
		{
			for (uint32_t face = 0; face < faces; face++)
			{
				for (uint32_t mip = 0; mip < desc.Mips; mip++)
					UpdateTexture(*texture, mip, face, data[face * desc.Mips + mip], nullptr);
			}
		}
		return texture;
	}

	void DX9Device::UpdateTexture(Texture& texture, uint32_t mip, uint32_t layer, const TextureData& data,
		const Rect* area)
	{
		auto& target = static_cast<DX9Texture&>(texture);
		if (!target.Resource || !data.Data || mip >= texture.Desc.Mips)
			return;

		const Rect whole = { 0, 0, static_cast<int>(std::max(1u, texture.Desc.Width >> mip)),
			static_cast<int>(std::max(1u, texture.Desc.Height >> mip)) };
		const Rect& part = area ? *area : whole;
		const RECT rect = { part.X, part.Y, part.X + part.Width, part.Y + part.Height };
		const RECT* where = area ? &rect : nullptr;
		const DWORD flags = texture.Desc.Use & TextureUse_Dynamic && !area ? D3DLOCK_DISCARD : 0;

		D3DLOCKED_RECT locked = {};
		HRESULT result = E_FAIL;
		auto* cube = texture.Desc.Kind == TextureKind::Cube ? static_cast<IDirect3DCubeTexture9*>(target.Resource.Get())
															: nullptr;
		auto* flat = cube ? nullptr : static_cast<IDirect3DTexture9*>(target.Resource.Get());

		if (cube)
			result = cube->LockRect(static_cast<D3DCUBEMAP_FACES>(layer), mip, &locked, where, flags);
		else
			result = flat->LockRect(mip, &locked, where, flags);
		if (FAILED(result))
			return;

		const Format format = texture.Desc.Format;
		const uint32_t rows = FormatInfo::Rows(format, static_cast<uint32_t>(part.Height));
		const uint32_t bytes = std::min(FormatInfo::Pitch(format, static_cast<uint32_t>(part.Width)), data.Pitch);
		const bool swap = format == Format::RGBA8 && target.Native9 == D3DFMT_A8R8G8B8;

		for (uint32_t y = 0; y < rows; y++)
		{
			const uint8_t* source = static_cast<const uint8_t*>(data.Data) + static_cast<size_t>(y) * data.Pitch;
			uint8_t* row = static_cast<uint8_t*>(locked.pBits) + static_cast<size_t>(y) * locked.Pitch;

			std::memcpy(row, source, bytes);
			for (uint32_t x = 0; swap && x + 3 < bytes; x += 4)
				std::swap(row[x], row[x + 2]);

			// ATI2 stores the two halves of a BC5 block the other way round.
			for (uint32_t x = 0; format == Format::BC5 && x + 15 < bytes; x += 16)
				std::swap_ranges(row + x, row + x + 8, row + x + 8);
		}
		if (cube)
			cube->UnlockRect(static_cast<D3DCUBEMAP_FACES>(layer), mip);
		else
			flat->UnlockRect(mip);
	}

	void DX9Device::GenerateMips(Texture& texture)
	{
		if (auto& target = static_cast<DX9Texture&>(texture); target.Resource && texture.Desc.Use & TextureUse_AutoMips)
			target.Resource->GenerateMipSubLevels();
	}

	void DX9Device::Copy(Texture& target, Texture& source)
	{
		const ComPtr<IDirect3DSurface9> from = static_cast<DX9Texture&>(source).Level(0, 0);
		const ComPtr<IDirect3DSurface9> to = static_cast<DX9Texture&>(target).Level(0, 0);

		if (from && to)
			Handle->StretchRect(from.Get(), nullptr, to.Get(), nullptr, D3DTEXF_NONE);
	}
}
