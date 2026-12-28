#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Play/Movement.hpp"
#include "Engine/Plugins/Registry.hpp"

using namespace IzEngine;
using namespace IzEngine::Play;

static MovementStep StepOf(const World::CharacterComponent& character, const Controls& wanted)
{
	const glm::quat ahead(1.0f, 0.0f, 0.0f, 0.0f);
	return { character, wanted, ahead, ahead, 1.0f / 120.0f };
}

TEST(Movement, WalksToItsSpeedAndStops)
{
	const World::CharacterComponent character;
	Controls wanted;
	MovementStep step = StepOf(character, wanted);
	step.OnGround = true;
	const Movement& walk = *Movements::Find("Walk");

	const auto run = [&]
	{
		for (int i = 0; i < 60; i++)
			walk.Step(step);
		return vec2(step.Velocity.x, -step.Velocity.z);
	};
	wanted.Move = vec2(0.0f, 1.0f);
	EXPECT_NEAR(run().y, character.Speed, 1e-3f);
	wanted.Sprint = true;
	EXPECT_NEAR(run().y, character.SprintSpeed, 1e-3f);
	wanted.Move = vec2(0.0f, -1.0f);
	EXPECT_NEAR(run().y, -character.Speed, 1e-3f) << "nobody sprints backwards";
	step.IsCrouched = true;
	EXPECT_NEAR(run().y, -character.CrouchSpeed, 1e-3f);

	step.OnGround = false;
	wanted.Move = vec2(0.0f);
	EXPECT_NEAR(run().y, -character.CrouchSpeed, 1e-3f) << "in the air it goes on";
	step.OnGround = true;
	EXPECT_NEAR(run().y, 0.0f, 1e-3f);
}

TEST(Movement, JumpsAsHighAsItSays)
{
	const World::CharacterComponent character;
	const Controls wanted;
	MovementStep step = StepOf(character, wanted);
	step.OnGround = step.Jump = true;

	const Movement& walk = *Movements::Find("Walk");
	walk.Step(step);
	EXPECT_TRUE(step.Jumped);
	step.OnGround = step.Jump = false;

	float height = 0.0f;
	for (int i = 0; i < 120 && step.Velocity.y > 0.0f; i++)
	{
		height += step.Velocity.y * step.Delta;
		walk.Step(step);
	}
	EXPECT_NEAR(height, character.JumpHeight, 0.05f);
}

TEST(Movement, CanBeAddedAndReplaced)
{
	const std::vector<std::string> own = Movements::Names();
	EXPECT_TRUE(std::ranges::contains(own, "Walk") && std::ranges::contains(own, "Fly"));
	EXPECT_EQ(Movements::Find("Glide"), nullptr);

	Registry::Add("Test", Movement{ "Glide", "", [](MovementStep& step) { step.Velocity = vec3(1.0f); } });
	Registry::Add("Test", Movement{ "Walk", "Mine", {} });
	EXPECT_TRUE(Movements::Find("Glide"));
	EXPECT_EQ(Movements::Find("Walk")->Help, "Mine");
	EXPECT_EQ(Movements::Names().size(), own.size() + 1);

	Registry::RemovePlugin("Test");
	EXPECT_NE(Movements::Find("Walk")->Help, "Mine");
	EXPECT_EQ(Movements::Names(), own);
}
