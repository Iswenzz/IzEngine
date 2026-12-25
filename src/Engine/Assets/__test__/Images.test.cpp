#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/Images.hpp"

#include <random>

using namespace IzEngine::Assets;

static std::vector<uint8_t> Noise(uint32_t width, uint32_t height, bool alpha)
{
	std::mt19937 random(7);
	std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4);

	for (size_t i = 0; i < pixels.size(); i++)
		pixels[i] = !alpha && i % 4 == 3 ? 255 : static_cast<uint8_t>(random());
	return pixels;
}

TEST(Images, PngKeepsEveryPixel)
{
	for (const auto& [width, height] : { std::pair(1u, 1u), { 3u, 5u }, { 64u, 64u }, { 257u, 2u } })
	{
		for (const bool alpha : { false, true })
		{
			const std::vector<uint8_t> pixels = Noise(width, height, alpha);
			std::string error;
			const std::vector<uint8_t> file = Images::EncodePng(pixels, width, height, error);

			ASSERT_FALSE(file.empty()) << error;
			const Ref<Texture> texture = Images::Decode(file, error);
			ASSERT_TRUE(texture) << error;
			EXPECT_EQ(texture->Width, width);
			EXPECT_EQ(texture->Height, height);
			EXPECT_TRUE(std::equal(pixels.begin(), pixels.end(), texture->Data.begin()));
			EXPECT_TRUE(texture->Validate(error)) << error;
			EXPECT_EQ(texture->HasAlpha,
				alpha
					&& std::ranges::any_of(std::views::iota(size_t(0), pixels.size() / 4),
						[&](size_t i) { return pixels[i * 4 + 3] != 255; }));
		}
	}
}

TEST(Images, MipsAreAverages)
{
	const Ref<Texture> texture = Texture::Create();
	texture->Width = 4;
	texture->Height = 2;

	for (int i = 0; i < 8; i++)
		texture->Data.insert(texture->Data.end(), { static_cast<uint8_t>(i * 10), 0, 255, 128 });

	Images::MakeMips(*texture);
	EXPECT_EQ(texture->Mips, 3u);
	ASSERT_EQ(texture->Data.size(), (8u + 2 + 1) * 4);
	EXPECT_EQ(texture->Data[32], (0 + 10 + 40 + 50 + 2) / 4);
	EXPECT_EQ(texture->Data[36], (20 + 30 + 60 + 70 + 2) / 4);
	EXPECT_EQ(texture->Data[40 + 2], 255);
	EXPECT_EQ(texture->Data[40 + 3], 128);
}

TEST(Images, DamagedFilesAreRefused)
{
	std::string error;
	EXPECT_FALSE(Images::Decode({}, error));
	EXPECT_FALSE(error.empty());

	const std::vector<uint8_t> good = Images::EncodePng(Noise(32, 32, true), 32, 32, error);
	std::mt19937 random(3);
	size_t refused = 0;

	for (int i = 0; i < 500; i++)
	{
		std::vector<uint8_t> file = good;
		if (i % 2)
			file.resize(random() % file.size());

		for (int k = 0; k < 4 && !file.empty(); k++)
			file[random() % file.size()] = static_cast<uint8_t>(random());

		const Ref<Texture> texture = Images::Decode(file, error);
		EXPECT_FALSE(texture && file.size() < good.size()) << "a picture cut off at " << file.size();
		if (texture)
			EXPECT_TRUE(texture->Validate(error)) << error;
		else
			refused++;
	}
	EXPECT_GT(refused, 100u);

	std::vector<uint8_t> huge = good;
	for (const size_t at : { 16u, 20u })
		std::fill_n(huge.begin() + static_cast<std::ptrdiff_t>(at), 4, uint8_t(0x7F));
	EXPECT_FALSE(Images::Decode(huge, error));
}
