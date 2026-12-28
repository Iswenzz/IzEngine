#pragma once
#include "Engine/Core/Base.hpp"

namespace IzEngine
{
	// A label and its pattern, as in "Scene" and "*.iz".
	using FileKinds = std::vector<std::pair<std::string, std::string>>;

	// The system's own file dialogs. Empty when one was closed, and for a program whose window is hidden.
	class API Dialog
	{
	public:
		static std::filesystem::path Open(const std::string& title, const FileKinds& kinds = {},
			const std::filesystem::path& start = {});
		static std::filesystem::path Save(const std::string& title, const FileKinds& kinds = {},
			const std::filesystem::path& start = {});
		static std::filesystem::path Folder(const std::string& title, const std::filesystem::path& start = {});
		static void Message(const std::string& title, const std::string& text);
	};
}
