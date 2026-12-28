#include "Behaviour.hpp"

#include "Engine/Core/Base/Log.hpp"

#include <unordered_set>

namespace IzEngine::Play
{
	using World::Component;
	using World::Entity;

	void Behaviour::Begin(Game& game) { }

	void Behaviour::Step(Game& game, float delta) { }

	void Behaviour::Frame(Game& game, float delta) { }

	void Behaviour::Draw(Game& game) { }

	void Behaviour::Touched(Game& game, const Contact& contact) { }

	void Behaviour::Parted(Game& game, const Contact& contact) { }

	void Behaviours::Take(const Game& game)
	{
		const World::Scene& scene = game.Scene();
		if (Structure == scene.Structure())
			return;

		std::unordered_set<const Component*> begun;
		for (const RunningBehaviour& one : Running)
		{
			if (one.Begun && IsHere(game, one))
				begun.insert(one.Part);
		}
		Structure = scene.Structure();
		Running.clear();
		ByEntity.clear();
		for (const World::ComponentType* type : World::ComponentTypes::All())
		{
			if (!dynamic_cast<const Behaviour*>(type->Defaults.get()))
				continue;
			for (Component* part : scene.Of(type->Name))
			{
				ByEntity[part->Owner->Id].push_back(Running.size());
				Running.push_back({ part->Owner->Id, part, dynamic_cast<Behaviour*>(part), begun.contains(part) });
			}
		}
	}

	// Code may destroy anything at any time, itself included.
	bool Behaviours::IsHere(const Game& game, const RunningBehaviour& one) const
	{
		if (Structure == game.Scene().Structure())
			return true;

		const Entity* entity = game.Scene().Find(one.Entity);
		return entity
			&& std::ranges::any_of(entity->Components(),
				[&](const World::ComponentPtr& part) { return part.get() == one.Part; });
	}

	void Behaviours::Run(const Game& game, RunningBehaviour& one,
		const std::function<void(RunningBehaviour& one)>& code) const
	{
		if (!IsHere(game, one) || !one.Part->Enabled)
			return;

		std::string error;
		try
		{
			code(one);
			return;
		}
		catch (const std::exception& e)
		{
			error = e.what();
		}
		catch (...)
		{
			error = "something that is no exception";
		}
		if (!IsHere(game, one))
			return;

		one.Part->Enabled = false;
		Log::WriteLine(Channel::Error, "{} of {} was stopped: {}", one.Part->Type(), one.Part->Owner->Name, error);
	}

	// What comes while it runs has its turn the next time.
	void Behaviours::Each(const Game& game, const std::function<void(RunningBehaviour& one)>& code)
	{
		for (RunningBehaviour& one : Running)
			Run(game, one, code);
	}

	// Whatever is above what was touched is told too: a door hears from its handle.
	void Behaviours::Tell(Game& game)
	{
		if (!game.Space)
			return;

		for (const Physics::Touch& touch : game.Space->Touches())
		{
			for (const bool turned : { false, true })
			{
				const World::EntityId self = turned ? touch.B : touch.A;
				const World::EntityId other = turned ? touch.A : touch.B;
				std::vector<size_t> told;
				for (const Entity* above = game.Scene().Find(self); above; above = above->Parent())
				{
					if (const auto it = ByEntity.find(above->Id); it != ByEntity.end())
						told.insert(told.end(), it->second.begin(), it->second.end());
				}
				for (const size_t index : told)
					Run(game, Running[index],
						[&](const RunningBehaviour& one)
						{
							const Contact contact = { game.Scene().Find(self), game.Scene().Find(other), touch.Position,
								turned ? -touch.Normal : touch.Normal, touch.Speed };
							touch.Begins ? one.Code->Touched(game, contact) : one.Code->Parted(game, contact);
						});
			}
		}
	}

	void Behaviours::Draw(Game& game)
	{
		Take(game);
		Each(game,
			[&](RunningBehaviour& one)
			{
				if (one.Begun)
					one.Code->Draw(game);
			});
	}

	void Behaviours::Step(Game& game, float delta)
	{
		Take(game);
		Each(game,
			[&](RunningBehaviour& one)
			{
				if (!std::exchange(one.Begun, true))
					one.Code->Begin(game);
			});
		Tell(game);
		Each(game, [&](const RunningBehaviour& one) { one.Code->Step(game, delta); });
	}

	void Behaviours::Frame(Game& game, float delta)
	{
		Each(game,
			[&](const RunningBehaviour& one)
			{
				if (one.Begun)
					one.Code->Frame(game, delta);
			});
	}

	size_t Behaviours::Count() const
	{
		return Running.size();
	}
}
