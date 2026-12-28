#pragma once
#include "Engine/Core/Base.hpp"

namespace IzEngine
{
	class API DynamicLibrary
	{
	public:
		static const char* Extension;

		static void* Load(const std::filesystem::path& file, const std::filesystem::path& folder, std::string& error);
		static void* Symbol(void* library, const std::string& name);
		static void Free(void* library);
		static std::vector<std::string> Needs(const std::filesystem::path& file);
		static std::filesystem::path SystemFolder();
	};
}
