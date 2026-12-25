#pragma once
#include "Editor/Core/Session.hpp"

#include "Engine/Backend/ImGUI/Base.hpp"

namespace IzEngine::Editor
{
	struct OutlinerRow
	{
		World::EntityId Id = 0;
		int Depth = 0;
		bool HasChildren = false;
	};

	class Outliner : public Panel
	{
	public:
		explicit Outliner(Session& session);
		void Draw(IEditor& editor) override;
		void BeginRename();

	private:
		Session& Work;
		std::string Search;
		std::set<std::string> Kinds;
		std::vector<OutlinerRow> Rows;
		std::unordered_set<World::EntityId> Folded;
		uint32_t Structure = 0;
		uint64_t Mark = 0;
		const World::Scene* Listed = nullptr;
		bool Stale = true;
		World::EntityId Renaming = 0;
		bool FocusRename = false;
		std::string NewName;
		World::EntityId Anchor = 0;
		World::EntityId LastActive = 0;
		bool Beside = false;
		World::EntityId Wanted = 0;
		bool ByName = false;

		void Rebuild();
		bool Matches(const World::Entity& entity) const;
		void DrawRow(const OutlinerRow& row);
		void DrawMenu();
		void Click(World::EntityId id);
		void Reveal(World::EntityId id);
		static const char* IconOf(const World::Entity& entity, ImU32& color);
	};
}
