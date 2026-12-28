#pragma once
#include "Plugin.hpp"

namespace IzEngine
{
	enum class PluginState : int
	{
		Off,
		Loaded,
		Failed,
	};

	struct PluginRecord
	{
		PluginInfo Info;
		std::filesystem::path Folder;
		PluginState State = PluginState::Off;
		std::string Error;
		void* Handle = nullptr;
		PluginModule* Module = nullptr;
		std::filesystem::path Copy;
		int Loads = 0;
	};

	struct PluginOptions
	{
		std::vector<std::filesystem::path> Folders;
		std::filesystem::path Cache;
		std::map<std::string, bool> Enabled;
		IEditor* Editor = nullptr;
		std::function<void(const std::string& plugin)> Leaving; // Told before a plugin's code goes and after it came.
		std::function<void(const std::string& plugin)> Arrived;
	};

	class API PluginManager
	{
	public:
		static void Start(PluginOptions options);
		static void Stop();
		static void Discover();
		static void AddFolder(const std::filesystem::path& folder);
		static void RemoveFolder(const std::filesystem::path& folder);
		static void LoadAll();
		static void UnloadAll();
		static bool Load(const std::string& name);
		static bool Unload(const std::string& name);
		static bool Reload(const std::string& name);
		static void SetEnabled(const std::string& name, bool enabled);
		static const PluginRecord* Find(const std::string& name);
		static std::vector<const PluginRecord*> All();
		static const std::vector<std::string>& Order();

		static bool ReadInfo(const std::filesystem::path& file, PluginInfo& info, std::string& error);
		static int CompareVersions(const std::string& a, const std::string& b);
	};
}
