#include "Base.hpp"

#include "Engine/Core/System/DynamicLibrary.hpp"

namespace IzEngine
{
	const char* DynamicLibrary::Extension = ".dll";

	static std::string LastError()
	{
		char* text = nullptr;
		const DWORD code = GetLastError();

		FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
			nullptr, code, 0, reinterpret_cast<char*>(&text), 0, nullptr);
		std::string out = text ? text : std::format("error {}", code);
		LocalFree(text);
		while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == '.'))
			out.pop_back();
		return out;
	}

	// The folder is searched too, for the libraries this one brings along.
	void* DynamicLibrary::Load(const std::filesystem::path& file, const std::filesystem::path& folder,
		std::string& error)
	{
		const DLL_DIRECTORY_COOKIE cookie = AddDllDirectory(folder.c_str());
		const HMODULE library = LoadLibraryExW(file.c_str(), nullptr,
			LOAD_LIBRARY_SEARCH_DEFAULT_DIRS | LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_USER_DIRS);

		if (!library)
			error = std::format("{} did not load: {}", file.filename().string(), LastError());
		if (cookie)
			RemoveDllDirectory(cookie);
		return library;
	}

	void* DynamicLibrary::Symbol(void* library, const std::string& name)
	{
		return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(library), name.c_str()));
	}

	void DynamicLibrary::Free(void* library)
	{
		FreeLibrary(static_cast<HMODULE>(library));
	}
}
