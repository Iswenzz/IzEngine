#pragma once
#include "Editor/Core/Batch.hpp"

#include "Engine/MCP/Access.hpp"
#include "Engine/MCP/Server.hpp"

namespace IzEngine::Editor
{
	class Tools
	{
	public:
		static constexpr size_t MaxListed = 200;

		Tools(Session& session, MCP::Access access, App* app = nullptr);

		static std::string Instructions();
		void Register(MCP::Server& server);

	private:
		Session& Work;
		MCP::Access Files;
		Batch Steps;
		size_t Noticed = 0;
		size_t Cancelled = 0;
		bool Watched = false;

		void RegisterScene(MCP::Server& server);
		void RegisterEntities(MCP::Server& server);
		void RegisterMaterials(MCP::Server& server);
		void RegisterLooks(MCP::Server& server);
		void RegisterFiles(MCP::Server& server);
		void RegisterView(MCP::Server& server);
		void RegisterPlay(MCP::Server& server);

		void KeepWork(const nlohmann::json& arguments) const;
		void Follow(MCP::Tool& tool, std::function<nlohmann::json()> answer);
		nlohmann::json Summary() const;
		nlohmann::json Brief(const World::Entity& entity) const;
		nlohmann::json Full(const World::Entity& entity) const;
		World::Entity& Find(const nlohmann::json& id) const;
		static void Fill(World::Scene& scene, World::Entity& entity, const nlohmann::json& components);
		static void Place(World::Entity& entity, const nlohmann::json& arguments);
		static nlohmann::json Schema(std::span<const Property> properties);
		static nlohmann::json Schema(std::span<const Parameter> parameters);
	};
}
