#pragma once
#include "Game.hpp"

namespace IzEngine::Play
{
	struct MovingBody
	{
		World::EntityId Entity = 0;
		Physics::BodyId Body = Physics::NoBody;
		Physics::Motion Motion = Physics::Motion::Dynamic;
		vec3 Scale = vec3(1.0f);
		Physics::BodyState Before; // At the last two steps. The picture lies between them.
		Physics::BodyState Now;
		bool Moves = false;
	};

	// Makes what can be seen solid, together with what was made to stop a player, and lets the bodies among it fall.
	struct KnownBody
	{
		std::vector<Physics::BodyId> Bodies;
		size_t Make = 0;
	};

	class API Bodies : public System
	{
	public:
		void Begin(Game& game) override;
		void Step(Game& game, float delta) override;
		void Frame(Game& game, float delta) override;

		Physics::BodyId Find(World::EntityId entity) const;
		void Place(Game& game, World::EntityId entity, const Physics::BodyState& at);
		size_t Count() const;

	private:
		std::unordered_map<World::EntityId, KnownBody> Known;
		std::vector<MovingBody> Moving;
		uint32_t Structure = 0;

		void Take(Game& game);
	};
}
