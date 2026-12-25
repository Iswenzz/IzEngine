#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/BlockDecoder.hpp"
#include "Engine/Renderer/Device/Device.hpp"

#include <random>

using namespace IzEngine::RHI;
using IzEngine::Assets::BlockDecoder;

static std::vector<uint8_t> DecodeByCard(Device& device, Format format, const std::vector<uint8_t>& blocks,
	uint32_t size)
{
	const vec2 corners[] = { { -1.0f, 1.0f }, { -1.0f, -3.0f }, { 3.0f, 1.0f } };
	const Ref<Buffer> triangle = device.CreateBuffer({ .Size = sizeof(corners), .Stride = sizeof(vec2) }, corners);
	const TextureData data = { blocks.data(), FormatInfo::Pitch(format, size), static_cast<uint32_t>(blocks.size()) };
	const Ref<Texture> source = device.CreateTexture({ .Format = format, .Width = size, .Height = size }, { &data, 1 });
	const Ref<Texture> target = device.CreateTexture(
		{ .Format = Format::RGBA8, .Width = size, .Height = size, .Use = TextureUse_Sampled | TextureUse_Target });
	const Ref<Program> copy = device.CreateProgram({ .File = "Post.hlsl",
		.Vertex = "ScreenVS",
		.Pixel = "PS",
		.Macros = { { "PASS_COPY" } },
		.Layout = { { "POSITION", 0, Format::RG32F } } });

	EXPECT_TRUE(triangle && source && target && copy) << !!triangle << !!source << !!target << !!copy;
	if (testing::Test::HasFailure())
		return {};

	device.BeginFrame();
	const TargetView view = { target.get() };
	device.SetTargets({ &view, 1 });
	device.SetProgram(copy.get());
	device.SetState({ .Cull = CullMode::None, .DepthTest = false, .DepthWrite = false });
	device.SetTexture(0, source.get(), { Filter::Point, Address::Clamp, Address::Clamp });
	device.SetVertexBuffer(0, triangle.get());
	device.Draw(3);

	const Ref<Readback> back = device.Read(*target);
	device.EndFrame();
	std::vector<uint8_t> pixels;
	EXPECT_TRUE(back && back->Read(pixels, true));
	return pixels;
}

TEST(BlockDecoder, EveryModeMatchesTheSystemsDecoder)
{
	const Scope<Device> device = Device::Create({ .Software = true });
	if (!device)
		GTEST_SKIP() << "this machine has no such device";

	constexpr uint32_t Size = 256;
	std::mt19937 random(11);

	for (int mode = 0; mode <= 8; mode++)
	{
		std::vector<uint8_t> blocks(Size * Size);
		for (uint8_t& byte : blocks)
			byte = static_cast<uint8_t>(random());

		// A block's mode is the number of zero bits it starts with; eight are reserved and decode to nothing.
		for (size_t i = 0; i < blocks.size(); i += 16)
			blocks[i] = static_cast<uint8_t>(mode == 8 ? 0 : (blocks[i] >> mode | 1) << mode);

		const std::vector<uint8_t> expected = DecodeByCard(*device, Format::BC7, blocks, Size);
		ASSERT_EQ(expected.size(), static_cast<size_t>(Size) * Size * 4);
		const std::vector<uint8_t> decoded = BlockDecoder::Decode(Format::BC7, blocks, Size, Size);
		ASSERT_EQ(decoded.size(), expected.size());
		const auto wrong = std::ranges::mismatch(decoded, expected);
		EXPECT_TRUE(wrong.in1 == decoded.end())
			<< "mode " << mode << ", byte " << wrong.in1 - decoded.begin() << ": " << static_cast<int>(*wrong.in1)
			<< " for " << static_cast<int>(*wrong.in2);
	}
}

TEST(BlockDecoder, OddSizesAreCutToFit)
{
	const std::vector<uint8_t> blocks(4 * 16, 0x40);
	EXPECT_EQ(BlockDecoder::Decode(Format::BC7, blocks, 5, 7).size(), 5u * 7 * 4);
	EXPECT_EQ(BlockDecoder::Decode(Format::BC1, std::span(blocks).first(32), 5, 7).size(), 5u * 7 * 4);
	EXPECT_EQ(BlockDecoder::Decode(Format::BC1, std::span(blocks).first(31), 5, 7), std::vector<uint8_t>(5 * 7 * 4));
}

// The older formats let each card round in its own way, by one step.
TEST(BlockDecoder, TheOlderFormatsMatchTheSystemsDecoder)
{
	const Scope<Device> device = Device::Create({ .Software = true });
	if (!device)
		GTEST_SKIP() << "this machine has no such device";

	constexpr uint32_t Size = 256;
	std::mt19937 random(11);

	for (const Format format : { Format::BC1, Format::BC2, Format::BC3, Format::BC4, Format::BC5 })
	{
		std::vector<uint8_t> blocks(FormatInfo::Size(format, Size, Size));
		for (uint8_t& byte : blocks)
			byte = static_cast<uint8_t>(random());

		const std::vector<uint8_t> expected = DecodeByCard(*device, format, blocks, Size);
		const std::vector<uint8_t> decoded = BlockDecoder::Decode(format, blocks, Size, Size);

		ASSERT_EQ(decoded.size(), expected.size());
		int most = 0;
		for (size_t i = 0; i < decoded.size(); i++)
			most = std::max(most, std::abs(decoded[i] - expected[i]));
		EXPECT_LE(most, 1) << "format " << static_cast<int>(format);
	}
}

TEST(BlockDecoder, AWholeTextureIsUnpacked)
{
	const Ref<IzEngine::Assets::Texture> texture = IzEngine::Assets::Texture::Create();
	texture->Shape = TextureKind::Cube;
	texture->Format = Format::BC1;
	texture->Width = texture->Height = 8;
	texture->Mips = 4;

	// A red block is two equal ends and nothing after them.
	for (size_t i = 0; i < 6 * (4 + 1 + 1 + 1); i++)
		texture->Data.insert(texture->Data.end(), { 0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0 });

	texture->Data.insert(texture->Data.end(), 5, 0);
	const uint32_t version = texture->Version;
	ASSERT_TRUE(BlockDecoder::Unpack(*texture));
	std::string error;
	EXPECT_TRUE(texture->Validate(error)) << error;
	EXPECT_EQ(texture->Format, Format::RGBA8);
	EXPECT_GT(texture->Version, version);
	ASSERT_EQ(texture->Data.size(), 6u * (64 + 16 + 4 + 1) * 4);

	for (size_t i = 0; i < texture->Data.size(); i++)
		ASSERT_EQ(texture->Data[i], i % 4 == 0 || i % 4 == 3 ? 255 : 0) << i;
	EXPECT_FALSE(BlockDecoder::Unpack(*texture));
}
