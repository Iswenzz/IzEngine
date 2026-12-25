#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/DDS.hpp"
#include "Engine/Assets/Images.hpp"

using namespace IzEngine;
using namespace IzEngine::Assets;

struct Header
{
	uint32_t Width = 4;
	uint32_t Height = 4;
	uint32_t Mips = 0;
	uint32_t Flags = 0;
	const char* Code = nullptr;
	uint32_t Bits = 0;
	std::array<uint32_t, 4> Masks = {};
	uint32_t Caps2 = 0;
};

static std::vector<uint8_t> File(const Header& header, const std::vector<uint8_t>& pixels)
{
	std::array<uint32_t, 32> words = {};
	std::memcpy(words.data(), "DDS ", 4);
	words[1] = 124;
	words[3] = header.Height;
	words[4] = header.Width;
	words[7] = header.Mips;
	words[19] = 32;
	words[20] = header.Flags;

	if (header.Code)
		std::memcpy(&words[21], header.Code, 4);

	words[22] = header.Bits;
	std::ranges::copy(header.Masks, &words[23]);
	words[28] = header.Caps2;

	std::vector<uint8_t> file(sizeof(words));
	std::memcpy(file.data(), words.data(), sizeof(words));
	file.insert(file.end(), pixels.begin(), pixels.end());
	return file;
}

TEST(DDS, KeepsCompressedPicturesAsTheyAre)
{
	for (const auto& [code, format, bytes] : { std::tuple("DXT1", RHI::Format::BC1, 8u),
			 { "DXT3", RHI::Format::BC2, 16u }, { "DXT5", RHI::Format::BC3, 16u } })
	{
		std::vector<uint8_t> blocks((2 + 1 + 1 + 1) * bytes);
		std::iota(blocks.begin(), blocks.end(), uint8_t(1));
		std::string error;
		const Ref<Texture> texture =
			Images::Decode(File({ .Width = 8, .Height = 4, .Mips = 4, .Code = code }, blocks), error);

		ASSERT_TRUE(texture) << code << ": " << error;
		EXPECT_EQ(texture->Format, format);
		EXPECT_EQ(texture->Mips, 4u);
		EXPECT_EQ(texture->Data, blocks);
		EXPECT_TRUE(texture->Validate(error)) << error;
	}
}

TEST(DDS, ReadsPixelsByTheirMasks)
{
	const std::vector<std::pair<Header, std::vector<uint8_t>>> files = {
		{ { .Width = 1, .Height = 1, .Flags = 1, .Bits = 32, .Masks = { 0xFF0000, 0xFF00, 0xFF, 0xFF000000 } },
			{ 30, 20, 10, 40 } },
		{ { .Width = 1, .Height = 1, .Flags = 1, .Bits = 32, .Masks = { 0xFF, 0xFF00, 0xFF0000, 0xFF000000 } },
			{ 10, 20, 30, 40 } },
	};
	for (const auto& [header, pixels] : files)
	{
		std::string error;
		const Ref<Texture> texture = Images::Decode(File(header, pixels), error);

		ASSERT_TRUE(texture) << error;
		EXPECT_EQ(texture->Data, (std::vector<uint8_t>{ 10, 20, 30, 40 }));
		EXPECT_TRUE(texture->HasAlpha);
	}
	std::string error;
	const Ref<Texture> flat = Images::Decode(
		File({ .Width = 1, .Height = 1, .Bits = 24, .Masks = { 0xFF0000, 0xFF00, 0xFF, 0 } }, { 3, 2, 1 }), error);

	ASSERT_TRUE(flat) << error;
	EXPECT_EQ(flat->Data, (std::vector<uint8_t>{ 1, 2, 3, 255 }));

	const Ref<Texture> small = Images::Decode(
		File({ .Width = 1, .Height = 1, .Bits = 16, .Masks = { 0xF800, 0x7E0, 0x1F, 0 } }, { 0xFF, 0xFF }), error);
	ASSERT_TRUE(small) << error;
	EXPECT_EQ(small->Data, (std::vector<uint8_t>{ 255, 255, 255, 255 }));
}

TEST(DDS, ReadsPicturesOfNothingButAlpha)
{
	std::string error;
	const Ref<Texture> mask = Images::Decode(
		File({ .Width = 1, .Height = 1, .Flags = 2, .Bits = 8, .Masks = { 0, 0, 0, 0xFF } }, { 200 }), error);

	ASSERT_TRUE(mask) << error;
	EXPECT_EQ(mask->Data, (std::vector<uint8_t>{ 0, 0, 0, 200 }));
	EXPECT_TRUE(mask->HasAlpha);
}

TEST(DDS, MakesTheMipsThatAreMissing)
{
	const std::array<uint32_t, 4> masks = { 0xFF, 0xFF00, 0xFF0000, 0 };
	std::string error;
	const std::vector<uint8_t> pixels(2 * 2 * 4, 100);
	const Ref<Texture> made =
		Images::Decode(File({ .Width = 2, .Height = 2, .Bits = 32, .Masks = masks }, pixels), error);

	ASSERT_TRUE(made) << error;
	EXPECT_EQ(made->Mips, 2u);
	EXPECT_EQ(made->Data[16], 100);

	std::vector<uint8_t> two = pixels;
	two.insert(two.end(), { 7, 7, 7, 7 });
	const Ref<Texture> kept =
		Images::Decode(File({ .Width = 2, .Height = 2, .Mips = 2, .Bits = 32, .Masks = masks }, two), error);
	ASSERT_TRUE(kept) << error;
	EXPECT_EQ(kept->Data[16], 7);
}

TEST(DDS, RefusesWhatItCannotRead)
{
	const std::vector<uint8_t> block(16, 0);
	const std::vector<std::vector<uint8_t>> files = {
		File({ .Code = "DXT5" }, { 1, 2, 3 }),
		File({ .Code = "WHAT" }, block),
		File({ .Width = 0, .Code = "DXT5" }, block),
		File({ .Width = 1u << 30, .Height = 1u << 30, .Code = "DXT5" }, block),
		File({ .Mips = 9, .Code = "DXT5" }, block),
		File({ .Code = "DXT5", .Caps2 = 0x200 }, block),
		File({ .Code = "DX10" }, {}),
		{ 'D', 'D', 'S', ' ' },
	};
	for (const std::vector<uint8_t>& file : files)
	{
		std::string error;
		EXPECT_FALSE(Images::Decode(file, error));
		EXPECT_FALSE(error.empty());
	}
}
