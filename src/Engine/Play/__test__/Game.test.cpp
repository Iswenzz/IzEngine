#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Play/Bodies.hpp"
#include "Engine/Play/Characters.hpp"
#include "Engine/Play/Movement.hpp"
#include "Engine/Plugins/Registry.hpp"

using namespace IzEngine;
using namespace IzEngine::Play;
using World::Entity;

class GameTest : public ::testing::Test
{
protected:
	World::Scene Level;

	void SetUp() override
	{
		Level.Library.Add(Assets::Shapes::Cube("Cube"));
		Level.Library.Add(Assets::Shapes::Sphere("Sphere"));
		Level.Library.Add(Assets::Shapes::Cylinder("Cylinder"));
		Level.Library.Add(Assets::Shapes::Ramp("Ramp"));
		Put("Floor", "Cube", vec3(0.0f, -0.5f, 0.0f), vec3(60.0f, 1.0f, 60.0f));
	}

	void TearDown() override
	{
		Registry::RemovePlugin("Test");
	}

	Entity& Put(const std::string& name, const std::string& mesh, const vec3& at, const vec3& size = vec3(1.0f),
		bool falls = false, Entity* parent = nullptr)
	{
		Entity& entity = Level.Create(name, parent);
		entity.Add<World::MeshComponent>()->Mesh = mesh;
		entity.SetLocal({ .Position = at, .Scale = size });
		if (falls)
			entity.Add<World::BodyComponent>();
		return entity;
	}

	Entity& PutPlayer(const vec3& at)
	{
		Entity& player = Level.Create("Player");
		player.Add<World::CharacterComponent>();
		player.SetLocal({ .Position = at });
		Entity& eyes = Level.Create("Eyes", &player);
		eyes.Add<World::CameraComponent>()->FieldOfView = 75.0f;
		eyes.SetLocal({ .Position = vec3(0.0f, 1.65f, 0.0f) });
		return player;
	}

	static void Run(Game& game, float seconds, float frame = 1.0f / 60.0f)
	{
		for (int i = 0; i < std::lround(seconds / frame); i++)
			game.Update(frame);
	}

	static const Character& Player(const Game& game)
	{
		return *game.Find<Characters>()->Player(game);
	}
};

TEST_F(GameTest, MakesWhatIsSeenSolid)
{
	Entity& crate = Put("Crate", "Cube", vec3(-4.0f, 3.0f, 0.0f), vec3(1.0f), true);
	Entity& ball = Put("Ball", "Sphere", vec3(4.0f, 3.0f, 0.0f), vec3(2.0f), true);
	Entity& drum = Put("Drum", "Cylinder", vec3(8.0f, 3.0f, 0.0f), vec3(1.0f, 2.0f, 1.0f), true);
	Entity& label = Put("Label", "Cube", vec3(0.0f, 1.0f, 0.0f), vec3(0.5f), false, &crate);

	Game game(Level);
	Run(game, 4.0f);
	EXPECT_NEAR(crate.World()[3].y, 0.5f, 0.02f);
	EXPECT_NEAR(ball.World()[3].y, 1.0f, 0.02f);
	EXPECT_NEAR(drum.World()[3].y, 1.0f, 0.02f);
	EXPECT_NEAR(label.World()[3].y, 1.5f, 0.02f) << "what hangs on a body goes with it";
	EXPECT_EQ(ball.Local().Scale, vec3(2.0f));
	EXPECT_EQ(game.Find<Bodies>()->Count(), 4u);
}

TEST_F(GameTest, LeavesAloneWhatStopsNobody)
{
	const Ref<Assets::Material> leaves = Assets::Material::Create();
	leaves->Id = "Leaves";
	leaves->Shading = static_cast<int>(Assets::Shading::Foliage);
	Level.Library.Add(leaves);

	Put("Bush", "Cube", vec3(0.0f, 1.0f, 0.0f)).Get<World::MeshComponent>()->Material = "Leaves";
	Put("Hidden", "Cube", vec3(0.0f, 1.0f, 0.0f)).Visible = false;
	Put("Ghost", "Cube", vec3(0.0f, 1.0f, 0.0f), vec3(1.0f), true).Get<World::BodyComponent>()->Motion =
		static_cast<int>(World::BodyMotion::None);
	Level.Create("Wall").Add<World::CollisionComponent>()->Mesh = "Cube";

	const Game game(Level);
	EXPECT_EQ(game.Find<Bodies>()->Count(), 2u) << "the floor and the wall nobody sees";
	EXPECT_NEAR(game.Space->Trace(vec3(0.0f, 5.0f, 0.0f), vec3(0.0f, -5.0f, 0.0f))->Distance, 4.5f, 1e-3f);
}

TEST_F(GameTest, WalksTurnsAndJumps)
{
	PutPlayer(vec3(0.0f));
	Game game(Level);
	EXPECT_NEAR(game.View.Position.y, 1.65f, 1e-3f);
	EXPECT_EQ(game.View.FieldOfView, 75.0f);

	Run(game, 0.2f);
	EXPECT_TRUE(Player(game).OnGround);
	game.Wanted.Move = vec2(0.0f, 1.0f);
	Run(game, 1.0f);
	EXPECT_NEAR(game.View.Position.z, -4.8f, 0.2f);

	game.Wanted.Look = vec2(90.0f, 10.0f);
	Run(game, 1.0f);
	EXPECT_NEAR(game.View.Position.x, 4.8f, 0.3f);
	EXPECT_NEAR(glm::degrees(std::asin(game.View.Forward().y)), 10.0f, 0.1f);
	EXPECT_EQ(game.Wanted.Look, vec2(0.0f)) << "a turn is taken once";

	game.Wanted = { .Jump = true };
	float highest = 0.0f;
	int jumps = 0;
	bool stood = true;
	for (int i = 0; i < 120; i++)
	{
		game.Update(1.0f / 60.0f);
		highest = std::max(highest, Player(game).Position.y);
		jumps += stood && !Player(game).OnGround;
		stood = Player(game).OnGround;
	}
	EXPECT_NEAR(highest, 1.1f, 0.06f);
	EXPECT_EQ(jumps, 1) << "a held key jumps once";
	EXPECT_NEAR(Player(game).Position.y, 0.0f, 0.03f);
}

TEST_F(GameTest, ClimbsStairsWithoutAJolt)
{
	PutPlayer(vec3(0.0f));
	for (int i = 0; i < 6; i++)
		Put("Step", "Cube", vec3(0.0f, 0.15f * static_cast<float>(i + 1), -3.0f - 0.4f * static_cast<float>(i)),
			vec3(4.0f, 0.3f * static_cast<float>(i + 1), 0.4f));
	Put("Landing", "Cube", vec3(0.0f, 0.9f, -8.2f), vec3(4.0f, 1.8f, 6.0f));

	Game game(Level);
	game.Wanted.Move = vec2(0.0f, 1.0f);
	float last = game.View.Position.y;
	float most = 0.0f;
	for (int i = 0; i < 90; i++)
	{
		game.Update(1.0f / 60.0f);
		most = std::max(most, std::abs(game.View.Position.y - last));
		last = game.View.Position.y;
	}
	EXPECT_NEAR(Player(game).Position.y, 1.8f, 0.05f);
	EXPECT_LT(Player(game).Position.z, -6.0f) << "stairs do not slow it down";
	EXPECT_LT(most, 0.13f) << "a stair is 0.3 high";
}

TEST_F(GameTest, CrouchesUnderWhatIsLow)
{
	PutPlayer(vec3(0.0f));
	Put("Beam", "Cube", vec3(0.0f, 1.8f, -3.0f), vec3(6.0f, 1.0f, 1.0f));
	Game game(Level);

	game.Wanted.Move = vec2(0.0f, 1.0f);
	Run(game, 1.5f);
	EXPECT_GT(Player(game).Position.z, -2.3f);

	game.Wanted.Crouch = true;
	Run(game, 0.6f);
	EXPECT_LT(game.View.Position.y, 1.1f);
	game.Wanted = {};
	Run(game, 0.5f);
	EXPECT_TRUE(Player(game).IsCrouched) << "there is a beam above";

	game.Wanted.Move = vec2(0.0f, 1.0f);
	Run(game, 1.5f);
	EXPECT_FALSE(Player(game).IsCrouched);
	EXPECT_LT(Player(game).Position.z, -4.0f);
}

TEST_F(GameTest, BeginsAgainAfterAFall)
{
	PutPlayer(vec3(0.0f, 0.0f, -25.0f));
	Game game(Level);
	game.Wanted.Move = vec2(0.0f, 1.0f);
	Run(game, 2.0f);
	EXPECT_LT(Player(game).Position.y, -1.0f);
	game.Wanted = {};
	Run(game, 3.0f);
	EXPECT_NEAR(Player(game).Position.z, -25.0f, 0.1f);
	EXPECT_NEAR(Player(game).Position.y, 0.0f, 0.05f);
}

TEST_F(GameTest, HasAPlayerWhereTheSceneHasNone)
{
	Camera from;
	from.Position = vec3(5.0f, 1.7f, 5.0f);
	from.LookAt(vec3(5.0f, 1.7f, -5.0f));
	Game here(Level, { .From = from });
	Run(here, 0.5f);
	EXPECT_NEAR(Player(here).Position.y, 0.0f, 0.05f);
	EXPECT_NEAR(here.View.Position.x, 5.0f, 0.05f);

	// The scene says where it begins now, unless it is not asked.
	from.Position = vec3(-9.0f, 1.7f, 5.0f);
	EXPECT_NEAR(Game(Level, { .From = from }).View.Position.x, 5.0f, 0.05f);
	EXPECT_NEAR(Game(Level, { .From = from, .Here = true }).View.Position.x, -9.0f, 0.05f);

	// Nothing below: the level is somewhere else.
	World::Scene& other = Level;
	other.Destroy(other.FindByName("Player")->Id);
	from.Position = vec3(500.0f, 2.0f, 0.0f);
	Game away(other, { .From = from });
	Run(away, 0.5f);
	EXPECT_NEAR(Player(away).Position.x, 0.0f, 0.05f);
	EXPECT_NEAR(Player(away).Position.y, 0.0f, 0.05f) << "on the floor, not inside it";
	EXPECT_TRUE(Player(away).OnGround);
}

TEST_F(GameTest, StartsWhereThereIsRoom)
{
	Put("Crate", "Cube", vec3(0.6f, 0.5f, 0.0f));
	Put("Shelf", "Cube", vec3(0.0f, 1.5f, -0.6f), vec3(3.0f, 0.2f, 1.0f));

	Camera low;
	low.Position = vec3(-0.1f, 1.0f, 0.0f);
	low.LookAt(vec3(-0.1f, 1.0f, 5.0f));
	Game game(Level, { .From = low, .Here = true });
	Run(game, 0.5f);
	const vec3 start = Player(game).Position;
	EXPECT_TRUE(Player(game).OnGround);
	EXPECT_NEAR(start.y, 0.0f, 0.05f);
	EXPECT_LT(glm::distance(start, vec3(-0.1f, 0.0f, 0.0f)), 1.5f);

	game.Wanted.Move = vec2(0.0f, 1.0f);
	Run(game, 1.0f);
	EXPECT_GT(Player(game).Position.z - start.z, 4.0f) << "it can walk away";
}

TEST_F(GameTest, EndsTheSameWhateverTheFrameRate)
{
	PutPlayer(vec3(0.0f));
	for (int i = 0; i < 4; i++)
		Put("Crate", "Cube", vec3(0.1f * static_cast<float>(i), 0.6f + 1.1f * static_cast<float>(i), -3.0f), vec3(1.0f),
			true);

	const auto play = [&](float frame)
	{
		const Scope<World::Scene> copy = Level.Copy();
		Game game(*copy);
		game.Wanted.Move = vec2(0.0f, 1.0f);
		while (game.Time() < 2.0f)
			game.Update(frame);

		std::vector<vec3> places = { Player(game).Position };
		copy->Each(
			[&](const Entity& entity)
			{
				if (const Physics::BodyId body = game.Find<Bodies>()->Find(entity.Id); body != Physics::NoBody)
					places.push_back(game.Space->Where(body).Position);
			});
		return places;
	};
	const std::vector<vec3> slow = play(1.0f / 30.0f);
	EXPECT_EQ(slow, play(1.0f / 60.0f));
	EXPECT_EQ(slow, play(1.0f / 120.0f));
	EXPECT_GT(slow.size(), 5u);
}

TEST_F(GameTest, LeavesTheSceneItWasCopiedFrom)
{
	Entity& crate = Put("Crate", "Cube", vec3(0.0f, 3.0f, 0.0f), vec3(1.0f), true);
	PutPlayer(vec3(3.0f, 0.0f, 0.0f));
	const std::string before = World::SceneFile::Save(Level);

	const Scope<World::Scene> copy = Level.Copy();
	EXPECT_EQ(World::SceneFile::Save(*copy), before);
	EXPECT_NE(copy->Serial, Level.Serial);
	{
		Game game(*copy);
		Run(game, 1.0f);
	}
	EXPECT_LT(copy->Find(crate.Id)->World()[3].y, 1.0f);
	EXPECT_EQ(World::SceneFile::Save(Level), before);
}

TEST_F(GameTest, TakesInWhatComesAndGoes)
{
	Game game(Level);
	Entity& crate = Put("Late", "Cube", vec3(5.0f, 2.0f, 0.0f), vec3(1.0f), true); // Not onto the player.
	Run(game, 2.0f);
	EXPECT_NEAR(crate.World()[3].y, 0.5f, 0.02f);

	Level.Destroy(crate.Id);
	Run(game, 0.1f);
	EXPECT_EQ(game.Find<Bodies>()->Count(), 1u);
	EXPECT_NEAR(game.Space->Trace(vec3(5.0f, 5.0f, 0.0f), vec3(5.0f, -5.0f, 0.0f))->Position.y, 0.0f, 1e-3f);
}

TEST_F(GameTest, KeepsShapesForTheNextGame)
{
	const Ref<ShapeStore> shapes = CreateRef<ShapeStore>();
	Put("Ball", "Sphere", vec3(3.0f), vec3(1.0f), true);
	Entity& ramp = Put("Ramp", "Ramp", vec3(6.0f, 0.5f, 0.0f));
	const auto play = [&]
	{
		const Game game(Level, { .Shapes = shapes });
		shapes->Trim();
		return shapes->Count();
	};
	EXPECT_EQ(play(), 3u);
	EXPECT_EQ(play(), 3u);
	Level.Destroy(ramp.Id);
	EXPECT_EQ(play(), 2u);
}

struct Elevator : System
{
	void Step(Game& game, float delta) override
	{
		Entity& lift = *game.Scene().FindByName("Lift");
		World::Transform place = lift.Local();
		place.Position.y = std::min(place.Position.y + delta, 2.0f);
		lift.SetLocal(place);
	}
};

// All that a plugin has is what the engine's own systems and ways of moving are made of.
TEST_F(GameTest, RunsWhatAPluginBrings)
{
	Registry::Add("Test", SystemType{ "Elevator", "", 50, []() -> Scope<System> { return CreateScope<Elevator>(); } });
	Registry::Add("Test", Movement{ "Slide", "", [](MovementStep& step) { step.Velocity = vec3(1.0f, -1.0f, 0.0f); } });

	Put("Lift", "Cube", vec3(0.0f, 0.1f, 0.0f), vec3(4.0f, 0.2f, 4.0f), true).Get<World::BodyComponent>()->Motion =
		static_cast<int>(World::BodyMotion::Kinematic);
	Entity& player = PutPlayer(vec3(0.0f, 0.2f, 0.0f));
	Entity& slider = Level.Create("Slider");
	slider.Add<World::CharacterComponent>()->Movement = "Slide";
	slider.Get<World::CharacterComponent>()->Player = false;
	slider.SetLocal({ .Position = vec3(0.0f, 0.0f, 10.0f) });

	Game game(Level);
	Run(game, 3.0f);
	EXPECT_NEAR(player.World()[3].y, 2.1f, 0.05f);
	EXPECT_NEAR(slider.World()[3].x, 3.0f, 0.1f);
}

TEST_F(GameTest, FliesWithoutPhysics)
{
	Registry::Add("Test",
		Physics::Solver{ .Name = "Empty", .Create = [](const Physics::SpaceDesc&) { return nullptr; } });
	PutPlayer(vec3(0.0f, 1.0f, 0.0f));
	Game game(Level);
	EXPECT_FALSE(game.Space);
	game.Wanted.Jump = true;
	Run(game, 1.0f);
	EXPECT_GT(Player(game).Position.y, 5.0f);
}

TEST_F(GameTest, TakesInAComponentThatComesLater)
{
	Entity& crate = Put("Crate", "Cube", vec3(5.0f, 3.0f, 0.0f));
	Entity& group = Level.Create("Group");
	Entity& ghost = Put("Ghost", "Cube", vec3(-5.0f, 0.5f, 0.0f));
	Level.Reparent(ghost, &group);
	Game game(Level);
	const auto top = [&](float x) { return game.Space->Trace(vec3(x, 9.0f, 0.0f), vec3(x, -9.0f, 0.0f))->Position.y; };
	Run(game, 0.5f);
	EXPECT_NEAR(top(5.0f), 3.5f, 1e-3f) << "it is part of the level";
	EXPECT_NEAR(top(-5.0f), 1.0f, 1e-3f);

	crate.Add<World::BodyComponent>();
	group.Add<World::BodyComponent>()->Motion = static_cast<int>(World::BodyMotion::None);
	Run(game, 2.0f);
	EXPECT_NEAR(crate.World()[3].y, 0.5f, 0.02f) << "it falls now";
	EXPECT_NEAR(top(-5.0f), 0.0f, 1e-3f) << "and what is below this one is only seen";
}

TEST_F(GameTest, FeelsWhatIsNear)
{
	Entity& hill = Put("Hill", "Ramp", vec3(8.0f, 0.5f, 0.0f), vec3(4.0f, 1.0f, 4.0f), true);
	auto& body = *hill.Get<World::BodyComponent>();
	body.Motion = static_cast<int>(World::BodyMotion::Kinematic);
	body.Shape = static_cast<int>(World::BodyShape::Mesh);
	PutPlayer(vec3(0.0f));
	Game game(Level);

	const std::vector<Surface> floor = game.Around(vec3(3.0f, 0.4f, 3.0f), 0.5f);
	ASSERT_EQ(floor.size(), 1u);
	EXPECT_EQ(floor.front().Entity, Level.FindByName("Floor"));
	EXPECT_NEAR(floor.front().Normal.y, 1.0f, 1e-3f);
	EXPECT_NEAR(floor.front().Depth, 0.1f, 1e-3f);
	EXPECT_TRUE(game.Around(vec3(3.0f, 0.6f, 3.0f), 0.5f).empty());
	EXPECT_TRUE(game.Around(vec3(3.0f, 0.4f, 3.0f), 0.5f, floor.front().Entity).empty());
	EXPECT_TRUE(game.Around(vec3(0.0f), 0.0f).empty());

	// The slope of the ramp is felt where it is, also after it was moved.
	const auto slope = [&](const vec3& at)
	{
		const std::vector<Surface> surfaces = game.Around(at, 0.5f);
		return std::ranges::any_of(surfaces, [&](const Surface& surface)
			{ return surface.Entity == &hill && surface.Normal.y > 0.9f && surface.Normal.y < 0.99f; });
	};
	EXPECT_TRUE(slope(vec3(8.0f, 0.9f, 0.0f)));
	hill.SetLocal({ .Position = vec3(8.0f, 0.5f, 10.0f), .Scale = vec3(4.0f, 1.0f, 4.0f) });
	Run(game, 0.1f);
	EXPECT_FALSE(slope(vec3(8.0f, 0.9f, 0.0f)));
	EXPECT_TRUE(slope(vec3(8.0f, 0.9f, 10.0f)));
}

TEST_F(GameTest, LeavesTheViewToCodeWithoutAPlayer)
{
	PutPlayer(vec3(3.0f, 0.0f, 0.0f)).Components().front()->Enabled = false;
	const size_t before = Level.Count();
	Game game(Level);
	EXPECT_FALSE(game.Player());
	EXPECT_EQ(Level.Count(), before);

	game.View.Position = vec3(1.0f, 2.0f, 3.0f);
	game.Wanted.Move = vec2(0.0f, 1.0f);
	Run(game, 0.5f);
	EXPECT_EQ(game.View.Position, vec3(1.0f, 2.0f, 3.0f));
}

TEST_F(GameTest, KeepsWhatItSaves)
{
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / "IzEngine.Saves";
	std::filesystem::remove(folder / "Records.json");
	{
		Game game(Level, { .Saves = folder });
		EXPECT_TRUE(game.Load("Records").is_null());
		game.Save("Records", { { "Best", 12.5f } });
		game.Save("Records", { { "Best", 11.5f } });
	}
	const Game game(Level, { .Saves = folder });
	EXPECT_EQ(game.Load("Records")["Best"], 11.5f);
	EXPECT_THROW(game.Save("../Records", {}), std::runtime_error);
	EXPECT_THROW(game.Load(""), std::runtime_error);

	std::ofstream(folder / "Records.json") << "{ broken";
	EXPECT_TRUE(game.Load("Records").is_null());
	std::filesystem::remove(folder / "Records.json");

	const Game forgetful(Level);
	forgetful.Save("Records", 1);
	EXPECT_TRUE(forgetful.Load("Records").is_null());
	EXPECT_FALSE(std::filesystem::exists("Records.json"));
}
