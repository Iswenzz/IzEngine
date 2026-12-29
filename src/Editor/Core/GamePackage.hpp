#pragma once
#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Plugins/Scene.hpp"

namespace IzEngine::Editor
{
	class Session;

	// The game of the open scene as a program of its own, in a folder that can be copied to another computer: the player,
	// one package with the scenes and what they use, and the plugins that take part in a game.
	class GamePackage
	{
	public:
		static constexpr const char* Platform = "Windows";

		explicit GamePackage(Session& session);
		~GamePackage();

		static std::vector<Parameter> Options();
		nlohmann::json& Settings();
		void KeepSettings();
		std::filesystem::path SettingsFile() const;

		void Ask(const std::filesystem::path& folder);
		void Make(const std::filesystem::path& folder, const nlohmann::json& options = {});
		bool IsMaking() const;
		std::filesystem::path Last() const;

	private:
		static inline GamePackage* Current = nullptr;

		Session& Work;
		Ref<Job> Making;
		nlohmann::json Kept;
		std::filesystem::path KeptIn;
		std::vector<std::string> Names;
		std::chrono::steady_clock::time_point NamesAt;

		const std::vector<std::string>& SceneNames();
		std::map<std::string, std::filesystem::path> Scenes() const;
		std::map<std::string, std::filesystem::path> Plugins() const;
	};
}
