#pragma once
#include "Editor/Core/Session.hpp"

namespace IzEngine::Editor
{
	class Details : public Panel
	{
	public:
		explicit Details(Session& session);
		void Draw(IEditor& editor) override;

		static void MaterialRows(Session& session, const std::string& id, const std::string& search);

	private:
		Session& Work;
		std::string Search;
		bool UniformScale = false;
		// Whose name is being typed; another may be selected before it is done.
		World::EntityId Naming = 0;

		void DrawIdentity(World::Entity& active);
		void DrawTransform(World::Entity& active);
		void DrawComponent(World::Entity& active, World::Component& component);
		void DrawMaterials(World::Entity& active);
		void DrawAdd();
		std::vector<World::Component*> Alike(const World::Component& component) const;
	};

	class WorldSettings : public Panel
	{
	public:
		explicit WorldSettings(Session& session);
		void Draw(IEditor& editor) override;

	private:
		Session& Work;
		std::string Search;
	};
}
