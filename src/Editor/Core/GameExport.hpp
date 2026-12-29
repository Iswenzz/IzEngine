#pragma once
#include "Session.hpp"

#include "Engine/Scene/Package.hpp"

namespace IzEngine::Editor
{
	struct GameFiles
	{
		std::string Title;
		std::filesystem::path Folder;
		std::filesystem::path Shaders;
		std::map<std::string, std::filesystem::path> Plugins;
		World::PackageDesc Package;
	};

	// The open scene as a program of its own, in a folder that can be copied to another computer: the player, one
	// package with the scene and what it uses, and the plugins that take part in a game.
	class GameExporter : public Exporter
	{
	public:
		explicit GameExporter(Session& session);

		std::string Refusal(const World::Scene& scene) const override;
		std::vector<Parameter> Options() const override;
		std::function<void(JobContext&)> Begin(const World::Scene& scene, const ExportRequest& request) override;

	private:
		Session& Work;

		std::map<std::string, std::filesystem::path> Plugins() const;
		static void LeaveOut(World::Scene& scene, const std::map<std::string, std::filesystem::path>& plugins);
		void AddPrefabs(World::PackageDesc& package) const;
		static void Write(const GameFiles& files, JobContext& job);
	};
}
