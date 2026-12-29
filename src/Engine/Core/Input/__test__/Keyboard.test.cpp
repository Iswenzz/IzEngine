#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/Input/Input.hpp"

using namespace IzEngine;

class KeyboardTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		Input::Initialize();
	}
};

TEST_F(KeyboardTest, HasOneKeyInEachPlace)
{
	std::set<InputEnum> keys;
	for (int place = Key_A; place <= Key_Z; place++)
	{
		const InputEnum key = Input::AtPlace(static_cast<InputEnum>(place));
		EXPECT_NE(key, Input_None);
		EXPECT_TRUE(keys.insert(key).second) << Input::GetName(key) << " is in two places";
	}
}

TEST_F(KeyboardTest, KnowsWhatLiesInTheSamePlaceEverywhere)
{
	for (const InputEnum key : { Input_None, Key_Space, Key_UpArrow, Key_Shift, Key_F1, Button_Left, Key_GamepadStart })
		EXPECT_EQ(Input::AtPlace(key), key);
}

TEST_F(KeyboardTest, NamesTheKeysThatAreThere)
{
	EXPECT_EQ(Input::NamesAt({ Key_W, Key_Space }),
		std::string(Input::GetName(Input::AtPlace(Key_W))) + " " + Input::GetName(Key_Space));
	EXPECT_EQ(Input::NamesAt({}), "");
}
