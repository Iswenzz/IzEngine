#include "Access.hpp"

#include "Engine/Core/Utils/StringUtils.hpp"

namespace IzEngine::MCP
{
	Access::Access(const std::vector<std::filesystem::path>& folders)
	{
		for (const std::filesystem::path& folder : folders)
		{
			std::filesystem::create_directories(folder);
			Allowed.push_back(std::filesystem::canonical(folder));
		}
		if (Allowed.empty())
			throw std::runtime_error("no folder was given to write to");
	}

	const std::vector<std::filesystem::path>& Access::Folders() const
	{
		return Allowed;
	}

	static bool IsNetwork(std::string_view path)
	{
		const auto slash = [](char c) { return c == '/' || c == '\\'; };
		return path.size() > 1 && slash(path[0]) && slash(path[1]);
	}

	// Names of other machines are refused before anything asks for them: asking alone hands them the user's sign-in.
	std::filesystem::path Access::Whole(const std::string& path) const
	{
		if (path.empty() || std::ranges::any_of(path, [](unsigned char c) { return c < 0x20 || c == 0x7F; }))
			throw std::runtime_error("that is not a path");
		if (IsNetwork(path))
			throw std::runtime_error("only files of this machine can be used");
		if (path.find(':', path.size() > 1 && path[1] == ':' ? 2 : 0) != std::string::npos)
			throw std::runtime_error("a path has no colon past its drive");

		std::filesystem::path given(std::u8string(path.begin(), path.end()));
		if (!given.is_absolute())
			given = Allowed.front() / given;

		given = std::filesystem::weakly_canonical(given);
		if (IsNetwork(given.string()))
			throw std::runtime_error("only files of this machine can be used");
		return given;
	}

	std::filesystem::path Access::Readable(const std::string& path) const
	{
		return Whole(path);
	}

	// The extension decides what the file is taken for later, so the caller cannot choose it; empty is for a folder.
	std::filesystem::path Access::Writable(const std::string& path, const std::string& extension) const
	{
		const std::filesystem::path whole = Whole(path);
		if (!extension.empty() && StringUtils::ToLower(whole.extension().string()) != extension)
			throw std::runtime_error(std::format("the file has to end in {}", extension));

		for (const std::filesystem::path& folder : Allowed)
		{
			const auto [end, at] = std::ranges::mismatch(folder, whole);
			if (end == folder.end() && at != whole.end())
				return whole;
		}
		std::string list;
		for (const std::filesystem::path& folder : Allowed)
			list += (list.empty() ? "" : ", ") + folder.string();
		throw std::runtime_error(std::format("{} is outside of what may be written to: {}", whole.string(), list));
	}

	// An importer's options can hold paths of their own.
	void Access::CheckOptions(const nlohmann::json& options)
	{
		if (options.is_string())
		{
			const std::string& text = options.get_ref<const std::string&>();
			if (IsNetwork(text) || text.contains('\0'))
				throw std::runtime_error("only files of this machine can be used");
		}
		else if (options.is_structured())
		{
			for (const nlohmann::json& item : options)
				CheckOptions(item);
		}
	}
}
