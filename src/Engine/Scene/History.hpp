#pragma once
#include "Scene.hpp"

#include <unordered_set>

namespace IzEngine::World
{
	struct EntityState
	{
		EntityId Id = 0;
		nlohmann::json Data;
		EntityId Parent = 0;
		// The sibling it stood in front of, zero for the last.
		EntityId Next = 0;

		bool operator==(const EntityState&) const = default;
	};

	struct HistoryStep
	{
		std::string Label;
		std::vector<EntityState> Before;
		std::vector<EntityState> After;
		std::map<std::string, nlohmann::json> MaterialsBefore;
		std::map<std::string, nlohmann::json> MaterialsAfter;
		// An import that is undone must not come back with the saved scene.
		std::vector<SceneSource> SourcesBefore;
		std::vector<SceneSource> SourcesAfter;
		std::vector<EntityId> SelectedBefore;
		std::vector<EntityId> SelectedAfter;
	};

	class API History
	{
	public:
		static constexpr size_t MaxSteps = 500;

		void Begin(Scene& scene, const std::string& label, std::span<const EntityId> entities,
			std::span<const std::string> materials, std::span<const EntityId> selected);
		bool End(Scene& scene, std::span<const EntityId> selected);
		void Cancel(Scene& scene);
		bool IsOpen() const;
		bool CanUndo() const;
		bool CanRedo() const;
		std::vector<EntityId> Undo(Scene& scene);
		std::vector<EntityId> Redo(Scene& scene);
		void Clear();

		const std::deque<HistoryStep>& Steps() const;
		size_t Position() const;
		uint64_t Mark() const;

	private:
		std::deque<HistoryStep> Done;
		std::vector<uint64_t> Marks;
		size_t At = 0;
		uint64_t NextMark = 1;
		uint64_t BaseMark = 0;
		HistoryStep Pending;
		std::unordered_set<EntityId> Known;
		std::unordered_set<EntityId> Named;
		int Depth = 0;

		HistoryStep Collect(Scene& scene);
		static EntityState Capture(const Scene& scene, EntityId id);
		static void Apply(Scene& scene, const std::vector<EntityState>& states,
			const std::map<std::string, nlohmann::json>& materials, const std::vector<SceneSource>& sources);
	};
}
