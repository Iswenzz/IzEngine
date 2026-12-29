#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Play/Controls.hpp"
#include "Engine/Plugins/Registry.hpp"

using namespace IzEngine;

class ControlsTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		Input::Initialize();
	}

	void TearDown() override
	{
		Registry::RemovePlugin("Tests");
		Input::Initialize();
	}

	static Play::Controls Hold(InputEnum key)
	{
		Input::Initialize();
		Input::SetState(key, INPUT_DOWN);
		return Play::Controls::Read(0.01f);
	}
};

TEST_F(ControlsTest, WalksWithTheKeysInThePlacesOfWasd)
{
	EXPECT_EQ(Hold(Input::AtPlace(Key_W)).Move, vec2(0.0f, 1.0f));
	EXPECT_EQ(Hold(Input::AtPlace(Key_A)).Move, vec2(-1.0f, 0.0f));
	EXPECT_EQ(Hold(Input::AtPlace(Key_S)).Move, vec2(0.0f, -1.0f));
	EXPECT_EQ(Hold(Input::AtPlace(Key_D)).Move, vec2(1.0f, 0.0f));
	EXPECT_EQ(Hold(Key_UpArrow).Move, vec2(0.0f, 1.0f));
}

TEST_F(ControlsTest, NothingElseIsDoneByWalking)
{
	for (int key = Key_A; key <= Key_Z; key++)
	{
		const auto named = static_cast<InputEnum>(key);
		if (named != Key_W && named != Key_A && named != Key_S && named != Key_D)
			Registry::Add("Tests", Play::Action{ std::string("Test ") + Input::GetName(named), "", { named } });
	}
	for (const InputEnum place : { Key_W, Key_A, Key_S, Key_D })
		EXPECT_TRUE(Hold(Input::AtPlace(place)).Actions.empty()) << Input::NamesAt({ place });
	EXPECT_TRUE(Hold(Input::AtPlace(Key_Q)).Actions.contains("Test Q"));
}

TEST_F(ControlsTest, AnActionKeepsTheLetterThatItsGameNames)
{
	Registry::Add("Tests", Play::Action{ "Map", "Shows the map", { Key_M } });
	const bool walks = Input::AtPlace(Key_W) == Key_M || Input::AtPlace(Key_A) == Key_M
		|| Input::AtPlace(Key_S) == Key_M || Input::AtPlace(Key_D) == Key_M;
	EXPECT_TRUE(Hold(walks ? Input::AtPlace(Key_M) : Key_M).Actions.contains("Map"));
}
