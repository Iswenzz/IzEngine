#pragma once
#include "Engine/Core/Base.hpp"

namespace IzEngine
{
	struct ProcessDesc
	{
		std::filesystem::path Program; // Without a folder, one that the search path knows.
		std::vector<std::string> Arguments;
		std::filesystem::path Folder;
		std::function<void(const std::string& line)> Line; // Told what it writes.
		std::function<bool()> IsCancelled;				   // Ends it, and whatever it started.
	};

	// Another program, run without a window. It takes as long as that does, so it belongs on a thread of its own.
	class API Process
	{
	public:
		static std::filesystem::path Find(const std::string& program);
		static std::optional<int> Run(const ProcessDesc& desc, std::string& error);
	};
}
