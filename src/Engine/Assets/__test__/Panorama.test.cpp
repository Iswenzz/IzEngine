#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/Panorama.hpp"

#include <glm/gtc/packing.hpp>

using namespace IzEngine;
using namespace IzEngine::Assets;

static Panorama Sky(uint32_t height, const std::function<vec3(const vec3& direction)>& color)
{
	Panorama picture;
	picture.Width = height * 2;
	picture.Height = height;
	for (uint32_t y = 0; y < height; y++)
	{
		for (uint32_t x = 0; x < height * 2; x++)
			picture.Pixels.push_back(
				color(picture.Direction(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f)));
	}
	return picture;
}

static float Around(const Panorama& picture)
{
	float total = 0.0f;
	for (uint32_t y = 0; y < picture.Height; y++)
		total += picture.SolidAngle(y) * static_cast<float>(picture.Width);
	return total;
}

TEST(Panorama, CoversTheWholeSphere)
{
	EXPECT_NEAR(Around(Sky(64, [](const vec3&) { return vec3(1.0f); })), 4.0f * glm::pi<float>(), 0.01f);

	const Panorama picture = Sky(64, [](const vec3& direction) { return direction * 0.5f + 0.5f; });
	for (const vec3& way : { vec3(0, 0, -1), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, -1, 0), vec3(-0.6f, 0.0f, 0.8f) })
		EXPECT_LT(glm::distance(picture.Sample(way) * 2.0f - 1.0f, way), 0.06f);
}

// The renderer mirrors x when it reads a cube.
TEST(Panorama, MakesACubeThatLooksTheSameWay)
{
	const Ref<Texture> cube = Sky(128, [](const vec3& direction) { return direction * 0.5f + 0.5f; }).Cube();
	std::string error;
	ASSERT_TRUE(cube->Validate(error)) << error;
	EXPECT_EQ(cube->Width, 64u);
	EXPECT_EQ(cube->Mips, 7u);
	EXPECT_TRUE(cube->Linear);

	static constexpr vec3 seen[] = { { -1, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	const size_t face = cube->Data.size() / 6;
	for (size_t i = 0; i < 6; i++)
	{
		uint64_t half = 0;
		std::memcpy(&half, cube->Data.data() + face * i + (32 * 64 + 32) * 8, 8);
		EXPECT_LT(glm::distance(vec3(glm::unpackHalf4x16(half)) * 2.0f - 1.0f, seen[i]), 0.1f) << i;

		std::memcpy(&half, cube->Data.data() + face * (i + 1) - 8, 8);
		EXPECT_LT(glm::distance(vec3(glm::unpackHalf4x16(half)) * 2.0f - 1.0f, seen[i]), 0.6f) << "last mip " << i;
	}
}

TEST(Panorama, TakesTheSunOutAndKeepsItsLight)
{
	const vec3 to = glm::normalize(vec3(0.4f, 0.7f, -0.3f));
	const auto look = [&](const vec3& direction)
	{ return glm::dot(direction, to) > std::cos(glm::radians(1.0f)) ? vec3(4000.0f, 3000.0f, 2000.0f) : vec3(0.5f); };
	Panorama picture = Sky(512, look);

	const std::optional<PanoramaSun> sun = picture.TakeSun();
	ASSERT_TRUE(sun);
	EXPECT_GT(glm::dot(sun->Direction, to), 0.9999f);

	// A disc of one degree is 0.000957 of a sphere's radius squared.
	EXPECT_NEAR(sun->Intensity, 4000.0f * 0.000957f / glm::pi<float>(), 0.06f);
	EXPECT_NEAR(sun->Color.y, 0.75f, 0.01f);
	EXPECT_NEAR(sun->Color.z, 0.5f, 0.01f);
	EXPECT_LT(std::ranges::max(picture.Pixels | std::views::transform([](const vec3& pixel) { return pixel.x; })),
		30.0f);
	EXPECT_FALSE(picture.TakeSun());
}

TEST(Panorama, FindsNoSunWhereThereIsNone)
{
	EXPECT_FALSE(Sky(128, [](const vec3& direction) { return vec3(0.6f + direction.y * 0.3f); }).TakeSun());
	EXPECT_FALSE(Sky(128, [](const vec3&) { return vec3(0.0f); }).TakeSun());

	// A lamp of a studio is bright, but large.
	EXPECT_FALSE(Sky(128, [](const vec3& direction) { return vec3(direction.x > 0.95f ? 60.0f : 0.1f); }).TakeSun());
}

TEST(Panorama, RefusesOtherFiles)
{
	std::string error;
	const std::vector<uint8_t> nothing(64, 7);
	EXPECT_FALSE(Panorama::Decode(nothing, error));
	EXPECT_FALSE(Panorama::Decode({}, error));

	const std::string square = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n\x80\x80\x80\x81";
	EXPECT_FALSE(Panorama::Decode({ reinterpret_cast<const uint8_t*>(square.data()), square.size() }, error));
	EXPECT_TRUE(error.contains("twice as wide")) << error;
}
