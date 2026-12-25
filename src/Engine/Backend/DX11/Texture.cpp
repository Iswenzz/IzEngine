#include "Texture.hpp"
#include "Device.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::RHI
{
	bool DX11Texture::IsAlive() const
	{
		return !Owner.expired();
	}

	DX11Texture::~DX11Texture()
	{
		const auto owner = Owner.lock();
		if (!owner)
			return;

		owner->LiveTextures--;
		owner->LiveTextureBytes -= Bytes;
	}

	void* DX11Texture::Native() const
	{
		return View.Get();
	}

	DX11Formats DX11Device::Formats(Format format)
	{
		switch (format)
		{
		case Format::R8:
			return { DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8_UNORM };
		case Format::RG8:
			return { DXGI_FORMAT_R8G8_UNORM, DXGI_FORMAT_R8G8_UNORM };
		case Format::RGBA8:
			return { DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM };
		case Format::BGRA8:
			return { DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM };
		case Format::RGB10A2:
			return { DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R10G10B10A2_UNORM };
		case Format::RG11B10F:
			return { DXGI_FORMAT_R11G11B10_FLOAT, DXGI_FORMAT_R11G11B10_FLOAT };
		case Format::R16F:
			return { DXGI_FORMAT_R16_FLOAT, DXGI_FORMAT_R16_FLOAT };
		case Format::RG16F:
			return { DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R16G16_FLOAT };
		case Format::RGBA16F:
			return { DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT };
		case Format::R32F:
			return { DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32_FLOAT };
		case Format::RG32F:
			return { DXGI_FORMAT_R32G32_FLOAT, DXGI_FORMAT_R32G32_FLOAT };
		case Format::RGB32F:
			return { DXGI_FORMAT_R32G32B32_FLOAT, DXGI_FORMAT_R32G32B32_FLOAT };
		case Format::RGBA32F:
			return { DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT };
		case Format::R32U:
			return { DXGI_FORMAT_R32_UINT, DXGI_FORMAT_R32_UINT };
		case Format::RGBA8U:
			return { DXGI_FORMAT_R8G8B8A8_UINT, DXGI_FORMAT_R8G8B8A8_UINT };
		case Format::RGBA16U:
			return { DXGI_FORMAT_R16G16B16A16_UINT, DXGI_FORMAT_R16G16B16A16_UINT };
		case Format::BC1:
			return { DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC1_UNORM };
		case Format::BC2:
			return { DXGI_FORMAT_BC2_UNORM, DXGI_FORMAT_BC2_UNORM };
		case Format::BC3:
			return { DXGI_FORMAT_BC3_UNORM, DXGI_FORMAT_BC3_UNORM };
		case Format::BC4:
			return { DXGI_FORMAT_BC4_UNORM, DXGI_FORMAT_BC4_UNORM };
		case Format::BC5:
			return { DXGI_FORMAT_BC5_UNORM, DXGI_FORMAT_BC5_UNORM };
		case Format::BC6H:
			return { DXGI_FORMAT_BC6H_UF16, DXGI_FORMAT_BC6H_UF16 };
		case Format::BC7:
			return { DXGI_FORMAT_BC7_UNORM, DXGI_FORMAT_BC7_UNORM };
		case Format::Depth32F:
			return { DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_D32_FLOAT };
		case Format::Depth24:
			return { DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_R24_UNORM_X8_TYPELESS, DXGI_FORMAT_D24_UNORM_S8_UINT };
		default:
			return {};
		}
	}

	Ref<Texture> DX11Device::CreateTexture(const TextureDesc& desc, std::span<const TextureData> data)
	{
		const DX11Formats formats = Formats(desc.Format);
		if (formats.Resource == DXGI_FORMAT_UNKNOWN || !desc.Width || !desc.Height || !desc.Layers || !desc.Mips)
			return nullptr;

		auto texture = CreateRef<DX11Texture>();
		texture->Desc = desc;

		const bool cube = desc.Kind == TextureKind::Cube || desc.Kind == TextureKind::CubeArray;
		const uint32_t slices = desc.Kind == TextureKind::Volume ? 1 : desc.Layers * (cube ? 6 : 1);
		UINT bind = 0;

		if (desc.Use & TextureUse_Sampled)
			bind |= D3D11_BIND_SHADER_RESOURCE;
		if (desc.Use & TextureUse_Target || desc.Use & TextureUse_AutoMips)
			bind |= D3D11_BIND_RENDER_TARGET;
		if (desc.Use & TextureUse_Depth)
			bind |= D3D11_BIND_DEPTH_STENCIL;
		if (desc.Use & TextureUse_Storage)
			bind |= D3D11_BIND_UNORDERED_ACCESS;

		UINT misc = 0;
		if (cube)
			misc |= D3D11_RESOURCE_MISC_TEXTURECUBE;
		if (desc.Use & TextureUse_AutoMips)
			misc |= D3D11_RESOURCE_MISC_GENERATE_MIPS;

		const DXGI_FORMAT resource = bind & D3D11_BIND_DEPTH_STENCIL ? formats.Resource : formats.View;

		std::vector<D3D11_SUBRESOURCE_DATA> initial(data.size());
		for (size_t i = 0; i < data.size(); i++)
			initial[i] = { data[i].Data, data[i].Pitch, data[i].Size };

		const D3D11_SUBRESOURCE_DATA* first =
			initial.size() == static_cast<size_t>(slices) * desc.Mips ? initial.data() : nullptr;

		HRESULT result = S_OK;
		if (desc.Kind == TextureKind::Volume)
		{
			const CD3D11_TEXTURE3D_DESC info(resource, desc.Width, desc.Height, desc.Layers, desc.Mips, bind,
				D3D11_USAGE_DEFAULT, 0, misc);
			Com<ID3D11Texture3D> volume;

			result = Handle->CreateTexture3D(&info, first, &volume);
			texture->Resource = volume;
		}
		else
		{
			const CD3D11_TEXTURE2D_DESC info(resource, desc.Width, desc.Height, slices, desc.Mips, bind,
				D3D11_USAGE_DEFAULT, 0, 1, 0, misc);
			Com<ID3D11Texture2D> flat;

			result = Handle->CreateTexture2D(&info, first, &flat);
			texture->Resource = flat;
		}
		if (FAILED(result))
		{
			Log::WriteLine(Channel::Error, "DX11: texture {} ({}x{}) failed ({:#x})", desc.Name, desc.Width,
				desc.Height, static_cast<uint32_t>(result));
			return nullptr;
		}
		NameObject(texture->Resource.Get(), desc.Name);

		if (bind & D3D11_BIND_SHADER_RESOURCE)
		{
			D3D11_SHADER_RESOURCE_VIEW_DESC view = {};
			view.Format = formats.View;
			switch (desc.Kind)
			{
			case TextureKind::Flat:
				view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
				view.Texture2D = { 0, desc.Mips };
				break;
			case TextureKind::Array:
				view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
				view.Texture2DArray = { 0, desc.Mips, 0, slices };
				break;
			case TextureKind::Cube:
				view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
				view.TextureCube = { 0, desc.Mips };
				break;
			case TextureKind::CubeArray:
				view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
				view.TextureCubeArray = { 0, desc.Mips, 0, desc.Layers };
				break;
			case TextureKind::Volume:
				view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
				view.Texture3D = { 0, desc.Mips };
				break;
			}
			Handle->CreateShaderResourceView(texture->Resource.Get(), &view, &texture->View);
		}
		if (desc.Use & TextureUse_Target)
		{
			texture->Targets.resize(static_cast<size_t>(slices) * desc.Mips);
			for (uint32_t slice = 0; slice < slices; slice++)
			{
				for (uint32_t mip = 0; mip < desc.Mips; mip++)
				{
					D3D11_RENDER_TARGET_VIEW_DESC view = {};
					view.Format = formats.View;
					view.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
					view.Texture2DArray = { mip, slice, 1 };

					if (slices == 1)
					{
						view.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
						view.Texture2D = { mip };
					}
					Handle->CreateRenderTargetView(texture->Resource.Get(), &view,
						&texture->Targets[slice * desc.Mips + mip]);
				}
			}
		}
		if (desc.Use & TextureUse_Depth)
		{
			texture->Depths.resize(slices);
			for (uint32_t slice = 0; slice < slices; slice++)
			{
				D3D11_DEPTH_STENCIL_VIEW_DESC view = {};
				view.Format = formats.Depth;
				view.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
				view.Texture2DArray = { 0, slice, 1 };

				if (slices == 1)
				{
					view.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
					view.Texture2D = { 0 };
				}
				Handle->CreateDepthStencilView(texture->Resource.Get(), &view, &texture->Depths[slice]);
			}
		}
		if (desc.Use & TextureUse_Storage)
		{
			texture->Storages.resize(desc.Mips);
			for (uint32_t mip = 0; mip < desc.Mips; mip++)
			{
				D3D11_UNORDERED_ACCESS_VIEW_DESC view = {};
				view.Format = formats.View;
				if (desc.Kind == TextureKind::Volume)
				{
					view.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE3D;
					view.Texture3D = { mip, 0, std::max(1u, desc.Layers >> mip) };
				}
				else if (slices > 1)
				{
					view.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
					view.Texture2DArray = { mip, 0, slices };
				}
				else
				{
					view.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
					view.Texture2D = { mip };
				}
				Handle->CreateUnorderedAccessView(texture->Resource.Get(), &view, &texture->Storages[mip]);
			}
		}
		for (uint32_t mip = 0; mip < desc.Mips; mip++)
			texture->Bytes +=
				FormatInfo::Size(desc.Format, std::max(1u, desc.Width >> mip), std::max(1u, desc.Height >> mip))
				* (desc.Kind == TextureKind::Volume ? std::max(1u, desc.Layers >> mip) : slices);

		texture->Owner = Self;
		LiveTextures++;
		LiveTextureBytes += texture->Bytes;
		return texture;
	}

	void DX11Device::UpdateTexture(Texture& texture, uint32_t mip, uint32_t layer, const TextureData& data,
		const Rect* area)
	{
		if (mip >= texture.Desc.Mips)
			return;

		D3D11_BOX box = {};
		if (area)
			box = CD3D11_BOX(area->X, area->Y, 0, area->X + area->Width, area->Y + area->Height, 1);
		Context->UpdateSubresource(static_cast<DX11Texture&>(texture).Resource.Get(),
			D3D11CalcSubresource(mip, layer, texture.Desc.Mips), area ? &box : nullptr, data.Data, data.Pitch, data.Size);
	}

	void DX11Device::GenerateMips(Texture& texture)
	{
		auto& target = static_cast<DX11Texture&>(texture);
		if (target.View && texture.Desc.Use & TextureUse_AutoMips)
			Context->GenerateMips(target.View.Get());
	}

	void DX11Device::Copy(Texture& target, Texture& source)
	{
		Context->CopyResource(static_cast<DX11Texture&>(target).Resource.Get(),
			static_cast<DX11Texture&>(source).Resource.Get());
	}
}
