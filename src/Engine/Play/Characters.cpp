#include "Characters.hpp"

#include "Movement.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::Play
{
	using World::CharacterComponent;
	using World::Entity;

	constexpr float EyeLevel = 0.92f; // Of its height, without a camera of its own.
	constexpr float CrouchedHeight = 0.6f;
	constexpr float Grace = 0.1f; // Seconds a jump may come too early or too late.
	constexpr float EasySlope = 0.35f;
	constexpr float FallsFor = 30.0f;

	static glm::quat Level(float yaw)
	{
		return glm::angleAxis(glm::radians(-yaw), vec3(0.0f, 1.0f, 0.0f));
	}

	static float YawOf(const glm::quat& rotation)
	{
		const vec3 right = rotation * vec3(1.0f, 0.0f, 0.0f);
		return glm::degrees(std::atan2(right.z, right.x));
	}

	static const CharacterComponent* Self(const Game& game, const Character& who)
	{
		const Entity* entity = game.Scene().Find(who.Entity);
		return entity ? entity->Get<CharacterComponent>() : nullptr;
	}

	static std::optional<Camera> StartOf(const World::Scene& scene)
	{
		for (const World::Component* component : scene.Of(World::CameraComponent::TypeName))
		{
			const auto& camera = *static_cast<const World::CameraComponent*>(component->Object());
			if (!camera.Start)
				continue;

			const World::Transform place = World::Transform::FromMatrix(component->Owner->World());
			Camera start;
			start.Position = place.Position;
			start.Rotation = place.Rotation;
			start.FieldOfView = camera.FieldOfView;
			return start;
		}
		return {};
	}

	static Physics::WalkerDesc Shape(const CharacterComponent& self)
	{
		return { .Radius = self.Radius,
			.Height = self.Height,
			.MaxSlope = self.MaxSlope,
			.StepHeight = self.StepHeight,
			.Owner = self.Owner ? self.Owner->Id : 0 };
	}

	// The nearest place with room for the whole body that it can get to, on the same level if there is one. The place
	// itself where there is none.
	static vec3 WithRoom(const Game& game, const CharacterComponent& self, const vec3& feet)
	{
		const Physics::WalkerDesc desc = Shape(self);
		if (!game.Space || game.Space->HasRoom(desc, feet))
			return feet;

		constexpr int rings = 8;
		constexpr int around = 12;
		const vec3 chest = feet + vec3(0.0f, self.Height * 0.75f, 0.0f);
		for (const float highest : { self.StepHeight, self.Height })
		{
			for (int i = 0; i < rings * around; i++)
			{
				const float away = static_cast<float>(i / around) * self.Radius;
				const vec3 side = Level(360.0f / around * static_cast<float>(i % around)) * vec3(0.0f, 0.0f, -away);
				if (away > 0.0f && game.Space->Trace(chest, chest + side, desc.Owner))
					continue;

				for (float up = 0.0f; up <= highest; up += 0.1f)
				{
					const vec3 at = feet + side + vec3(0.0f, up, 0.0f);
					if (game.Space->HasRoom(desc, at))
						return at;
				}
			}
		}
		return feet;
	}

	// Below where the player looks from. Where there is no ground at all, somewhere else is better than falling.
	static vec3 FeetBelow(const Game& game, const CharacterComponent& self, const vec3& eyes)
	{
		const float height = self.Height * EyeLevel;
		if (!game.Space)
			return eyes - vec3(0.0f, height, 0.0f);

		const Assets::Bounds box = game.Scene().Bounds();
		const float reach = Assets::BoundsMath::Valid(box) ? std::max(eyes.y - box.Min.y, 0.0f) + 1.0f : 1.0f;
		std::vector<vec3> from = { eyes };

		if (const std::optional<Camera> start = StartOf(game.Scene()))
			from.push_back(start->Position);
		if (Assets::BoundsMath::Valid(box))
		{
			const vec3 middle = Assets::BoundsMath::Center(box);
			from.push_back(middle);
			from.push_back(vec3(middle.x, box.Max.y + 1.0f, middle.z));
		}
		for (const vec3& at : from)
		{
			const float down = std::max(reach, at.y - box.Min.y + 1.0f);
			const std::optional<Physics::RayHit> ground =
				game.Space->Trace(at, at - vec3(0.0f, down, 0.0f), Shape(self).Owner);
			if (ground && ground->Normal.y > 0.5f)
				return WithRoom(game, self,
					&at == &from.front() && ground->Distance > height ? at - vec3(0.0f, height, 0.0f)
																	  : ground->Position);
		}
		return WithRoom(game, self, eyes - vec3(0.0f, height, 0.0f));
	}

	// For a scene that has none. Where it is there and switched off, nobody walks: the game's code moves the view.
	void Characters::MakePlayer(Game& game)
	{
		World::Scene& scene = game.Scene();
		const std::vector<World::Component*>& all = scene.Of(CharacterComponent::TypeName);
		if (std::ranges::any_of(all, [](const World::Component* component)
				{ return static_cast<const CharacterComponent*>(component->Object())->Player; }))
			return;

		const Camera from = game.Options().Here ? game.Options().From : StartOf(scene).value_or(game.Options().From);
		Entity& player = scene.Create("Player");
		const CharacterComponent& self = *player.Add<CharacterComponent>();
		player.SetLocal({ .Position = FeetBelow(game, self, from.Position), .Rotation = Level(YawOf(from.Rotation)) });
	}

	void Characters::Begin(Game& game)
	{
		const Assets::Bounds box = game.Scene().Bounds();
		Lowest = (Assets::BoundsMath::Valid(box) ? box.Min.y : 0.0f) - FallsFor;

		game.View = game.Options().From;
		MakePlayer(game);
		Take(game);

		Character* player = Player(game);
		if (player && game.Options().Here)
		{
			const CharacterComponent& self = *Self(game, *player);
			const Camera& from = game.Options().From;

			player->Start = FeetBelow(game, self, from.Position);
			player->StartYaw = YawOf(from.Rotation);
			Place(*player, player->Start, player->StartYaw);
			player->Pitch = glm::degrees(std::asin(std::clamp(from.Forward().y, -1.0f, 1.0f)));
		}
	}

	void Characters::Take(Game& game)
	{
		const World::Scene& scene = game.Scene();
		if (Structure == scene.Structure())
			return;

		Structure = scene.Structure();
		std::erase_if(Walking, [&](const Character& who) { return !Self(game, who); });
		for (const World::Component* component : scene.Of(CharacterComponent::TypeName))
		{
			const Entity& entity = *component->Owner;
			if (!component->Enabled || std::ranges::contains(Walking, entity.Id, &Character::Entity))
				continue;

			const auto& self = *static_cast<const CharacterComponent*>(component->Object());
			const World::Transform place = World::Transform::FromMatrix(entity.World());
			Character who;
			who.Entity = entity.Id;
			who.Start = WithRoom(game, self, place.Position);
			who.StartYaw = YawOf(place.Rotation);

			for (const Entity* child : entity.Children())
			{
				if (!child->Get<World::CameraComponent>())
					continue;
				who.Eyes = child->Id;
				who.EyesAt = child->Local();
				break;
			}
			if (game.Space)
				who.Walker = game.Space->Walk(Shape(self), who.Start);
			Place(who, who.Start, who.StartYaw);
			Walking.push_back(std::move(who));
		}
	}

	Character* Characters::Player(const Game& game)
	{
		for (Character& who : Walking)
		{
			const CharacterComponent* self = Self(game, who);
			if (self && self->Player)
				return &who;
		}
		return nullptr;
	}

	Character* Characters::Find(World::EntityId entity)
	{
		const auto it = std::ranges::find(Walking, entity, &Character::Entity);
		return it != Walking.end() ? &*it : nullptr;
	}

	void Characters::Place(World::EntityId entity, const vec3& position, const glm::quat& rotation)
	{
		if (Character* who = Find(entity))
			Place(*who, position, YawOf(rotation));
	}

	void Characters::Place(Character& who, const vec3& position, float yaw)
	{
		who.Position = who.Before = position;
		who.Velocity = vec3(0.0f);
		who.Yaw = yaw;
		who.Pitch = who.Step = 0.0f;
		if (who.Walker)
			who.Walker->Place(position);
	}

	void Characters::Turn(Game& game)
	{
		const vec2 turn = std::exchange(game.Wanted.Look, vec2(0.0f));
		if (Character* player = Player(game))
		{
			player->Yaw = std::remainder(player->Yaw + turn.x, 360.0f);
			player->Pitch = std::clamp(player->Pitch + turn.y, -89.0f, 89.0f);
		}
	}

	void Characters::Move(Game& game, Character& who, const CharacterComponent& self, float delta)
	{
		const Controls none;
		const Controls& wanted = self.Player ? game.Wanted : none;

		who.SinceJump = wanted.Jump && !who.HeldJump ? 0.0f : who.SinceJump + delta;
		who.HeldJump = wanted.Jump;
		who.SinceGround = who.OnGround ? 0.0f : who.SinceGround + delta;

		// It stays down for as long as there is no room above it.
		if (wanted.Crouch != who.IsCrouched
			&& (!who.Walker || who.Walker->SetHeight(wanted.Crouch ? self.Height * CrouchedHeight : self.Height)))
			who.IsCrouched = wanted.Crouch;

		const glm::quat heading = Level(who.Yaw);
		MovementStep step{ self, wanted, heading,
			heading * glm::angleAxis(glm::radians(who.Pitch), vec3(1.0f, 0.0f, 0.0f)), delta, who.OnGround,
			who.IsCrouched, who.SinceJump < Grace && who.SinceGround < Grace,
			who.OnGround && who.Walker ? who.Walker->GroundVelocity() : vec3(0.0f), who.Velocity };

		const Movement* movement = Movements::Find(who.Walker ? self.Movement : "Fly");
		if (!movement)
			movement = Movements::Find("Walk");

		movement->Step(step);
		if (step.Jumped)
			who.SinceJump = who.SinceGround = 1.0f;

		who.Before = who.Position;
		if (!who.Walker)
		{
			who.Velocity = step.Velocity;
			who.Position += who.Velocity * delta;
			return;
		}
		who.Walker->Move(step.Velocity, delta);
		who.Position = who.Walker->Position();
		who.Velocity = who.Walker->Velocity();

		// On its way up it has left the ground, however near that still is.
		const bool stood = who.OnGround;
		who.OnGround = who.Walker->IsOnGround() && who.Velocity.y - who.Walker->GroundVelocity().y < 0.1f;

		// The body is up a stair at once. The eyes follow what is steeper than an easy slope.
		if (stood && who.OnGround)
		{
			const vec3 way = who.Position - who.Before;
			const float climbed = way.y - who.Walker->GroundVelocity().y * delta;
			const float easy = glm::length(vec2(way.x, way.z)) * EasySlope;
			const float stair = climbed - std::clamp(climbed, -easy, easy);

			who.Step += stair;
			who.Before.y += stair;
		}
	}

	void Characters::Step(Game& game, float delta)
	{
		Take(game);
		Turn(game);
		for (Character& who : Walking)
		{
			const CharacterComponent* self = Self(game, who);
			if (!self)
				continue;

			Move(game, who, *self, delta);
			if (who.Position.y < Lowest)
				Place(who, who.Start, who.StartYaw);
		}
	}

	void Characters::Frame(Game& game, float delta)
	{
		Turn(game);
		const Character* player = Player(game);

		for (Character& who : Walking)
		{
			Entity* entity = game.Scene().Find(who.Entity);
			const CharacterComponent* self = Self(game, who);
			if (!self)
				continue;

			const float low = who.IsCrouched ? 1.0f : 0.0f;
			who.Low += (low - who.Low) * (1.0f - std::exp(-delta * 14.0f));
			who.Step *= std::exp(-delta * 14.0f);

			World::Transform place;
			place.Position = glm::mix(who.Before, who.Position, game.Blend());
			place.Rotation = Level(who.Yaw);
			place.Scale = World::Transform::FromMatrix(entity->World()).Scale;
			entity->Parent() ? entity->SetWorld(place.Matrix()) : entity->SetLocal(place);

			World::Transform eyes = who.EyesAt;
			if (!who.Eyes)
				eyes.Position.y = self->Height * EyeLevel;

			eyes.Position.y = eyes.Position.y * glm::mix(1.0f, CrouchedHeight, who.Low) - who.Step;
			eyes.Rotation = glm::angleAxis(glm::radians(who.Pitch), vec3(1.0f, 0.0f, 0.0f));

			Entity* camera = game.Scene().Find(who.Eyes);
			if (camera)
				camera->SetLocal(eyes);
			if (&who != player)
				continue;

			game.View.Position = place.Position + place.Rotation * (eyes.Position * place.Scale);
			game.View.Rotation = place.Rotation * eyes.Rotation;
			if (const auto* lens = camera ? camera->Get<World::CameraComponent>() : nullptr)
			{
				game.View.FieldOfView = lens->FieldOfView;
				game.View.Near = lens->Near;
				game.View.Far = lens->Far;
			}
		}
	}
}
