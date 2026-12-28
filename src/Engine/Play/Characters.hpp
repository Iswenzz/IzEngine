#pragma once
#include "Game.hpp"

namespace IzEngine::Play
{
	// Somebody who walks: the player, or one that stands there until something else moves it.
	struct Character
	{
		World::EntityId Entity = 0;
		World::EntityId Eyes = 0; // The camera below it, if it has one.
		World::Transform EyesAt;
		Scope<Physics::Walker> Walker; // None without physics.
		vec3 Start = vec3(0.0f);
		float StartYaw = 0.0f;

		vec3 Position = vec3(0.0f); // Of its feet.
		vec3 Before = vec3(0.0f);
		vec3 Velocity = vec3(0.0f);
		float Yaw = 0.0f; // Degrees to the right of straight ahead, and up.
		float Pitch = 0.0f;
		bool OnGround = false;
		bool IsCrouched = false;
		bool HeldJump = false;

		float SinceGround = 1.0f;
		float SinceJump = 1.0f; // Since a jump was asked for and not done yet.
		float Low = 0.0f;		// How far the eyes have gone down for a crouch, from zero to one.
		float Step = 0.0f;		// What the eyes still have to follow of a stair.
	};

	class API Characters : public System
	{
	public:
		void Begin(Game& game) override;
		void Step(Game& game, float delta) override;
		void Frame(Game& game, float delta) override;

		Character* Player(const Game& game);
		Character* Find(World::EntityId entity);
		void Place(World::EntityId entity, const vec3& position, const glm::quat& rotation);

	private:
		std::vector<Character> Walking;
		float Lowest = 0.0f; // Whoever falls below begins again.
		uint32_t Structure = 0;

		void Take(Game& game);
		void Turn(Game& game);
		static void Place(Character& who, const vec3& position, float yaw);
		static void MakePlayer(Game& game);
		static void Move(Game& game, Character& who, const World::CharacterComponent& self, float delta);
	};
}
