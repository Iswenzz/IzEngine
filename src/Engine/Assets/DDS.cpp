#include "DDS.hpp"

namespace IzEngine::Assets
{
	constexpr uint32_t FourCC(const char (&name)[5])
	{
		return static_cast<uint32_t>(name[0]) | static_cast<uint32_t>(name[1]) << 8
			| static_cast<uint32_t>(name[2]) << 16 | static_cast<uint32_t>(name[3]) << 24;
	}

	constexpr uint32_t Magic = FourCC("DDS ");

	struct DDSHeader
	{
		uint32_t Magic;
		uint32_t Size;
		uint32_t Flags;
		uint32_t Height;
		uint32_t Width;
		uint32_t Pitch;
		uint32_t Depth;
		uint32_t Mips;
		uint32_t Reserved[11];
		uint32_t FormatSize;
		uint32_t FormatFlags;
		uint32_t Code;
		uint32_t Bits;
		uint32_t Masks[4];
		uint32_t Caps;
		uint32_t Caps2;
		uint32_t Unused[3];
	};
	static_assert(sizeof(DDSHeader) == 128);

	struct DDSExtension
	{
		uint32_t Format;
		uint32_t Dimension;
		uint32_t Misc;
		uint32_t Layers;
		uint32_t Misc2;
	};

	enum DDSFlags : uint32_t
	{
		DDS_AlphaPixels = 0x1,
		DDS_AlphaOnly = 0x2,
		DDS_Luminance = 0x20000,
		DDS_CubeOrVolume = 0x200200,
	};

	static RHI::Format FormatOf(const DDSHeader& header, const DDSExtension& extension)
	{
		switch (header.Code)
		{
		case FourCC("DXT1"):
			return RHI::Format::BC1;
		case FourCC("DXT2"):
		case FourCC("DXT3"):
			return RHI::Format::BC2;
		case FourCC("DXT4"):
		case FourCC("DXT5"):
			return RHI::Format::BC3;
		case FourCC("DX10"):
			break;
		default:
			return RHI::Format::Unknown;
		}
		// DXGI_FORMAT, each with its sRGB twin.
		switch (extension.Format)
		{
		case 28:
		case 29:
			return RHI::Format::RGBA8;
		case 71:
		case 72:
			return RHI::Format::BC1;
		case 74:
		case 75:
			return RHI::Format::BC2;
		case 77:
		case 78:
			return RHI::Format::BC3;
		case 87:
		case 91:
			return RHI::Format::BGRA8;
		case 98:
		case 99:
			return RHI::Format::BC7;
		default:
			return RHI::Format::Unknown;
		}
	}

	static uint8_t Channel(uint32_t pixel, uint32_t mask, uint8_t missing)
	{
		if (!mask)
			return missing;

		const uint32_t largest = mask >> std::countr_zero(mask);
		return static_cast<uint8_t>(((pixel & mask) >> std::countr_zero(mask)) * uint64_t(255) / largest);
	}

	bool DDS::Is(std::span<const uint8_t> file)
	{
		uint32_t magic = 0;
		if (file.size() >= sizeof(magic))
			std::memcpy(&magic, file.data(), sizeof(magic));
		return magic == Magic;
	}

	bool DDS::Decode(std::span<const uint8_t> file, Texture& texture, std::string& error)
	{
		DDSHeader header = {};
		DDSExtension extension = {};

		if (!Is(file) || file.size() < sizeof(header))
		{
			error = "not a DDS file";
			return false;
		}
		std::memcpy(&header, file.data(), sizeof(header));
		file = file.subspan(sizeof(header));

		if (header.Code == FourCC("DX10"))
		{
			if (file.size() < sizeof(extension))
			{
				error = "the picture is cut off";
				return false;
			}
			std::memcpy(&extension, file.data(), sizeof(extension));
			file = file.subspan(sizeof(extension));
		}
		if (header.Caps2 & DDS_CubeOrVolume)
		{
			error = "a DDS file with a cube or a volume";
			return false;
		}
		texture.Width = header.Width;
		texture.Height = header.Height;
		texture.Mips = std::max(header.Mips, 1u);
		texture.Format = FormatOf(header, extension);

		const bool masked = !header.Code && header.Bits >= 8 && header.Bits <= 32 && header.Bits % 8 == 0;
		if (masked)
			texture.Format = RHI::Format::RGBA8;
		if (texture.Format == RHI::Format::Unknown)
		{
			error = std::format("a DDS file of an unknown kind ({:#x}, {} bits)", header.Code, header.Bits);
			return false;
		}
		if (!texture.Width || !texture.Height || texture.Width > 16384 || texture.Height > 16384
			|| texture.Mips > RHI::FormatInfo::MipCount(texture.Width, texture.Height))
		{
			error = std::format("size {}x{} with {} mips", texture.Width, texture.Height, texture.Mips);
			return false;
		}
		uint64_t pixels = 0;
		uint64_t bytes = 0;

		for (uint32_t mip = 0; mip < texture.Mips; mip++)
		{
			const uint32_t width = std::max(1u, texture.Width >> mip);
			const uint32_t height = std::max(1u, texture.Height >> mip);

			pixels += static_cast<uint64_t>(width) * height;
			bytes += RHI::FormatInfo::Size(texture.Format, width, height);
		}
		const uint32_t step = header.Bits / 8;
		if (file.size() < (masked ? pixels * step : bytes))
		{
			error = "the picture is cut off";
			return false;
		}
		if (!masked)
		{
			texture.Data.assign(file.begin(), file.begin() + static_cast<ptrdiff_t>(bytes));
			texture.HasAlpha = texture.Format != RHI::Format::BC1;
			return true;
		}
		const auto& [red, green, blue, alpha] = header.Masks;
		const bool gray = header.FormatFlags & DDS_Luminance;
		const uint32_t opacity = header.FormatFlags & (DDS_AlphaPixels | DDS_AlphaOnly) ? alpha : 0;

		texture.HasAlpha = opacity != 0;
		texture.Data.resize(static_cast<size_t>(pixels) * 4);

		uint8_t* target = texture.Data.data();
		for (uint64_t i = 0; i < pixels; i++, target += 4)
		{
			uint32_t pixel = 0;
			std::memcpy(&pixel, file.data() + i * step, step);
			target[0] = Channel(pixel, red, 0);
			target[1] = Channel(pixel, gray ? red : green, 0);
			target[2] = Channel(pixel, gray ? red : blue, 0);
			target[3] = Channel(pixel, opacity, 255);
		}
		return true;
	}
}
