#pragma once
#include "Engine/Core/Base.hpp"

#include <nlohmann/json.hpp>

namespace IzEngine::MCP
{
	// What a program that talks to this one may touch: it reads files of this machine, and writes below the folders
	// their owner named.
	class API Access
	{
	public:
		explicit Access(const std::vector<std::filesystem::path>& folders);

		const std::vector<std::filesystem::path>& Folders() const;
		std::filesystem::path Readable(const std::string& path) const;
		std::filesystem::path Writable(const std::string& path, const std::string& extension) const;
		static void CheckOptions(const nlohmann::json& options);

	private:
		std::vector<std::filesystem::path> Allowed;

		std::filesystem::path Whole(const std::string& path) const;
	};
}
