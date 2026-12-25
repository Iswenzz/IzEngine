#include "History.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::World
{
	using nlohmann::json;

	EntityState History::Capture(const Scene& scene, EntityId id)
	{
		EntityState state;
		state.Id = id;
		Entity* entity = scene.Find(id);
		if (!entity)
			return state;

		state.Data = SceneFile::SaveEntities({ &entity, 1 }, false)[0];
		state.Parent = entity->Parent() ? entity->Parent()->Id : 0;

		const std::vector<Entity*>& siblings = entity->Parent() ? entity->Parent()->Children() : scene.Roots();
		const auto at = std::ranges::find(siblings, entity);

		if (at != siblings.end() && at + 1 != siblings.end())
			state.Next = (*(at + 1))->Id;
		return state;
	}

	static json EditsOf(const Scene& scene, const std::string& material)
	{
		const auto it = scene.MaterialEdits.find(material);
		return it == scene.MaterialEdits.end() ? json() : it->second;
	}

	// Entities made or destroyed in between are found by themselves; destroyed ones must be named here.
	void History::Begin(Scene& scene, const std::string& label, std::span<const EntityId> entities,
		std::span<const std::string> materials, std::span<const EntityId> selected)
	{
		if (!Depth++)
		{
			Pending = {};
			Pending.Label = label;
			Pending.SelectedBefore.assign(selected.begin(), selected.end());
			Pending.SourcesBefore = scene.Sources;
			Named.clear();
			Known.clear();
			scene.Each([&](Entity& entity) { Known.insert(entity.Id); });
		}
		for (const EntityId id : entities)
		{
			if (Known.contains(id) && Named.insert(id).second)
				Pending.Before.push_back(Capture(scene, id));
		}
		for (const std::string& material : materials)
		{
			if (!Pending.MaterialsBefore.contains(material))
				Pending.MaterialsBefore[material] = EditsOf(scene, material);
		}
	}

	HistoryStep History::Collect(Scene& scene)
	{
		std::vector<EntityId> fresh;
		size_t kept = 0;

		scene.Each(
			[&](Entity& entity)
			{
				if (Known.contains(entity.Id))
					kept++;
				else
					fresh.push_back(entity.Id);
			});
		size_t gone = 0;
		HistoryStep step = std::move(Pending);
		std::vector<EntityState> before;

		for (EntityState& state : step.Before)
		{
			EntityState after = Capture(scene, state.Id);
			gone += after.Data.is_null() && !state.Data.is_null() ? 1 : 0;
			if (after == state)
				continue;

			before.push_back(std::move(state));
			step.After.push_back(std::move(after));
		}
		if (kept + gone != Known.size())
			Log::WriteLine(Channel::Error, "{}: {} entities went without being named, and cannot be brought back",
				step.Label, Known.size() - kept - gone);

		std::ranges::sort(fresh);
		std::unordered_set<EntityId> left(fresh.begin(), fresh.end());
		const std::function<void(Entity*)> add = [&](Entity* entity)
		{
			if (!left.contains(entity->Id))
				return;
			if (entity->Parent())
				add(entity->Parent());
			if (!left.erase(entity->Id))
				return;

			before.push_back({ entity->Id });
			step.After.push_back(Capture(scene, entity->Id));
		};
		for (const EntityId id : fresh)
			add(scene.Find(id));

		step.Before = std::move(before);
		for (auto it = step.MaterialsBefore.begin(); it != step.MaterialsBefore.end();)
		{
			const json now = EditsOf(scene, it->first);
			if (now == it->second)
			{
				it = step.MaterialsBefore.erase(it);
				continue;
			}
			step.MaterialsAfter[it->first] = now;
			++it;
		}
		step.SourcesAfter = scene.Sources;
		return step;
	}

	bool History::End(Scene& scene, std::span<const EntityId> selected)
	{
		if (!Depth || --Depth)
			return false;

		HistoryStep step = Collect(scene);
		if (step.Before.empty() && step.MaterialsBefore.empty() && step.SourcesBefore == step.SourcesAfter)
			return false;

		step.SelectedAfter.assign(selected.begin(), selected.end());
		Done.resize(At);
		Marks.resize(At);
		Done.push_back(std::move(step));
		Marks.push_back(NextMark++);

		if (Done.size() > MaxSteps)
		{
			BaseMark = Marks.front();
			Done.pop_front();
			Marks.erase(Marks.begin());
		}
		At = Done.size();
		return true;
	}

	void History::Cancel(Scene& scene)
	{
		if (!Depth || --Depth)
			return;

		const HistoryStep step = Collect(scene);
		Apply(scene, step.Before, step.MaterialsBefore, step.SourcesBefore);
	}

	bool History::IsOpen() const
	{
		return Depth > 0;
	}

	bool History::CanUndo() const
	{
		return !Depth && At > 0;
	}

	bool History::CanRedo() const
	{
		return !Depth && At < Done.size();
	}

	std::vector<EntityId> History::Undo(Scene& scene)
	{
		const HistoryStep& step = Done[--At];
		Apply(scene, step.Before, step.MaterialsBefore, step.SourcesBefore);
		return step.SelectedBefore;
	}

	std::vector<EntityId> History::Redo(Scene& scene)
	{
		const HistoryStep& step = Done[At++];
		Apply(scene, step.After, step.MaterialsAfter, step.SourcesAfter);
		return step.SelectedAfter;
	}

	void History::Clear()
	{
		Done.clear();
		Marks.clear();
		Known.clear();
		Pending = {};
		At = 0;
		Depth = 0;
		BaseMark = NextMark++;
	}

	const std::deque<HistoryStep>& History::Steps() const
	{
		return Done;
	}

	size_t History::Position() const
	{
		return At;
	}

	// Counts the way back too, so a scene undone to where it was saved is unchanged again.
	uint64_t History::Mark() const
	{
		return At ? Marks[At - 1] : BaseMark;
	}

	void History::Apply(Scene& scene, const std::vector<EntityState>& states,
		const std::map<std::string, json>& materials, const std::vector<SceneSource>& sources)
	{
		scene.Sources = sources;
		std::vector<std::string> problems;

		// What stays moves out of what goes first, or it would be destroyed along with it.
		for (const EntityState& state : states)
		{
			Entity* entity = scene.Find(state.Id);
			if (entity && !state.Data.is_null())
				scene.Reparent(*entity, nullptr);
		}
		for (const EntityState& state : states)
		{
			if (state.Data.is_null() && scene.Find(state.Id))
				scene.Destroy(state.Id);
		}
		for (const EntityState& state : states)
		{
			if (!state.Data.is_null() && !scene.Find(state.Id))
				scene.Create({}, nullptr, state.Id);
		}
		std::unordered_map<EntityId, const EntityState*> waiting;
		for (const EntityState& state : states)
		{
			if (!state.Data.is_null())
				waiting.emplace(state.Id, &state);
		}
		std::vector<const EntityState*> chain;
		while (!waiting.empty())
		{
			if (chain.empty())
				chain.push_back(waiting.begin()->second);

			const EntityState& state = *chain.back();
			auto first = waiting.find(state.Parent);

			if (first == waiting.end())
				first = waiting.find(state.Next);

			// Edits that crossed may each name the other as the next one. Such a pair loses its order and nothing else.
			const bool ring = first != waiting.end() && chain.size() >= waiting.size();
			if (first != waiting.end() && !ring)
			{
				chain.push_back(first->second);
				continue;
			}
			scene.Reparent(*scene.Find(state.Id), scene.Find(state.Parent), ring ? nullptr : scene.Find(state.Next));
			waiting.erase(state.Id);
			chain.pop_back();
		}
		// Reparenting keeps things where they stand, so their own places are put back last.
		for (const EntityState& state : states)
		{
			if (!state.Data.is_null())
				SceneFile::ApplyEntity(*scene.Find(state.Id), state.Data, problems);
		}
		for (const auto& [id, values] : materials)
			scene.EditMaterial(id, values);

		for (const std::string& problem : problems)
			Log::WriteLine(Channel::Warning, "Undo: {}", problem);
	}
}
