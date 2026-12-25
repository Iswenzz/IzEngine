#include "Base.hpp"

#include "Engine/Core/IO/VFS.hpp"
#include "Engine/Core/System/Environment.hpp"

#include <shlobj.h>

namespace IzEngine
{
	std::filesystem::path Environment::Executable()
	{
		wchar_t buffer[MAX_PATH] = {};
		GetModuleFileNameW(nullptr, buffer, MAX_PATH);
		return buffer;
	}

	static std::filesystem::path KnownFolder(const KNOWNFOLDERID& id)
	{
		PWSTR found = nullptr;
		const HRESULT result = SHGetKnownFolderPath(id, 0, nullptr, &found);
		std::filesystem::path folder =
			SUCCEEDED(result) ? std::filesystem::path(found) : std::filesystem::temp_directory_path();

		CoTaskMemFree(found);
		return folder;
	}

	std::filesystem::path Environment::Data()
	{
		return KnownFolder(FOLDERID_LocalAppData);
	}

	std::filesystem::path Environment::Fonts()
	{
		return KnownFolder(FOLDERID_Fonts);
	}

	void Environment::Binary()
	{
		Directories.insert({ Directory::Base, Executable().parent_path() });
		Initialize();
	}

	void Environment::Local()
	{
		const char* localAppData = getenv("LOCALAPPDATA");
		if (!localAppData)
		{
			Binary();
			return;
		}
		Directories.insert({ Directory::Base, std::filesystem::path(localAppData) });
		Initialize();
	}
}
