#include "Types.hpp"

namespace IzEngine::RHI
{
	bool FormatInfo::IsBlock(Format format)
	{
		return format >= Format::BC1 && format <= Format::BC7;
	}

	bool FormatInfo::IsDepth(Format format)
	{
		return format == Format::Depth32F || format == Format::Depth24;
	}

	// Bytes of a pixel, or of a 4x4 block for the compressed formats.
	uint32_t FormatInfo::Bytes(Format format)
	{
		switch (format)
		{
		case Format::R8:
			return 1;
		case Format::RG8:
		case Format::R16F:
			return 2;
		case Format::RGBA16F:
		case Format::RG32F:
		case Format::RGBA16U:
		case Format::BC1:
		case Format::BC4:
			return 8;
		case Format::RGB32F:
			return 12;
		case Format::RGBA32F:
		case Format::BC2:
		case Format::BC3:
		case Format::BC5:
		case Format::BC6H:
		case Format::BC7:
			return 16;
		case Format::Unknown:
		case Format::Count:
			return 0;
		default:
			return 4;
		}
	}

	uint32_t FormatInfo::Pitch(Format format, uint32_t width)
	{
		return IsBlock(format) ? std::max(1u, (width + 3) / 4) * Bytes(format) : width * Bytes(format);
	}

	uint32_t FormatInfo::Rows(Format format, uint32_t height)
	{
		return IsBlock(format) ? std::max(1u, (height + 3) / 4) : height;
	}

	uint64_t FormatInfo::Size(Format format, uint32_t width, uint32_t height)
	{
		return static_cast<uint64_t>(Pitch(format, width)) * Rows(format, height);
	}

	uint32_t FormatInfo::MipCount(uint32_t width, uint32_t height)
	{
		return static_cast<uint32_t>(std::bit_width(std::max({ width, height, 1u })));
	}
}
