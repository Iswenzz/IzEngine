#include "Game.hpp"

#include "Behaviour.hpp"
#include "Bodies.hpp"
#include "Characters.hpp"
#include "Sounds.hpp"

#include "Engine/Plugins/Registry.hpp"
#include "Engine/Renderer/2D/Draw2D.hpp"
#include "Engine/Renderer/3D/DrawScene.hpp"

namespace IzEngine::Play
{
	constexpr float MostBehind = 0.1f;
	constexpr uint32_t SpareBodies = 16384;

	class Animations : public System
	{
	public:
		void Frame(Game& game, float delta) override
		{
			Render::Animator::Advance(game.Scene(), delta);
		}
	};

	static bool AddOwn()
	{
		Registry::Add(std::string(),
			SystemType{ "Physics", "Makes the scene solid and lets bodies fall", 100,
				[]() -> Scope<System> { return CreateScope<Bodies>(); } });
		Registry::Add(std::string(),
			SystemType{ "Characters", "Moves the player and whoever else walks", 200,
				[]() -> Scope<System> { return CreateScope<Characters>(); } });
		Registry::Add(std::string(), SystemType{ "Behaviours", "Runs the game's own code", 300, []() -> Scope<System> {
													return CreateScope<Behaviours>();
												} });
		Registry::Add(std::string(),
			SystemType{ "Animations", "Moves what a mesh brings along", 400,
				[]() -> Scope<System> { return CreateScope<Animations>(); } });
		Registry::Add(std::string(), SystemType{ "Sounds", "Lets the scene be heard", 500, []() -> Scope<System> {
													return CreateScope<Sounds>();
												} });
		return true;
	}

	static std::vector<const SystemType*> InOrder()
	{
		[[maybe_unused]] static const bool ready = AddOwn();
		std::vector<const SystemType*> types;
		for (const Registered<SystemType>& type : Registry::All<SystemType>())
			types.push_back(type.Item);

		std::ranges::stable_sort(types, {}, &SystemType::Order);
		return types;
	}

	void System::Begin(Game& game) { }

	void System::Step(Game& game, float delta) { }

	void System::Frame(Game& game, float delta) { }

	void System::Draw(Game& game) { }

	Game::Game(World::Scene& scene, GameOptions options) : Played(scene), Chosen(std::move(options))
	{
		if (!Chosen.Shapes)
			Chosen.Shapes = CreateRef<ShapeStore>();
		if (!Chosen.Prefabs)
			Chosen.Prefabs = CreateRef<PrefabStore>();

		Library = Physics::Solvers::Find(Chosen.Solver);
		if (Library)
			Space = Library->Create({ .MostBodies = static_cast<uint32_t>(scene.Count()) + SpareBodies });

		for (const SystemType* type : InOrder())
			Systems.push_back(type->Create());
		for (const Scope<System>& system : Systems)
			system->Begin(*this);
		Update(0.0f);
	}

	Game::~Game()
	{
		while (!Systems.empty())
			Systems.pop_back();
	}

	// After a stall the game goes on from where it was, instead of catching up.
	void Game::Update(float delta)
	{
		for (const std::string& action : Wanted.Actions)
		{
			if (!Held.contains(action))
				Fresh.insert(action);
		}
		Held = Wanted.Actions;

		Behind = std::min(Behind + std::max(delta, 0.0f), MostBehind);
		while (Behind >= StepTime)
		{
			Behind -= StepTime;
			Steps++;
			for (const Scope<System>& system : Systems)
				system->Step(*this, StepTime);
			Fresh.clear();
			Clean();
		}
		for (const Scope<System>& system : Systems)
			system->Frame(*this, delta);
		Clean();
	}

	void Game::Draw(RHI::Texture& picture)
	{
		Draw2D::Into(picture,
			[this]
			{
				for (const Scope<System>& system : Systems)
					system->Draw(*this);
			});
		Clean();
	}

	void Game::Clean()
	{
		for (const World::EntityId id : std::exchange(Leaving, {}))
		{
			if (Played.Find(id))
				Played.Destroy(id);
		}
	}

	World::Scene& Game::Scene() const
	{
		return Played;
	}

	const GameOptions& Game::Options() const
	{
		return Chosen;
	}

	const Physics::Solver* Game::Solver() const
	{
		return Library;
	}

	float Game::Time() const
	{
		return static_cast<float>(static_cast<double>(Steps) * StepTime);
	}

	// Where this picture is between the last two steps, from zero to one.
	float Game::Blend() const
	{
		return Behind / StepTime;
	}

	World::Entity* Game::Player() const
	{
		Characters* characters = Find<Characters>();
		const Character* player = characters ? characters->Player(*this) : nullptr;
		return player ? Played.Find(player->Entity) : nullptr;
	}

	bool Game::Holds(std::string_view action) const
	{
		return Wanted.Actions.contains(action);
	}

	// Only in the step after the key went down.
	bool Game::Pressed(std::string_view action) const
	{
		return Fresh.contains(action);
	}

	// Several entities of a file come in one more, which has its name.
	World::Entity& Game::Spawn(const std::string& prefab, const World::Transform& at, World::Entity* parent)
	{
		const World::Scene& from = Chosen.Prefabs->Take(prefab, Played);
		if (from.Roots().empty())
			throw std::runtime_error(std::format("the prefab {} is empty", prefab));

		if (from.Roots().size() == 1)
		{
			World::Entity& made = Played.Plant(*from.Roots().front(), parent);
			made.SetLocal({ at.Position, at.Rotation, at.Scale * made.Local().Scale });
			return made;
		}
		World::Entity& made = Played.Create(from.Name, parent);
		made.SetLocal(at);
		for (const World::Entity* root : from.Roots())
			Played.Plant(*root, &made);
		return made;
	}

	// At the end of the step: until then everyone may still look at it.
	void Game::Destroy(const World::Entity& entity)
	{
		Leaving.push_back(entity.Id);
	}

	std::optional<Sight> Game::Trace(const vec3& from, const vec3& to, const World::Entity* ignored) const
	{
		if (!Space)
			return {};

		const std::optional<Physics::RayHit> hit = Space->Trace(from, to, ignored ? ignored->Id : 0);
		if (!hit)
			return {};
		return Sight{ Played.Find(hit->Owner), hit->Distance, hit->Position, hit->Normal };
	}

	void Game::Place(World::Entity& entity, const vec3& position, const glm::quat& rotation)
	{
		World::Transform place = World::Transform::FromMatrix(entity.World());
		place.Position = position;
		place.Rotation = rotation;
		entity.Parent() ? entity.SetWorld(place.Matrix()) : entity.SetLocal(place);

		if (Characters* characters = Find<Characters>())
			characters->Place(entity.Id, position, rotation);
		if (Bodies* bodies = Find<Bodies>())
			bodies->Place(*this, entity.Id, { position, rotation });
	}

	vec3 Game::Velocity(const World::Entity& entity) const
	{
		if (Characters* characters = Find<Characters>())
		{
			if (const Character* who = characters->Find(entity.Id))
				return who->Velocity;
		}
		const Bodies* bodies = Find<Bodies>();
		const Physics::BodyId body = bodies ? bodies->Find(entity.Id) : Physics::NoBody;
		return body != Physics::NoBody ? Space->Velocity(body) : vec3(0.0f);
	}

	void Game::SetVelocity(const World::Entity& entity, const vec3& velocity)
	{
		if (Characters* characters = Find<Characters>())
		{
			if (Character* who = characters->Find(entity.Id))
			{
				who->Velocity = velocity;
				who->OnGround &= velocity.y <= 0.0f;
				return;
			}
		}
		const Bodies* bodies = Find<Bodies>();
		const Physics::BodyId body = bodies ? bodies->Find(entity.Id) : Physics::NoBody;
		if (body != Physics::NoBody)
			Space->SetVelocity(body, velocity);
	}

	// In kilograms times metres in a second. Whoever walks weighs eighty.
	void Game::Push(const World::Entity& entity, const vec3& impulse)
	{
		Characters* characters = Find<Characters>();
		if (characters && characters->Find(entity.Id))
		{
			SetVelocity(entity, Velocity(entity) + impulse / Physics::WalkerDesc().Mass);
			return;
		}
		const Bodies* bodies = Find<Bodies>();
		const Physics::BodyId body = bodies ? bodies->Find(entity.Id) : Physics::NoBody;
		if (body != Physics::NoBody)
			Space->Push(body, impulse);
	}

	// One of the scene's sounds, by its id or name. Without a place it is as loud everywhere.
	void Game::MakeSound(const std::string& sound, const std::optional<vec3>& at, float volume, float radius)
	{
		if (Sounds* sounds = Find<Sounds>())
			sounds->Play(*this, sound, at, volume, radius);
	}

	// Once what its sound component says.
	void Game::MakeSound(const World::Entity& entity)
	{
		const auto* sound = entity.Get<World::SoundComponent>();
		if (!sound)
			return;

		const bool everywhere = sound->Kind == static_cast<int>(World::SoundKind::Music)
			|| sound->Kind == static_cast<int>(World::SoundKind::Ambience);
		MakeSound(sound->Sound, everywhere ? std::nullopt : std::optional(vec3(entity.World()[3])), sound->Volume,
			sound->Radius);
	}
}
