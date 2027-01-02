#include "Environment.hpp"

#include "Engine/Core/IO/VFS.hpp"

namespace IzEngine
{
	void Environment::Initialize()
	{
		Directories.insert({ Directory::App, Directories[Directory::Base] / APPLICATION_ID });
		Directories.insert({ Directory::Bin, Directories[Directory::App] / "Bin" });
		Directories.insert({ Directory::Configs, Directories[Directory::App] / "Configs" });
		Directories.insert({ Directory::Plugins, Directories[Directory::App] / "Plugins" });
		Directories.insert({ Directory::Resources, Directories[Directory::App] / "Resources" });
		Directories.insert({ Directory::Reports, Directories[Directory::App] / "Reports" });
		Directories.insert({ Directory::Cache, Directories[Directory::App] / "Cache" });

		std::error_code ec;
		for (const auto& [_, path] : Directories)
			std::filesystem::create_directories(path, ec);

		Retire(Directories[Directory::Bin], APPLICATION_RETIRED);
		VFS::Index({ Directories[Directory::Resources], ".zip" });

		Initialized = true;
	}

	void Environment::Root(const std::filesystem::path& base)
	{
		Directories.insert({ Directory::Base, base });
		Initialize();
	}

	// Takes away files that older versions had: an update only copies over them. The names are divided by |, and a file
	// that is still in use goes the next time.
	void Environment::Retire(const std::filesystem::path& folder, std::string_view names)
	{
		for (const auto part : std::views::split(names, '|'))
		{
			const std::filesystem::path name(std::string_view(part.begin(), part.end()));
			std::error_code ec;
			if (name == name.filename() && std::filesystem::is_regular_file(folder / name, ec))
				std::filesystem::remove(folder / name, ec);
		}
	}

	// Files that older versions kept in another folder. What is there already is newer, so the old one goes.
	void Environment::Move(const std::filesystem::path& from, const std::filesystem::path& to, std::string_view names)
	{
		for (const auto part : std::views::split(names, '|'))
		{
			const std::filesystem::path name(std::string_view(part.begin(), part.end()));
			std::error_code ec;
			if (name == name.filename() && std::filesystem::is_regular_file(from / name, ec)
				&& !std::filesystem::exists(to / name, ec))
				std::filesystem::rename(from / name, to / name, ec);
		}
		Retire(from, names);
	}

	void Environment::Load(nlohmann::json& json, const std::string& filename)
	{
		IZ_ASSERT(Environment::Initialized, "Environment not initialized.");

		std::ifstream file(Path(Directory::Configs) / filename);
		if (file.is_open() && file.peek() != std::ifstream::traits_type::eof())
		{
			nlohmann::json parsed = nlohmann::json::parse(file, nullptr, false);
			if (!parsed.is_object())
				Log::WriteLine(Channel::Warning, "Invalid config file, using defaults: {}", filename);
			else
				json = std::move(parsed);
		}
	}

	void Environment::Save(const nlohmann::json& json, const std::string& filename)
	{
		IZ_ASSERT(Environment::Initialized, "Environment not initialized.");

		const auto path = Path(Directory::Configs) / filename;
		const auto pending = Path(Directory::Configs) / (filename + ".tmp");

		// Written aside first, so a crash or a full disk halfway through leaves the last good file.
		std::ofstream file(pending);
		file << json.dump(4, ' ', false, nlohmann::json::error_handler_t::replace);
		file.close();

		std::error_code ec;
		if (file)
			std::filesystem::rename(pending, path, ec);
		if (!file || ec)
			Log::WriteLine(Channel::Error, "Could not save the config file: {}", filename);
	}

	const std::filesystem::path& Environment::Path(Directory directory)
	{
		IZ_ASSERT(Environment::Initialized, "Environment not initialized.");

		return Directories[directory];
	}
}
