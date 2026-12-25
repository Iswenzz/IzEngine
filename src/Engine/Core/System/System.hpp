#pragma once
#include "Engine/Core/Base.hpp"

namespace IzEngine
{
	class API System
	{
	public:
		static std::map<std::string, uintptr_t> MapProcesses();
		static std::map<std::string, uintptr_t> MapModules(uintptr_t process);
		static void Shell(const std::string& command);
		static void Alert(const std::string& title, const std::string& text);
		static void Open(const std::filesystem::path& path);
		static bool IsDebug();
		static uint32_t ProcessId();
		static std::optional<std::chrono::system_clock::time_point> RunningSince(uint32_t process);
		static uint64_t MemoryUsed();
	};
}
