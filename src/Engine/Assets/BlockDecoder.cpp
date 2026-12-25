#include "BlockDecoder.hpp"

namespace IzEngine::Assets
{
	struct Mode7
	{
		uint8_t Subsets, Partition, Rotation, IndexSelection, Color, Alpha, EndpointP, SharedP, Index, Index2;
	};

	static constexpr Mode7 Modes[8] = {
		{ 3, 4, 0, 0, 4, 0, 1, 0, 3, 0 },
		{ 2, 6, 0, 0, 6, 0, 0, 1, 3, 0 },
		{ 3, 6, 0, 0, 5, 0, 0, 0, 2, 0 },
		{ 2, 6, 0, 0, 7, 0, 1, 0, 2, 0 },
		{ 1, 0, 2, 1, 5, 6, 0, 0, 2, 3 },
		{ 1, 0, 2, 0, 7, 8, 0, 0, 2, 2 },
		{ 1, 0, 0, 0, 7, 7, 1, 0, 4, 0 },
		{ 2, 6, 0, 0, 5, 5, 1, 0, 2, 0 },
	};

	// Two-subset shapes, one bit per texel from the first.
	static constexpr uint16_t Shapes2[64] = { 0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800,
		0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000, 0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100,
		0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c, 0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c,
		0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660, 0x0272, 0x04e4, 0x4e40,
		0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22 };

	// Three-subset shapes, two bits per texel from the first.
	static constexpr uint32_t Shapes3[64] = { 0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050,
		0x5555a0a0, 0x5a5a5050, 0xaa550000, 0xaa555500, 0xaaaa5500, 0x90909090, 0x94949494, 0xa4a4a4a4, 0xa9a59450,
		0x2a0a4250, 0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454, 0x6a6a4040, 0xa4a45000, 0x1a1a0500,
		0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400, 0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200, 0xa9a58000,
		0x5090a0a8, 0xa8a09050, 0x24242424, 0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50, 0x500aa550, 0xaaaa4444,
		0x66660000, 0xa5a0a5a0, 0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600, 0xaa444444, 0x54a854a8, 0x95809580,
		0x96969600, 0xa85454a8, 0x80959580, 0xaa141414, 0x96960000, 0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000,
		0x40804080, 0xa9a8a9a8, 0xaaaaaa44, 0x2a4a5254 };

	static constexpr uint8_t Anchor2[64] = { 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8,
		2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2, 15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15,
		15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15 };
	static constexpr uint8_t Anchor3a[64] = { 3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3, 3, 3, 8, 15, 3, 3, 6,
		10, 5, 8, 8, 6, 8, 5, 15, 15, 8, 15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5, 5, 8, 5, 10,
		5, 10, 8, 13, 15, 12, 3, 3 };
	static constexpr uint8_t Anchor3b[64] = { 15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3,
		15, 8, 15, 8, 3, 15, 6, 10, 15, 15, 10, 8, 15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15, 3, 6, 6, 8, 15, 3, 15, 15,
		15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8 };

	static constexpr uint8_t Weights2[4] = { 0, 21, 43, 64 };
	static constexpr uint8_t Weights3[8] = { 0, 9, 18, 27, 37, 46, 55, 64 };
	static constexpr uint8_t Weights4[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

	class Bits
	{
	public:
		explicit Bits(const uint8_t* data) : Data(data) { }

		uint32_t Take(uint32_t count)
		{
			uint32_t value = 0;
			for (uint32_t i = 0; i < count; i++, At++)
				value |= static_cast<uint32_t>(Data[At >> 3] >> (At & 7) & 1) << i;
			return value;
		}

	private:
		const uint8_t* Data;
		uint32_t At = 0;
	};

	static uint8_t Widen(uint32_t value, uint32_t bits)
	{
		value <<= 8 - bits;
		return static_cast<uint8_t>(value | value >> bits);
	}

	static uint8_t Mix(uint8_t a, uint8_t b, uint32_t index, uint32_t bits)
	{
		const uint32_t weight = bits == 2 ? Weights2[index] : bits == 3 ? Weights3[index] : Weights4[index];
		return static_cast<uint8_t>((a * (64 - weight) + b * weight + 32) >> 6);
	}

	static void DecodeBlock(const uint8_t* block, uint8_t out[16][4])
	{
		uint32_t number = 0;
		while (number < 8 && !(block[0] >> number & 1))
			number++;
		if (number == 8)
		{
			std::memset(out, 0, 64);
			return;
		}
		const Mode7& mode = Modes[number];
		Bits bits(block);

		bits.Take(number + 1);
		const uint32_t shape = bits.Take(mode.Partition);
		const uint32_t rotation = bits.Take(mode.Rotation);
		const uint32_t selection = bits.Take(mode.IndexSelection);

		uint32_t ends[6][4] = {};
		const uint32_t count = mode.Subsets * 2u;

		for (uint32_t channel = 0; channel < 3; channel++)
		{
			for (uint32_t i = 0; i < count; i++)
				ends[i][channel] = bits.Take(mode.Color);
		}
		for (uint32_t i = 0; i < count && mode.Alpha; i++)
			ends[i][3] = bits.Take(mode.Alpha);

		uint32_t colorBits = mode.Color;
		uint32_t alphaBits = mode.Alpha;

		if (mode.EndpointP || mode.SharedP)
		{
			uint32_t extra[6] = {};
			for (uint32_t i = 0; i < count; i++)
				extra[i] = mode.SharedP && i % 2 ? extra[i - 1] : bits.Take(1);

			for (uint32_t i = 0; i < count; i++)
			{
				for (uint32_t channel = 0; channel < 4; channel++)
					ends[i][channel] = ends[i][channel] << 1 | extra[i];
			}
			colorBits++;
			alphaBits += alphaBits ? 1 : 0;
		}
		uint8_t colors[6][4];
		for (uint32_t i = 0; i < count; i++)
		{
			for (uint32_t channel = 0; channel < 3; channel++)
				colors[i][channel] = Widen(ends[i][channel], colorBits);
			colors[i][3] = alphaBits ? Widen(ends[i][3], alphaBits) : 255;
		}
		uint32_t subsets[16] = {};
		for (uint32_t i = 0; i < 16; i++)
			subsets[i] = mode.Subsets == 2 ? Shapes2[shape] >> i & 1
				: mode.Subsets == 3		   ? Shapes3[shape] >> i * 2 & 3
										   : 0;

		uint32_t first[16] = {};
		uint32_t second[16] = {};

		for (uint32_t i = 0; i < 16; i++)
		{
			const bool anchor = i == 0 || (mode.Subsets == 2 && i == Anchor2[shape])
				|| (mode.Subsets == 3 && (i == Anchor3a[shape] || i == Anchor3b[shape]));
			first[i] = bits.Take(mode.Index - (anchor ? 1u : 0u));
		}
		for (uint32_t i = 0; i < 16 && mode.Index2; i++)
			second[i] = bits.Take(mode.Index2 - (i == 0 ? 1u : 0u));

		for (uint32_t i = 0; i < 16; i++)
		{
			const uint8_t* a = colors[subsets[i] * 2];
			const uint8_t* b = colors[subsets[i] * 2 + 1];
			uint32_t colorIndex = first[i];
			uint32_t colorWidth = mode.Index;
			uint32_t alphaIndex = mode.Index2 ? second[i] : first[i];
			uint32_t alphaWidth = mode.Index2 ? mode.Index2 : mode.Index;

			if (selection)
			{
				std::swap(colorIndex, alphaIndex);
				std::swap(colorWidth, alphaWidth);
			}
			for (uint32_t channel = 0; channel < 3; channel++)
				out[i][channel] = Mix(a[channel], b[channel], colorIndex, colorWidth);

			out[i][3] = Mix(a[3], b[3], alphaIndex, alphaWidth);
			if (rotation)
				std::swap(out[i][3], out[i][rotation - 1]);
		}
	}

	// Two 5:6:5 colors and two bits a texel. Only BC1 has the short palette, whose last color is a hole.
	static void DecodeColors(const uint8_t* block, uint8_t (&out)[16][4], bool holes)
	{
		const uint32_t ends[2] = { block[0] | static_cast<uint32_t>(block[1]) << 8,
			block[2] | static_cast<uint32_t>(block[3]) << 8 };
		uint32_t palette[4][4] = {};

		for (size_t i = 0; i < 2; i++)
		{
			const uint32_t red = ends[i] >> 11;
			const uint32_t green = ends[i] >> 5 & 63;
			const uint32_t blue = ends[i] & 31;

			palette[i][0] = red << 3 | red >> 2;
			palette[i][1] = green << 2 | green >> 4;
			palette[i][2] = blue << 3 | blue >> 2;
		}
		const bool shorter = holes && ends[0] <= ends[1];
		for (size_t channel = 0; channel < 3; channel++)
		{
			const uint32_t a = palette[0][channel];
			const uint32_t b = palette[1][channel];

			palette[2][channel] = shorter ? (a + b + 1) / 2 : (2 * a + b + 1) / 3;
			palette[3][channel] = shorter ? 0 : (a + 2 * b + 1) / 3;
		}
		for (size_t i = 0; i < 4; i++)
			palette[i][3] = shorter && i == 3 ? 0 : 255;

		for (size_t i = 0; i < 16; i++)
		{
			const uint32_t index = block[4 + i / 4] >> i % 4 * 2 & 3;
			for (size_t channel = 0; channel < 4; channel++)
				out[i][channel] = static_cast<uint8_t>(palette[index][channel]);
		}
	}

	// Two ends and three bits a texel: the alpha of BC3, and each channel of BC4 and BC5.
	static void DecodeChannel(const uint8_t* block, uint8_t (&out)[16][4], size_t channel)
	{
		const uint32_t a = block[0];
		const uint32_t b = block[1];
		uint32_t palette[8] = { a, b, 0, 0, 0, 0, 0, 255 };
		const uint32_t steps = a > b ? 7 : 5;

		for (uint32_t i = 1; i < steps; i++)
			palette[i + 1] = ((steps - i) * a + i * b + steps / 2) / steps;

		uint64_t indices = 0;
		for (size_t i = 0; i < 6; i++)
			indices |= static_cast<uint64_t>(block[2 + i]) << i * 8;

		for (size_t i = 0; i < 16; i++)
			out[i][channel] = static_cast<uint8_t>(palette[indices >> i * 3 & 7]);
	}

	static void DecodeBlock(RHI::Format format, const uint8_t* block, uint8_t (&out)[16][4])
	{
		switch (format)
		{
		case RHI::Format::BC1:
			DecodeColors(block, out, true);
			break;
		case RHI::Format::BC2:
			DecodeColors(block + 8, out, false);
			for (size_t i = 0; i < 16; i++)
				out[i][3] = static_cast<uint8_t>((block[i / 2] >> i % 2 * 4 & 15) * 17);
			break;
		case RHI::Format::BC3:
			DecodeColors(block + 8, out, false);
			DecodeChannel(block, out, 3);
			break;
		case RHI::Format::BC4:
		case RHI::Format::BC5:
			for (uint8_t (&texel)[4] : out)
			{
				std::ranges::fill(texel, uint8_t(0));
				texel[3] = 255;
			}
			DecodeChannel(block, out, 0);
			if (format == RHI::Format::BC5)
				DecodeChannel(block + 8, out, 1);
			break;
		default:
			DecodeBlock(block, out);
			break;
		}
	}

	bool BlockDecoder::Knows(RHI::Format format)
	{
		return RHI::FormatInfo::IsBlock(format) && format != RHI::Format::BC6H;
	}

	std::vector<uint8_t> BlockDecoder::Decode(RHI::Format format, std::span<const uint8_t> data, uint32_t width,
		uint32_t height)
	{
		std::vector<uint8_t> out(static_cast<size_t>(width) * height * 4);
		const uint32_t across = (width + 3) / 4;
		const uint32_t down = (height + 3) / 4;
		const uint32_t bytes = RHI::FormatInfo::Bytes(format);

		if (!Knows(format) || data.size() < static_cast<size_t>(across) * down * bytes)
			return out;

		for (uint32_t by = 0; by < down; by++)
		{
			for (uint32_t bx = 0; bx < across; bx++)
			{
				uint8_t texels[16][4];
				DecodeBlock(format, data.data() + (static_cast<size_t>(by) * across + bx) * bytes, texels);
				for (uint32_t i = 0; i < 16; i++)
				{
					const uint32_t x = bx * 4 + i % 4;
					const uint32_t y = by * 4 + i / 4;

					if (x < width && y < height)
						std::memcpy(&out[(static_cast<size_t>(y) * width + x) * 4], texels[i], 4);
				}
			}
		}
		return out;
	}

	bool BlockDecoder::Unpack(Texture& texture)
	{
		std::string error;
		if (!Knows(texture.Format) || !texture.Validate(error))
			return false;

		const std::span<const uint8_t> from = texture.Data;
		const uint32_t faces = texture.Shape == RHI::TextureKind::Cube ? 6 : 1;
		std::vector<uint8_t> to;
		size_t at = 0;

		for (uint32_t face = 0; face < faces; face++)
		{
			for (uint32_t mip = 0; mip < texture.Mips; mip++)
			{
				const uint32_t width = std::max(1u, texture.Width >> mip);
				const uint32_t height = std::max(1u, texture.Height >> mip);
				const auto size = static_cast<size_t>(RHI::FormatInfo::Size(texture.Format, width, height));
				const std::vector<uint8_t> level = Decode(texture.Format, from.subspan(at, size), width, height);

				to.insert(to.end(), level.begin(), level.end());
				at += size;
			}
		}
		texture.Data = std::move(to);
		texture.Format = RHI::Format::RGBA8;
		texture.Version++;
		return true;
	}
}
