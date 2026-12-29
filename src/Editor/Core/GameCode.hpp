#pragma once
#include "Engine/Core/System/Jobs.hpp"

namespace IzEngine::Editor
{
	class Session;

	struct CodeReport
	{
		bool Good = false;
		std::vector<std::string> Errors;
		std::vector<std::string> Warnings;
		float Seconds = 0.0f;
	};

	// The C++ code of a game: the Code folder beside its scene. CMake builds it, and it is loaded as a plugin. Code that
	// came with somebody else's scene runs only after the user has built it here.
	class GameCode
	{
	public:
		explicit GameCode(Session& session);

		std::filesystem::path Folder() const; // None for a scene that is not saved.
		bool Exists() const;
		bool IsStale() const;
		bool FitsEngine() const;
		bool IsTrusted() const;
		bool IsLoaded() const;
		bool IsBuilding() const;
		std::string Refusal() const;
		const CodeReport& Last() const;

		void Create();
		void Build(std::function<void(bool good)> done = {}, bool asked = true);
		void Follow();

	private:
		Session& Work;
		std::filesystem::path Loaded; // Where the plugin of the open game lies.
		Ref<Job> Building;
		CodeReport Report;

		std::filesystem::path Output() const;
		void Trust();
		void Load();
		static std::filesystem::path Kit();
		static std::filesystem::path FindCMake();
	};
}
