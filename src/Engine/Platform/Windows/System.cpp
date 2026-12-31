#include "Base.hpp"

#include "Engine/Core/System/System.hpp"
#include "Unicode.hpp"

#include <TlHelp32.h>
#include <psapi.h>
#include <shellapi.h>

namespace IzEngine
{
	std::map<std::string, uintptr_t> System::MapProcesses()
	{
		std::map<std::string, uintptr_t> map = {};

		HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, NULL);
		if (hSnapshot == INVALID_HANDLE_VALUE)
			return map;

		PROCESSENTRY32 entry = { 0 };
		entry.dwSize = sizeof(PROCESSENTRY32);
		if (Process32First(hSnapshot, &entry))
		{
			do
			{
				map[entry.szExeFile] = entry.th32ProcessID;
			} while (Process32Next(hSnapshot, &entry));
		}
		CloseHandle(hSnapshot);
		return map;
	}

	std::map<std::string, uintptr_t> System::MapModules(uintptr_t process)
	{
		std::map<std::string, uintptr_t> map = {};

		HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, process);
		if (hSnapshot == INVALID_HANDLE_VALUE)
			return map;

		MODULEENTRY32 entry = { 0 };
		entry.dwSize = sizeof(MODULEENTRY32);
		if (Module32First(hSnapshot, &entry))
		{
			do
			{
				map[entry.szModule] = reinterpret_cast<uintptr_t>(entry.modBaseAddr);
			} while (Module32Next(hSnapshot, &entry));
		}
		CloseHandle(hSnapshot);
		return map;
	}

	void System::Shell(const std::string& command)
	{
		ShellExecute(nullptr, "open", command.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}

	void System::Alert(const std::string& title, const std::string& text)
	{
		MessageBoxW(nullptr, Unicode::Widen(text).c_str(), Unicode::Widen(title).c_str(),
			MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
	}

	void System::Open(const std::filesystem::path& path)
	{
		ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}

	uint32_t System::ProcessId()
	{
		return GetCurrentProcessId();
	}

	std::optional<std::chrono::system_clock::time_point> System::RunningSince(uint32_t process)
	{
		const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
		if (!handle)
			return {};

		DWORD state = 0;
		FILETIME start = { 0 };
		FILETIME unused = { 0 };
		const bool running = GetExitCodeProcess(handle, &state) && state == STILL_ACTIVE
			&& GetProcessTimes(handle, &start, &unused, &unused, &unused);

		CloseHandle(handle);
		if (!running)
			return {};

		// Not by clock_cast, which brings in the time zone tables of MSVCP140_ATOMIC_WAIT.dll. 1601 to 1970, in 100 ns.
		constexpr int64_t UnixEpoch = 116'444'736'000'000'000;
		const int64_t since = static_cast<int64_t>(start.dwHighDateTime) << 32 | start.dwLowDateTime;
		return std::chrono::system_clock::time_point(std::chrono::system_clock::duration(since - UnixEpoch));
	}

	uint64_t System::MemoryUsed()
	{
		PROCESS_MEMORY_COUNTERS_EX memory = { 0 };
		memory.cb = sizeof(memory);
		GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory));
		return memory.PrivateUsage;
	}
}
