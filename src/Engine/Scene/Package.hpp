#pragma once
#include "Scene.hpp"

#include "Engine/Core/System/Jobs.hpp"

namespace IzEngine::World
{
	struct PackageDesc
	{
		nlohmann::json Info = nlohmann::json::object(); // What whoever plays it wants to know.
		std::map<std::string, Ref<Scene>> Scenes;
		std::set<std::string> Kinds; // Of assets that go along whether or not anything names them.
	};

	// Scenes in one file, each with those of its assets that it uses. Nothing else is needed to show them.
	class API Package
	{
	public:
		static constexpr const char* Extension = ".izpack";

		static std::set<std::string> Used(const Scene& scene);
		static void Write(const std::filesystem::path& path, const PackageDesc& desc, JobContext& job);

		explicit Package(const std::filesystem::path& path);

		const nlohmann::json& Info() const;
		std::vector<std::string> Names() const;
		Ref<Scene> Read(const std::string& name, JobContext& job) const;

	private:
		std::filesystem::path Path;
		nlohmann::json Index;
	};
}
