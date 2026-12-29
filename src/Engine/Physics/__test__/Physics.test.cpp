#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Physics/Physics.hpp"
#include "Engine/Plugins/Registry.hpp"

using namespace IzEngine;
using namespace IzEngine::Physics;

constexpr float StepTime = 1.0f / 120.0f;

class PhysicsTest : public ::testing::Test
{
protected:
	const Solver& Jolt = *Solvers::Find("Jolt");
	Scope<Space> World = Jolt.Create({});

	Ref<Shape> Make(const ShapeDesc& desc)
	{
		std::string error;
		Ref<Shape> shape = Jolt.Build(desc, error);
		EXPECT_TRUE(shape) << error;
		return shape;
	}

	BodyId Box(const vec3& center, const vec3& size, Motion motion = Motion::Static, uint64_t owner = 0,
		const glm::quat& rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f))
	{
		const BodyDesc desc = { .Shape = Make({ .Size = size }),
			.At = { center, rotation },
			.Motion = motion,
			.Owner = owner };
		return World->Add({ &desc, 1 }).front();
	}

	void Run(float seconds)
	{
		for (int i = 0; i < std::lround(seconds / StepTime); i++)
			World->Step(StepTime);
	}

	// Walks with weight, as a character does, and says how high it came.
	float Walk(Walker& walker, const vec3& velocity, float seconds)
	{
		float upward = 0.0f;
		float highest = walker.Position().y;
		for (int i = 0; i < std::lround(seconds / StepTime); i++)
		{
			upward = walker.IsOnGround() ? 0.0f : upward - 20.0f * StepTime;
			walker.Move(velocity + vec3(0.0f, upward, 0.0f), StepTime);
			World->Step(StepTime);
			highest = std::max(highest, walker.Position().y);
		}
		return highest;
	}
};

TEST_F(PhysicsTest, LetsThingsFallAndRest)
{
	Box(vec3(0.0f, -0.5f, 0.0f), vec3(20.0f, 1.0f, 20.0f));
	const BodyId crate = Box(vec3(0.0f, 3.0f, 0.0f), vec3(1.0f), Motion::Dynamic);

	EXPECT_TRUE(World->IsAwake(crate));
	Run(0.5f);
	EXPECT_LT(World->Where(crate).Position.y, 2.0f);
	Run(4.0f);
	EXPECT_NEAR(World->Where(crate).Position.y, 0.5f, 0.02f);
	EXPECT_FALSE(World->IsAwake(crate)) << "at rest it costs nothing";

	World->Push(crate, vec3(500.0f, 0.0f, 0.0f));
	Run(0.5f);
	EXPECT_GT(World->Where(crate).Position.x, 0.3f);
	World->Remove(crate);
	World->Remove(crate);
	EXPECT_FALSE(World->Trace(vec3(World->Where(crate).Position.x, 2.0f, 0.0f), vec3(0.0f, 1.5f, 0.0f)));
}

TEST_F(PhysicsTest, StandsOnTriangles)
{
	// A floor of two triangles that face up, as the engine's own shapes do.
	const vec3 points[] = { { -5, 0, -5 }, { 5, 0, -5 }, { 5, 0, 5 }, { -5, 0, 5 } };
	const uint32_t up[] = { 0, 2, 1, 0, 3, 2 };
	const BodyDesc floor = { .Shape = Make({ .Kind = ShapeKind::Mesh, .Points = points, .Indices = up }),
		.Scale = vec3(2.0f, 1.0f, 2.0f) };
	ASSERT_NE(World->Add({ &floor, 1 }).front(), NoBody);

	const BodyId crate = Box(vec3(8.0f, 2.0f, 8.0f), vec3(1.0f), Motion::Dynamic);
	Run(3.0f);
	EXPECT_NEAR(World->Where(crate).Position.y, 0.5f, 0.02f);

	const std::optional<RayHit> hit = World->Trace(vec3(0.0f, 5.0f, 0.0f), vec3(0.0f, -5.0f, 0.0f));
	ASSERT_TRUE(hit);
	EXPECT_NEAR(hit->Distance, 5.0f, 1e-3f);
	EXPECT_NEAR(hit->Normal.y, 1.0f, 1e-3f);
}

TEST_F(PhysicsTest, SaysWhatARayHits)
{
	const BodyId near = Box(vec3(0.0f, 0.0f, -3.0f), vec3(1.0f), Motion::Static, 7);
	Box(vec3(0.0f, 0.0f, -6.0f), vec3(1.0f), Motion::Static, 8);

	const std::optional<RayHit> hit = World->Trace(vec3(0.0f), vec3(0.0f, 0.0f, -10.0f));
	ASSERT_TRUE(hit);
	EXPECT_EQ(hit->Body, near);
	EXPECT_EQ(hit->Owner, 7u);
	EXPECT_NEAR(hit->Distance, 2.5f, 1e-3f);
	EXPECT_NEAR(hit->Normal.z, 1.0f, 1e-3f);
	EXPECT_FALSE(World->Trace(vec3(0.0f), vec3(0.0f, 0.0f, 10.0f)));
}

TEST_F(PhysicsTest, WalksUpStairsAndNotUpWalls)
{
	Box(vec3(0.0f, -0.5f, 0.0f), vec3(40.0f, 1.0f, 40.0f));
	for (int i = 0; i < 5; i++)
		Box(vec3(0.0f, 0.15f * static_cast<float>(i + 1), -3.0f - 0.4f * static_cast<float>(i)),
			vec3(3.0f, 0.3f * static_cast<float>(i + 1), 0.4f));
	Box(vec3(0.0f, 0.75f, -7.8f), vec3(3.0f, 1.5f, 6.0f));
	Box(vec3(10.0f, 1.0f, -3.0f), vec3(3.0f, 2.0f, 0.5f));

	const Scope<Walker> climber = World->Walk({}, vec3(0.0f));
	EXPECT_NEAR(Walk(*climber, vec3(0.0f, 0.0f, -4.0f), 2.0f), 1.5f, 0.05f);
	EXPECT_LT(climber->Position().z, -7.2f) << "eight metres on level ground: stairs may cost a little of it";

	const Scope<Walker> stopped = World->Walk({}, vec3(10.0f, 0.0f, 0.0f));
	EXPECT_LT(Walk(*stopped, vec3(0.0f, 0.0f, -4.0f), 2.0f), 0.05f);
	EXPECT_NEAR(stopped->Position().z, -2.4f, 0.05f);
	EXPECT_NEAR(stopped->Velocity().z, 0.0f, 0.1f) << "the wall took its speed";
}

TEST_F(PhysicsTest, StandsOnSlopesItCanStandOn)
{
	const auto slope = [&](float x, float degrees)
	{
		Box(vec3(x, 0.0f, 0.0f), vec3(4.0f, 0.5f, 30.0f), Motion::Static, 0,
			glm::angleAxis(glm::radians(degrees), vec3(1.0f, 0.0f, 0.0f)));
		const std::optional<RayHit> top = World->Trace(vec3(x, 50.0f, 0.0f), vec3(x, -50.0f, 0.0f));
		const Scope<Walker> walker = World->Walk({}, top->Position + vec3(0.0f, 0.3f, 0.0f));
		Walk(*walker, vec3(0.0f), 1.5f);
		return glm::distance(walker->Position(), top->Position);
	};
	EXPECT_LT(slope(0.0f, 30.0f), 0.3f);
	EXPECT_GT(slope(20.0f, 65.0f), 2.0f);
}

TEST_F(PhysicsTest, NeedsRoomToStandUp)
{
	Box(vec3(0.0f, -0.5f, 0.0f), vec3(20.0f, 1.0f, 20.0f));
	Box(vec3(0.0f, 1.8f, 0.0f), vec3(4.0f, 1.0f, 4.0f));

	const Scope<Walker> walker = World->Walk({ .Height = 1.1f }, vec3(0.0f));
	EXPECT_FALSE(walker->SetHeight(1.8f));
	walker->Place(vec3(5.0f, 0.0f, 0.0f));
	EXPECT_TRUE(walker->SetHeight(1.8f));
}

TEST_F(PhysicsTest, KnowsWhereThereIsRoom)
{
	Box(vec3(0.0f, -0.5f, 0.0f), vec3(20.0f, 1.0f, 20.0f));
	Box(vec3(2.0f, 0.5f, 0.0f), vec3(1.0f));

	EXPECT_TRUE(World->HasRoom({}, vec3(0.0f)));
	EXPECT_FALSE(World->HasRoom({}, vec3(0.0f, -0.5f, 0.0f)));
	EXPECT_FALSE(World->HasRoom({}, vec3(1.3f, 0.0f, 0.0f)));
	EXPECT_TRUE(World->HasRoom({}, vec3(2.0f, 1.0f, 0.0f)));
}

TEST_F(PhysicsTest, TellsWhatMeetsAndWhatParts)
{
	const auto count = [](const std::vector<Touch>& touches, uint64_t a, uint64_t b, bool begins)
	{
		return std::ranges::count_if(touches, [&](const Touch& touch)
			{ return touch.Begins == begins && std::minmax(touch.A, touch.B) == std::minmax(a, b); });
	};
	const auto run = [&](float seconds)
	{
		std::vector<Touch> all;
		for (int i = 0; i < std::lround(seconds / StepTime); i++)
		{
			World->Step(StepTime);
			std::ranges::copy(World->Touches(), std::back_inserter(all));
		}
		return all;
	};
	const Ref<Shape> box = Make({});
	const std::vector<BodyDesc> bodies = {
		{ .Shape = box, .At = { vec3(0.0f, -0.5f, 0.0f) }, .Scale = vec3(20.0f, 1.0f, 20.0f), .Owner = 1 },
		{ .Shape = box,
			.At = { vec3(0.0f, 0.5f, 0.0f) },
			.Scale = vec3(3.0f, 1.0f, 3.0f),
			.Trigger = true,
			.Owner = 2 },
		{ .Shape = box, .At = { vec3(0.0f, 3.0f, 0.0f) }, .Motion = Motion::Dynamic, .Owner = 3 },
	};
	const std::vector<BodyId> made = World->Add(bodies);

	const std::vector<Touch> fell = run(4.0f);
	EXPECT_EQ(count(fell, 2, 3, true), 1);
	EXPECT_EQ(count(fell, 1, 3, true), 1);
	EXPECT_EQ(count(fell, 1, 3, false) + count(fell, 2, 3, false), 0) << "asleep on it is still on it";
	EXPECT_FALSE(World->IsAwake(made[2]));
	const Touch landed = *std::ranges::find_if(fell, [](const Touch& touch) { return touch.A == 1 || touch.B == 1; });
	EXPECT_NEAR(landed.Speed, 7.0f, 0.5f);
	EXPECT_NEAR(std::abs(landed.Normal.y), 1.0f, 0.01f);

	World->SetVelocity(made[2], vec3(8.0f, 4.0f, 0.0f));
	EXPECT_EQ(count(run(1.0f), 2, 3, false), 1);

	// A walker walks in, and is gone while it is still there.
	Scope<Walker> walker = World->Walk({ .Owner = 4 }, vec3(-4.0f, 0.0f, 0.0f));
	std::vector<Touch> walked;
	for (int i = 0; i < 120; i++)
	{
		World->Step(StepTime);
		walker->Move(vec3(3.0f, -1.0f, 0.0f), StepTime);
		std::ranges::copy(World->Touches(), std::back_inserter(walked));
	}
	EXPECT_EQ(count(walked, 2, 4, true), 1);
	EXPECT_EQ(count(walked, 2, 4, false), 0);
	EXPECT_GT(walker->Position().x, -1.5f) << "a trigger stops nobody";
	EXPECT_EQ(World->Trace(vec3(-5.0f, 1.0f, 0.0f), vec3(5.0f, 1.0f, 0.0f))->Owner, 4u);
	EXPECT_FALSE(World->Trace(vec3(-5.0f, 1.5f, 0.0f), vec3(2.0f, 1.5f, 0.0f), 4));
	walker.reset();
	EXPECT_EQ(count(run(0.1f), 2, 4, false), 1);

	World->Remove(made[1]);
	EXPECT_EQ(count(run(0.1f), 2, 4, true), 0);
}

TEST_F(PhysicsTest, GathersNoSpeedWhileItIsHeld)
{
	Box(vec3(-0.6f, 0.5f, 0.0f), vec3(1.0f, 5.0f, 4.0f));
	Box(vec3(0.6f, 0.5f, 0.0f), vec3(1.0f, 5.0f, 4.0f));

	const Scope<Walker> walker = World->Walk({}, vec3(0.0f));
	for (int i = 0; i < 240; i++)
		walker->Move(walker->Velocity() - vec3(0.0f, 20.0f * StepTime, 0.0f), StepTime);
	EXPECT_GT(walker->Velocity().y, -3.0f);
}

TEST_F(PhysicsTest, PushesWhatIsInItsWay)
{
	Box(vec3(0.0f, -0.5f, 0.0f), vec3(40.0f, 1.0f, 40.0f));
	const BodyId crate = Box(vec3(0.0f, 0.5f, -2.0f), vec3(1.0f), Motion::Dynamic);
	const Scope<Walker> walker = World->Walk({}, vec3(0.0f));
	Walk(*walker, vec3(0.0f, 0.0f, -4.0f), 2.0f);
	EXPECT_LT(World->Where(crate).Position.z, -3.0f);

	// What is carried takes along whoever stands on it.
	const BodyId lift = Box(vec3(10.0f, 0.25f, 0.0f), vec3(3.0f, 0.5f, 3.0f), Motion::Kinematic);
	const Scope<Walker> rider = World->Walk({}, vec3(10.0f, 0.5f, 0.0f));
	for (int i = 1; i <= 120; i++)
	{
		World->Carry(lift, { vec3(10.0f, 0.25f + static_cast<float>(i) / 120.0f, 0.0f) }, StepTime);
		World->Step(StepTime);
		rider->Move(rider->GroundVelocity(), StepTime);
	}
	EXPECT_NEAR(rider->Position().y, 1.5f, 0.1f);
}

TEST_F(PhysicsTest, RefusesShapesThatAreNone)
{
	const auto refuses = [&](const ShapeDesc& desc)
	{
		std::string error;
		return !Jolt.Build(desc, error) && !error.empty();
	};
	const vec3 line[] = { vec3(0.0f), vec3(1.0f, 0.0f, 0.0f), vec3(2.0f, 0.0f, 0.0f) };
	const uint32_t missing[] = { 0, 1, 9 };

	EXPECT_TRUE(refuses({ .Kind = ShapeKind::Hull }));
	EXPECT_TRUE(refuses({ .Kind = ShapeKind::Mesh }));
	EXPECT_TRUE(refuses({ .Kind = ShapeKind::Mesh, .Points = line, .Indices = missing }));
	EXPECT_TRUE(refuses({ .Size = vec3(NAN) }));

	const BodyDesc nothing;
	EXPECT_EQ(World->Add({ &nothing, 1 }).front(), NoBody);
	const Scope<Walker> walker = World->Walk({}, vec3(0.0f));
	walker->Move(vec3(INFINITY), StepTime);
	walker->Place(vec3(NAN));
	EXPECT_EQ(walker->Position(), vec3(0.0f));
}

TEST(Solvers, TakeTheNewestOfAll)
{
	const std::string name = Solvers::Names().front();
	const Solver* mine = Registry::Add("Test", Solver{ .Name = "Mine" });
	EXPECT_EQ(Solvers::Find(), mine);
	EXPECT_EQ(Solvers::Find(name)->Name, name);
	EXPECT_EQ(Solvers::Find("Nothing"), nullptr);
	Registry::RemovePlugin("Test");
	EXPECT_EQ(Solvers::Find()->Name, name);
}

// Two triangles in the plane of zero, their seam from corner to corner, seen from above.
static ShapeDesc Sheet(std::span<const vec3> corners)
{
	static constexpr uint32_t order[] = { 0, 1, 2, 0, 2, 3 };
	return { .Kind = ShapeKind::Mesh, .Points = corners, .Indices = order };
}

constexpr vec3 Corners[] = { { -5.0f, 0.0f, -5.0f }, { -5.0f, 0.0f, 5.0f }, { 5.0f, 0.0f, 5.0f },
	{ 5.0f, 0.0f, -5.0f } };

TEST_F(PhysicsTest, TellsWhatABallReachesInto)
{
	const BodyDesc sheet = { .Shape = Make(Sheet(Corners)), .Owner = 7 };
	World->Add({ &sheet, 1 });
	const BodyId wall = Box(vec3(5.0f, 1.0f, 0.0f), vec3(1.0f, 4.0f, 10.0f), Motion::Kinematic, 8);
	const BodyDesc gate = { .Shape = Make({}), .Scale = vec3(4.0f), .Trigger = true, .Owner = 9 };
	World->Add({ &gate, 1 });
	const Ref<Shape> ball = Make({ .Kind = ShapeKind::Sphere, .Size = vec3(1.0f) });

	// On the seam it is one floor, and what only notices is none.
	for (const vec3& at : { vec3(0.0f, 0.4f, 0.0f), vec3(2.0f, 0.4f, 1.99f), vec3(-3.0f, 0.4f, 1.0f) })
	{
		const std::vector<Overlap> floor = World->Overlaps(*ball, { at });
		ASSERT_EQ(floor.size(), 1u);
		EXPECT_EQ(floor.front().Owner, 7u);
		EXPECT_NEAR(floor.front().Normal.y, 1.0f, 1e-3f);
		EXPECT_NEAR(floor.front().Depth, 0.1f, 1e-3f);
		EXPECT_LT(glm::distance(floor.front().Position, vec3(at.x, 0.0f, at.z)), 1e-2f);
	}
	EXPECT_TRUE(World->Overlaps(*ball, { vec3(0.0f, 0.6f, 0.0f) }).empty());
	EXPECT_TRUE(World->Overlaps(*ball, { vec3(0.0f, -0.3f, 0.0f) }).empty()) << "from behind there is nothing";
	EXPECT_TRUE(World->Overlaps(*ball, { vec3(0.0f, 0.4f, 0.0f) }, 7).empty());
	EXPECT_TRUE(World->Overlaps(*ball, { vec3(NAN) }).empty());

	// The deepest comes first, with the speed of what moves.
	World->Carry(wall, { vec3(5.0f - 2.0f * StepTime, 1.0f, 0.0f) }, StepTime);
	const std::vector<Overlap> corner = World->Overlaps(*ball, { vec3(4.2f, 0.45f, -1.0f) });
	ASSERT_GE(corner.size(), 2u);
	EXPECT_EQ(corner.front().Owner, 8u);
	EXPECT_NEAR(corner.front().Normal.x, -1.0f, 1e-3f);
	EXPECT_NEAR(corner.front().Depth, 0.2f, 1e-2f);
	EXPECT_NEAR(corner.front().Velocity.x, -2.0f, 1e-2f);
	EXPECT_EQ(corner.back().Owner, 7u);
	EXPECT_EQ(corner.back().Velocity, vec3(0.0f));
}

TEST_F(PhysicsTest, CarriesWhatIsMadeOfTriangles)
{
	const BodyDesc lift = { .Shape = Make(Sheet(Corners)), .Motion = Motion::Kinematic, .Owner = 1 };
	const BodyId floor = World->Add({ &lift, 1 }).front();
	ASSERT_NE(floor, NoBody);
	const BodyId crate = Box(vec3(0.0f, 0.5f, 0.0f), vec3(1.0f), Motion::Dynamic, 2);
	for (int i = 1; i <= 120; i++)
	{
		World->Carry(floor, { vec3(0.0f, static_cast<float>(i) / 120.0f, 0.0f) }, StepTime);
		World->Step(StepTime);
	}
	EXPECT_NEAR(World->Where(floor).Position.y, 1.0f, 1e-3f);
	EXPECT_NEAR(World->Where(crate).Position.y, 1.5f, 0.05f);

	const BodyDesc falling = { .Shape = Make(Sheet(Corners)),
		.At = { vec3(0.0f, 9.0f, 0.0f) },
		.Motion = Motion::Dynamic };
	const BodyId stays = World->Add({ &falling, 1 }).front();
	Run(1.0f);
	EXPECT_EQ(World->Where(stays).Position.y, 9.0f) << "triangles have no weight to fall with";
}
