#pragma once
#include "Engine/Plugins/Scene.hpp"
#include "Engine/Scene/Scene.hpp"

namespace IzEngine::Play
{
	struct StoredPrefab
	{
		Ref<World::Scene> Scene;
		Ref<World::Scene> Part; // The same without its sky, made when it first comes into another.
		std::filesystem::file_time_type Written;
		uint64_t LentTo = 0; // The scene that has its assets.
		bool Given = false;	 // Not from a file.
	};

	// One such file. Made on the main thread, and read on any.
	class API PrefabReader
	{
	public:
		PrefabReader(const std::string& name, const std::filesystem::path& path);
		Ref<World::Scene> Read(JobContext& job);

	private:
		std::string Name;
		Ref<World::Scene> Scene;
		Ref<SourceReader> Sources;
		std::vector<std::string> Problems;
	};

	// Scene files that a game goes to, or puts into its scene as often as it likes. Kept from one game to the next.
	class API PrefabStore
	{
	public:
		std::filesystem::path Folder; // Where the names begin.

		void Give(const std::string& name, Ref<World::Scene> scene);
		void TakeBack();
		const World::Scene& Take(const std::string& name, World::Scene& into);
		void Recall();
		Scope<World::Scene> Open(const std::string& name);
		size_t Count() const;
		void Clear();

	private:
		std::map<std::string, StoredPrefab> Stored;

		StoredPrefab& Find(const std::string& name);
	};
}
