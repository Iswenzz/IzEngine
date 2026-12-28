#pragma once
#include "Game.hpp"

namespace IzEngine::Play
{
	struct Contact
	{
		World::Entity* Self = nullptr;	// Whose touch it is, or something below it.
		World::Entity* Other = nullptr; // None if it is gone.
		vec3 Position = vec3(0.0f);
		vec3 Normal = vec3(0.0f); // From this one to the other.
		float Speed = 0.0f;		  // They ran into each other with.
	};

	// What an entity does while a scene is played: the code of a game. One that throws is stopped, and the log says why.
	class API Behaviour
	{
	public:
		virtual ~Behaviour() = default;
		virtual void Begin(Game& game);
		virtual void Step(Game& game, float delta);	 // Always as long, as often as time needs.
		virtual void Frame(Game& game, float delta); // Once for each picture.
		virtual void Draw(Game& game);				 // Over the picture, with Draw2D or Text.
		virtual void Touched(Game& game, const Contact& contact);
		virtual void Parted(Game& game, const Contact& contact);
	};

	// Added as a component is, with ComponentTypes::Add. Its fields are set in the Editor.
	template <typename T>
	class BehaviourOf : public World::ComponentOf<T>, public Behaviour
	{
	};

	struct RunningBehaviour
	{
		World::EntityId Entity = 0;
		World::Component* Part = nullptr;
		Behaviour* Code = nullptr;
		bool Begun = false;
	};

	class API Behaviours : public System
	{
	public:
		void Step(Game& game, float delta) override;
		void Frame(Game& game, float delta) override;
		void Draw(Game& game) override;

		size_t Count() const;

	private:
		std::vector<RunningBehaviour> Running;
		std::unordered_map<World::EntityId, std::vector<size_t>> ByEntity;
		uint32_t Structure = 0;

		void Take(const Game& game);
		void Tell(Game& game);
		bool IsHere(const Game& game, const RunningBehaviour& one) const;
		void Run(const Game& game, RunningBehaviour& one, const std::function<void(RunningBehaviour& one)>& code) const;
		void Each(const Game& game, const std::function<void(RunningBehaviour& one)>& code);
	};
}
