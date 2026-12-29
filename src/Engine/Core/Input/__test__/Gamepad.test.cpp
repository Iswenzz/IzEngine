#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/Input/Gamepad.hpp"

using namespace IzEngine;

class GamepadTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		Input::Initialize();
	}

	void TearDown() override
	{
		Gamepad::Take({});
		Input::Initialize();
	}

	static void Take(const GamepadState& state)
	{
		Input::Reset();
		Gamepad::Take(state);
	}
};

TEST_F(GamepadTest, HasKeysLikeAnyOther)
{
	Take({ .Held = { Key_GamepadFaceDown }, .RightTrigger = 0.8f });
	EXPECT_TRUE(Input::IsPressed(Key_GamepadFaceDown));
	EXPECT_TRUE(Input::IsPressed(Key_GamepadR2));
	EXPECT_FALSE(Input::IsDown(Key_GamepadL2));

	Take({ .Held = { Key_GamepadFaceDown }, .RightTrigger = 0.2f });
	EXPECT_TRUE(Input::IsDown(Key_GamepadFaceDown));
	EXPECT_FALSE(Input::IsPressed(Key_GamepadFaceDown)) << "holding it is one press";
	EXPECT_TRUE(Input::IsUp(Key_GamepadR2));

	Take({});
	EXPECT_TRUE(Input::IsUp(Key_GamepadFaceDown));
	Take({});
	EXPECT_FALSE(Input::IsUp(Key_GamepadFaceDown));
}

TEST_F(GamepadTest, HasSticksThatRest)
{
	Take({ .LeftStick = vec2(0.1f, -0.12f), .RightStick = vec2(0.0f, 1.0f) });
	EXPECT_EQ(Gamepad::LeftStick, vec2(0.0f)) << "worn sticks do not steer";
	EXPECT_EQ(Gamepad::RightStick, vec2(0.0f, 1.0f));
	EXPECT_TRUE(Input::IsPressed(Key_GamepadRStickUp));

	Take({ .LeftStick = vec2(-0.7f, 0.7f) });
	EXPECT_NEAR(glm::length(Gamepad::LeftStick), 1.0f, 0.02f) << "all the way in every direction";
	EXPECT_TRUE(Input::IsDown(Key_GamepadLStickLeft));
	EXPECT_TRUE(Input::IsUp(Key_GamepadRStickUp));

	Take({ .LeftStick = vec2(0.21f, 0.0f) });
	EXPECT_LT(Gamepad::LeftStick.x, 0.05f) << "no leap where it begins";
	EXPECT_GT(Gamepad::LeftStick.x, 0.0f);
}
