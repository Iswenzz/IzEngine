#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Play/Behaviour.hpp"
#include "Engine/Plugins/Registry.hpp"

using namespace IzEngine;
using namespace IzEngine::Play;
using World::Entity;

// Does what a test wants, and writes down what it was told.
class Probe : public BehaviourOf<Probe>
{
public:
	static constexpr const char* TypeName = "Probe";
	static inline std::vector<std::string> Told;
	static inline std::function<void(Game& game, Entity& self)> OnBegin, OnStep, OnTouch;
	float Speed = 1.0f;

	static std::vector<Property> Describe()
	{
		return { { .Name = "Speed", .Access = AccessMember<&Probe::Speed> } };
	}

	void Begin(Game& game) override
	{
		Told.push_back(Owner->Name + " begins");
		if (OnBegin)
			OnBegin(game, *Owner);
	}

	void Step(Game& game, float) override
	{
		if (OnStep)
			OnStep(game, *Owner);
	}

	void Touched(Game& game, const Contact& contact) override
	{
		Told.push_back(std::format("{} touched {}", Owner->Name, contact.Other->Name));
		if (OnTouch)
			OnTouch(game, *contact.Other);
	}

	void Parted(Game&, const Contact& contact) override
	{
		Told.push_back(std::format("{} left {}", Owner->Name, contact.Other ? contact.Other->Name : "nobody"));
	}
};

class BehaviourTest : public ::testing::Test
{
protected:
	World::Scene Level;

	void SetUp() override
	{
		Probe::Told.clear();
		Probe::OnBegin = Probe::OnStep = Probe::OnTouch = {};
		World::ComponentTypes::Add<Probe>("Probe", "cube", "", "Test");
		Level.Library.Add(Assets::Shapes::Cube("Cube"));
		Put("Floor", vec3(0.0f, -0.5f, 0.0f), vec3(60.0f, 1.0f, 60.0f));
		Entity& player = Level.Create("Player");
		player.Add<World::CharacterComponent>();
		player.SetLocal({ .Position = vec3(0.0f, 0.0f, 10.0f) });
	}

	void TearDown() override
	{
		Level.Clear();
		Registry::RemovePlugin("Test");
	}

	Entity& Put(const std::string& name, const vec3& at, const vec3& size = vec3(1.0f), Entity* parent = nullptr)
	{
		Entity& entity = Level.Create(name, parent);
		entity.Add<World::MeshComponent>()->Mesh = "Cube";
		entity.SetLocal({ .Position = at, .Scale = size });
		return entity;
	}

	static void Run(Game& game, float seconds)
	{
		for (int i = 0; i < std::lround(seconds * 60.0f); i++)
			game.Update(1.0f / 60.0f);
	}

	static ptrdiff_t Count(const std::string& what)
	{
		return std::ranges::count(Probe::Told, what);
	}
};

TEST_F(BehaviourTest, BeginsOnceAndKeepsRunning)
{
	Put("Door", vec3(5.0f, 1.0f, 0.0f)).Add<Probe>()->Speed = 2.0f;
	int steps = 0;
	Probe::OnStep = [&](Game& game, Entity& self)
	{
		steps++;
		World::Transform place = self.Local();
		place.Position.y += self.Get<Probe>()->Speed * Game::StepTime;
		self.SetLocal(place);
	};
	Game game(Level);
	Run(game, 1.0f);
	EXPECT_EQ(Probe::Told, std::vector<std::string>{ "Door begins" });
	EXPECT_EQ(steps, 120);
	EXPECT_NEAR(Level.FindByName("Door")->Local().Position.y, 3.0f, 0.01f);
}

TEST_F(BehaviourTest, HearsOfTriggersAndOfWhatIsBelowIt)
{
	Entity& gate = Level.Create("Gate");
	gate.Add<Probe>();
	Entity& zone = Level.Create("Zone", &gate);
	auto* body = zone.Add<World::BodyComponent>();
	body->Motion = static_cast<int>(World::BodyMotion::Static);
	body->Size = vec3(2.0f, 2.0f, 2.0f);
	body->Trigger = true;
	zone.SetLocal({ .Position = vec3(0.0f, 1.0f, 5.0f) });

	Game game(Level);
	game.Wanted.Move = vec2(0.0f, 1.0f);
	Run(game, 0.9f);
	EXPECT_EQ(Count("Gate touched Player"), 1);
	EXPECT_EQ(Count("Gate left Player"), 0);
	Run(game, 1.0f);
	EXPECT_EQ(Count("Gate left Player"), 1);
	EXPECT_LT(game.Player()->Local().Position.z, 1.5f);
}

TEST_F(BehaviourTest, MayDestroyAnythingAtAnyTime)
{
	Put("One", vec3(-5.0f, 0.5f, 0.0f)).Add<Probe>();
	Put("Two", vec3(5.0f, 0.5f, 0.0f)).Add<Probe>();
	Probe::OnStep = [](Game& game, Entity& self)
	{
		// The polite way for one, and the rude way for the other and itself.
		if (Entity* two = game.Scene().FindByName("Two"); two && &self != two)
			game.Scene().Destroy(two->Id);
		else if (!two)
			game.Destroy(self);
	};
	Game game(Level);
	Run(game, 0.5f);
	EXPECT_FALSE(Level.FindByName("One"));
	EXPECT_FALSE(Level.FindByName("Two"));
	EXPECT_EQ(game.Find<Behaviours>()->Count(), 0u);
}

TEST_F(BehaviourTest, IsStoppedWhenItThrows)
{
	Put("Bad", vec3(5.0f, 0.5f, 0.0f)).Add<Probe>();
	int steps = 0;
	Probe::OnStep = [&](Game&, Entity&)
	{
		steps++;
		throw std::runtime_error("no ammunition");
	};
	Game game(Level);
	Run(game, 0.5f);
	EXPECT_EQ(steps, 1);
	EXPECT_FALSE(Level.FindByName("Bad")->Find("Probe")->Enabled);
}

TEST_F(BehaviourTest, SpawnsWhatAFileHolds)
{
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / "IzEngine.Prefabs";
	std::filesystem::create_directories(folder);
	{
		World::Scene crate;
		crate.Create("Environment").Add<World::EnvironmentComponent>();
		crate.EditMaterial("scene/Gold", { { "Roughness", 0.25f } });
		Entity& box = crate.Create("Crate");
		auto* mesh = box.Add<World::MeshComponent>();
		mesh->Mesh = "Cube";
		mesh->Material = "scene/Gold";
		box.Add<World::BodyComponent>();
		box.Add<Probe>();
		crate.Create("Lid", &box).SetLocal({ .Position = vec3(0.0f, 0.5f, 0.0f) });
		std::string error;
		ASSERT_TRUE(World::SceneFile::SaveTo(crate, folder / "Crate.iz", error)) << error;
	}
	Put("Spawner", vec3(20.0f, 0.5f, 0.0f)).Add<Probe>();
	Probe::OnBegin = [](Game& game, Entity& self)
	{
		if (self.Name != "Spawner")
			return;
		for (int i = 0; i < 3; i++)
			game.Spawn("Crate", { .Position = vec3(static_cast<float>(i) * 3.0f, 4.0f, 0.0f) });
	};
	const Ref<PrefabStore> prefabs = CreateRef<PrefabStore>();
	prefabs->Folder = folder;
	const size_t before = Level.Count();
	Game game(Level, { .Prefabs = prefabs });
	Run(game, 2.0f);

	EXPECT_EQ(Level.Count(), before + 6);
	EXPECT_EQ(Count("Crate begins"), 3);
	const Entity& crate = *Level.FindByName("Crate");
	EXPECT_NEAR(crate.World()[3].y, 0.5f, 0.05f) << "it fell";
	const Ref<Assets::Material> gold = Level.Library.FindMaterial(crate.Get<World::MeshComponent>()->Material);
	ASSERT_TRUE(gold);
	EXPECT_FLOAT_EQ(gold->Roughness, 0.25f);
	EXPECT_THROW(game.Spawn("Nothing", {}), std::runtime_error);
	std::filesystem::remove(folder / "Crate.iz");
}

TEST_F(BehaviourTest, ShootsAndPushes)
{
	Entity& target = Put("Target", vec3(0.0f, 1.0f, 0.0f), vec3(1.0f, 2.0f, 1.0f));
	target.Add<World::BodyComponent>();
	target.Add<Probe>();
	int shots = 0;
	Probe::OnStep = [&](Game& game, Entity&)
	{
		if (!game.Pressed("Fire"))
			return;

		shots++;
		const vec3 from = game.View.Position;
		const std::optional<Sight> seen = game.Trace(from, from + game.View.Forward() * 50.0f, game.Player());
		if (seen && seen->Entity)
			game.Push(*seen->Entity, game.View.Forward() * 1000.0f);
	};
	Game game(Level);
	Run(game, 0.5f);
	game.Wanted.Actions = { "Fire" };
	Run(game, 0.5f);
	EXPECT_EQ(shots, 1) << "holding it is one shot";
	EXPECT_LT(target.World()[3].z, -1.0f);
	game.Wanted.Actions.clear();
	Run(game, 0.1f);
	game.Wanted.Actions = { "Fire" };
	Run(game, 0.1f);
	EXPECT_EQ(shots, 2);

	game.Push(*game.Player(), vec3(0.0f, 80.0f * 6.0f, 0.0f));
	Run(game, 0.2f);
	EXPECT_GT(game.Player()->Local().Position.y, 0.5f);
	game.Place(*game.Player(), vec3(-10.0f, 0.0f, -10.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
	Run(game, 0.1f);
	EXPECT_NEAR(game.Player()->Local().Position.x, -10.0f, 0.05f);
	EXPECT_EQ(game.Velocity(*game.Player()), vec3(0.0f));
}

TEST_F(BehaviourTest, GoesFromSceneToScene)
{
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / "IzEngine.Levels";
	std::filesystem::create_directories(folder);
	{
		World::Scene second;
		second.Create("Environment").Add<World::EnvironmentComponent>()->Fog = true;
		second.EditMaterial("scene/Gold", { { "Roughness", 0.25f } });
		Entity& door = second.Create("Door");
		door.Add<World::MeshComponent>()->Material = "scene/Gold";
		door.Get<World::MeshComponent>()->Mesh = "engine/Cube";
		door.SetLocal({ .Position = vec3(0.0f, -0.5f, 0.0f), .Scale = vec3(20.0f, 1.0f, 20.0f) });
		door.Add<Probe>();
		std::string error;
		ASSERT_TRUE(World::SceneFile::SaveTo(second, folder / "Second.iz", error)) << error;
	}
	Put("Lift", vec3(20.0f, 0.5f, 0.0f)).Add<Probe>();
	const Ref<PrefabStore> prefabs = CreateRef<PrefabStore>();
	prefabs->Folder = folder;
	prefabs->Give("First", Ref<World::Scene>(Level.Copy()));
	const Ref<World::Scene> thing = CreateRef<World::Scene>();
	thing->Library.Add(Assets::Shapes::Cube("Thing"));
	thing->Create("Thing").Add<World::MeshComponent>()->Mesh = "Thing";
	prefabs->Give("Thing", thing);

	std::string next = "Second";
	float left = 0.0f;
	Probe::OnStep = [&](Game& game, Entity& self)
	{
		if (game.Time() < 0.5f)
			return;

		left = game.Time();
		game.Enter(next);
		EXPECT_TRUE(game.Scene().Find(self.Id)) << "this step still ends here";
	};
	Game game(Level, { .Prefabs = prefabs });
	const World::EntityId lift = Level.FindByName("Lift")->Id;
	game.Spawn("Thing", {});
	EXPECT_TRUE(Level.Library.Contains("Thing"));
	Run(game, 0.75f);

	EXPECT_NEAR(left, 0.5f, 0.02f);
	EXPECT_LT(game.Time(), 0.3f) << "it begins anew";
	EXPECT_EQ(Count("Lift begins"), 1);
	EXPECT_EQ(Count("Door begins"), 1);
	EXPECT_FALSE(Level.FindByName("Lift"));
	EXPECT_FALSE(Level.Library.Contains("Cube"));
	EXPECT_FALSE(Level.Library.Contains("Thing"));
	game.Spawn("Thing", {});
	EXPECT_TRUE(Level.Library.Contains("Thing")) << "a prefab brings its assets into each scene";
	EXPECT_NEAR(game.Space->Trace(vec3(3.0f, 5.0f, 0.0f), vec3(3.0f, -5.0f, 0.0f))->Position.y, 0.0f, 1e-3f)
		<< "the shapes of the engine are in every scene";
	const std::vector<World::Component*>& skies = Level.Of(World::EnvironmentComponent::TypeName);
	ASSERT_EQ(skies.size(), 1u);
	EXPECT_TRUE(static_cast<const World::EnvironmentComponent*>(skies.front()->Object())->Fog);
	const Ref<Assets::Material> gold =
		Level.Library.FindMaterial(Level.FindByName("Door")->Get<World::MeshComponent>()->Material);
	ASSERT_TRUE(gold);
	EXPECT_FLOAT_EQ(gold->Roughness, 0.25f);

	// Back again, twice, and it is as it was.
	next = "First";
	Run(game, 0.5f);
	ASSERT_TRUE(Level.FindByName("Lift"));
	EXPECT_EQ(Level.FindByName("Lift")->Id, lift);
	EXPECT_NEAR(game.Player()->Local().Position.y, 0.0f, 0.05f) << "the floor is solid again";
	EXPECT_EQ(Count("Lift begins"), 2);
	Run(game, 0.6f);
	EXPECT_EQ(Count("Lift begins"), 3);

	// What is not there stops who asked for it, and nothing else.
	next = "Nowhere";
	Run(game, 1.0f);
	EXPECT_FALSE(Level.FindByName("Lift")->Find("Probe")->Enabled);
	EXPECT_GT(game.Time(), 1.0f);
	std::filesystem::remove(folder / "Second.iz");
}
