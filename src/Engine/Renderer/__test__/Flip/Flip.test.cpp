#include "Flip.hpp"

#include "Engine/Core/Tests/Base.hpp"

using namespace IzEngine;

constexpr int Side = 32;

static FlipPicture Grey(float value, int side = Side)
{
	FlipPicture picture = { side, side };
	picture.Values.assign(picture.Row() * static_cast<size_t>(side), value);
	return picture;
}

TEST(FlipTest, FindsNothingInTheSamePicture)
{
	const FlipResult result = Flip::Compare(Grey(0.5f), Grey(0.5f));
	EXPECT_EQ(result.Mean, 0.0f);
	EXPECT_EQ(result.Errors.size(), static_cast<size_t>(Side) * Side);
}

TEST(FlipTest, GrowsWithTheDifference)
{
	const float near = Flip::Compare(Grey(0.5f), Grey(0.52f)).Mean;
	const float far = Flip::Compare(Grey(0.5f), Grey(0.9f)).Mean;

	EXPECT_GT(near, 0.0f);
	EXPECT_GT(far, near);
	EXPECT_GT(Flip::Compare(Grey(0.0f), Grey(1.0f)).Mean, 0.9f);
}

TEST(FlipTest, ShowsWhereTheyDiffer)
{
	FlipPicture test = Grey(0.5f);
	for (size_t i = 0; i < 3; i++)
		test.Values[test.Row() * 4 + 5 * 3 + i] = 1.0f;

	const FlipResult result = Flip::Compare(Grey(0.5f), test);
	const auto worst = std::ranges::max_element(result.Errors);
	EXPECT_EQ(worst - result.Errors.begin(), 4 * Side + 5);
	EXPECT_EQ(result.Errors.back(), 0.0f);
}

TEST(FlipTest, RefusesOtherSizes)
{
	EXPECT_THROW(Flip::Compare(Grey(0.5f), Grey(0.5f, 16)), std::runtime_error);
	EXPECT_THROW(Flip::Shrink(Grey(0.5f), 5), std::runtime_error);
}

TEST(FlipTest, AveragesWhenItShrinks)
{
	FlipPicture picture = Grey(0.0f, 4);
	picture.Values[0] = 1.0f;

	const FlipPicture shrunk = Flip::Shrink(picture, 2);
	EXPECT_EQ(shrunk.Width, 2);
	EXPECT_EQ(shrunk.Values[0], 0.25f);
	EXPECT_EQ(shrunk.Values[1], 0.0f);
}
