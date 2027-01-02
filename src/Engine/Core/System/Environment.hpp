#pragma once
#include "Engine/Core/Interfaces/ISerializable.hpp"

namespace IzEngine
{
	enum class Directory
	{
		Base,
		App,
		Bin,
		Configs,
		Plugins,
		Resources,
		Reports,
		Cache,
	};

	class API Environment
	{
	public:
		static inline bool Initialized = false;

		static void Binary();
		static void Local();
		static void Root(const std::filesystem::path& base);
		static void Retire(const std::filesystem::path& folder, std::string_view names);
		static void Move(const std::filesystem::path& from, const std::filesystem::path& to, std::string_view names);
		static std::filesystem::path Executable();
		static std::filesystem::path Data();
		static std::filesystem::path Fonts();

		static void Load(nlohmann::json& json, const std::string& filename);
		static void Save(const nlohmann::json& json, const std::string& filename);
		static const std::filesystem::path& Path(Directory directory);

	private:
		static inline std::unordered_map<Directory, std::filesystem::path> Directories;

		static void Initialize();
	};
}
