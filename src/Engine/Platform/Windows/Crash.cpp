#include "Base.hpp"

#include "Engine/Core/Memory/Hook.hpp"
#include "Engine/Core/System/Crash.hpp"
#include "Engine/Core/System/Environment.hpp"

#include <sentry.h>
#include <csignal>
#include <exception>
#include <fstream>

// What crashpad reads from the CPADinfo section of every loaded module (crashpad_info.h, version 1).
struct CrashpadInfo
{
	uint32_t Signature;
	uint32_t Size;
	uint32_t Version;
	uint32_t IndirectMemoryCap;
	uint32_t Padding0;
	uint8_t HandlerBehavior;
	uint8_t SystemForwarding;
	uint8_t GatherIndirectMemory;
	uint8_t LimitStackToSp;
	const void* ExtraMemoryRanges;
	const void* SimpleAnnotations;
	const void* UserStreams;
	const void* Annotations;
};

// Crashpad's SimpleAddressRangeBag always holds 64 of these; an empty one is all zero.
struct CrashpadRange
{
	uint64_t Base;
	uint64_t Size;
};

#ifdef SENTRY_BUILD_STATIC
// As in crashpad_info.h, which vcpkg does not install.
namespace crashpad
{
	struct CrashpadInfo
	{
		static CrashpadInfo* GetCrashpadInfo();
	};
}
#endif

namespace IzEngine
{
	constexpr int RetentionDays = 30;

	// The item header crashpad writes in front of the dump when it packs a crash for the reporter.
	constexpr std::string_view MinidumpMarker = "\"attachment_type\":\"event.minidump\"";

	constexpr uint32_t CrashpadSignature = 0x43506164; // 'CPad'
	constexpr uint8_t CrashpadEnabled = 1;			   // TriState::kEnabled

	// In all, at 512 bytes around each pointer in the stacks and registers.
	constexpr uint32_t IndirectMemoryCap = 2 * 1024 * 1024;

	static std::array<CrashpadRange, 64> Ranges = {};
	static std::atomic<size_t> RangeCount = 0;

	// Crashpad reads one of these in each module. With sentry inside this one, that is sentry's own.
#ifdef SENTRY_BUILD_STATIC
	static CrashpadInfo* ModuleInfo()
	{
		return reinterpret_cast<CrashpadInfo*>(crashpad::CrashpadInfo::GetCrashpadInfo());
	}
#else
	#pragma section("CPADinfo", read, write)
	__declspec(allocate("CPADinfo")) static CrashpadInfo Info = { CrashpadSignature, sizeof(CrashpadInfo), 1 };

	static CrashpadInfo* ModuleInfo()
	{
		return &Info;
	}
#endif

	static LPTOP_LEVEL_EXCEPTION_FILTER WINAPI LockedSetUnhandledExceptionFilter(LPTOP_LEVEL_EXCEPTION_FILTER)
	{
		return nullptr;
	}

	static Hook<LPTOP_LEVEL_EXCEPTION_FILTER WINAPI(LPTOP_LEVEL_EXCEPTION_FILTER)> FilterLock(0ull,
		LockedSetUnhandledExceptionFilter);

	static std::atomic<Crash::Enricher> Enrich = nullptr;

	static sentry_value_t OnCrashEvent(const sentry_ucontext_t*, sentry_value_t event, void*)
	{
		if (const Crash::Enricher enrich = Enrich.load())
			enrich(&event);
		return event;
	}

	static std::filesystem::path ReporterPath()
	{
		return Environment::Path(Directory::Bin) / "CrashReporter.exe";
	}

	static bool HasMinidump(const std::filesystem::path& envelope)
	{
		std::ifstream file(envelope, std::ios::binary);
		const std::string data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		return data.find(MinidumpMarker) != std::string::npos;
	}

	void Crash::Initialize()
	{
		if (Active)
			return;

		// Not SEM_NOGPFAULTERRORBOX: it turns Windows Error Reporting off, whose module catches the fast fail
		// crashes that never reach an exception filter.
		SetErrorMode(SEM_FAILCRITICALERRORS);

		CrashpadInfo* info = ModuleInfo();
		info->IndirectMemoryCap = IndirectMemoryCap;
		info->GatherIndirectMemory = CrashpadEnabled;
		info->ExtraMemoryRanges = Ranges.data();

		// Reserve stack so the crash path can still run after a stack overflow.
		ULONG stackGuarantee = 32 * 1024;
		SetThreadStackGuarantee(&stackGuarantee);

		// The handler sees only exceptions, so abort, terminate and pure virtual calls are raised as one.
		signal(SIGABRT, [](int) { RaiseException(0xE0000001, EXCEPTION_NONCONTINUABLE, 0, nullptr); });
		std::set_terminate([] { RaiseException(0xE0000002, EXCEPTION_NONCONTINUABLE, 0, nullptr); });

		// This may throw on a folder another instance removes meanwhile, and must not keep the handler from starting.
		try
		{
			Sweep();
		}
		catch (const std::exception& e)
		{
			Log::WriteLine(Channel::Warning, "Skipped the crash report cleanup: {}", e.what());
		}
		const auto database = Environment::Path(Directory::Reports) / ".sentry";
		const auto handler = Environment::Path(Directory::Bin) / "crashpad_handler.exe";
		const auto reporter = ReporterPath();

		sentry_options_t* options = sentry_options_new();
		sentry_options_set_database_pathw(options, database.wstring().c_str());
		sentry_options_set_handler_pathw(options, handler.wstring().c_str());
		sentry_options_set_release(options, APPLICATION_ID "@" APPLICATION_VERSION);

		// Sessions are the one thing sentry would send by itself. Without the reporter crashpad would delete
		// the report, so the DSN goes too: with none it still writes the dump.
		sentry_options_set_auto_session_tracking(options, 0);
		sentry_options_set_on_crash(options, &OnCrashEvent, nullptr);

		if (std::filesystem::exists(reporter))
		{
			sentry_options_set_external_crash_reporter_pathw(options, reporter.wstring().c_str());
			if (!std::string_view(SENTRY_DSN).empty())
				sentry_options_set_dsn(options, SENTRY_DSN);
		}
		Active = sentry_init(options) == 0;

		if (Active)
			Lock();
	}

	// A module loaded later, or the CRT's fast fail path, would otherwise replace crashpad's exception filter.
	void Crash::Lock()
	{
		const HMODULE kernelbase = GetModuleHandleW(L"KERNELBASE.dll");
		const FARPROC target = kernelbase ? GetProcAddress(kernelbase, "SetUnhandledExceptionFilter") : nullptr;

		if (!target)
			return;

		FilterLock.Address = reinterpret_cast<uint64_t>(target);
		FilterLock.Install();
	}

	// Copied into every dump as it was at the crash. Crashpad has room for 64 ranges in all.
	bool Crash::Include(const void* address, size_t size)
	{
		if (!address || !size)
			return false;

		const size_t slot = RangeCount++;
		if (slot >= Ranges.size())
			return false;

		Ranges[slot] = { reinterpret_cast<uint64_t>(address), size };
		return true;
	}

	void Crash::IncludeData(const void* image)
	{
		const auto base = reinterpret_cast<const uint8_t*>(image);
		const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);

		if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE)
			return;

		const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);

		for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++, section++)
		{
			if (section->Characteristics & IMAGE_SCN_MEM_WRITE)
				Include(base + section->VirtualAddress, section->Misc.VirtualSize);
		}
	}

	void Crash::OnCrash(Enricher enricher)
	{
		Enrich = enricher;
	}

	void Crash::Shutdown()
	{
		if (Active)
			sentry_close();
	}

	void Crash::Sweep()
	{
		const auto reports = Environment::Path(Directory::Reports);
		const auto database = reports / ".sentry";
		const auto reporter = ReporterPath();
		const auto now = std::filesystem::file_time_type::clock::now();
		std::error_code ec;

		// Nothing else deletes these: crashpad prunes only its own database.
		for (const auto& entry : std::filesystem::directory_iterator(reports, ec))
		{
			if (!entry.path().filename().string().ends_with("_minidump.dmp"))
				continue;

			const auto written = entry.last_write_time(ec);
			if (!ec && now - written > std::chrono::days(RetentionDays))
				std::filesystem::remove(entry.path(), ec);
		}
		// Without the reporter crashpad keeps the dumps itself, under names of its own.
		for (const auto& entry : std::filesystem::recursive_directory_iterator(database, ec))
		{
			if (entry.path().extension() != ".dmp")
				continue;

			const auto copy = reports / (entry.path().stem().string() + "_minidump.dmp");
			if (!std::filesystem::exists(copy, ec))
				std::filesystem::copy_file(entry.path(), copy, ec);
		}
		// An envelope still here holds a dump the reporter never finished with, so it is offered again. The rest
		// are header-only ones sentry pre-writes for every run.
		for (const auto& entry : std::filesystem::directory_iterator(database / "external", ec))
		{
			if (entry.path().extension() != ".envelope")
				continue;

			// A damaged one too, which the reporter can do nothing with and would be offered forever.
			const auto written = entry.last_write_time(ec);
			if (!ec && now - written > std::chrono::days(RetentionDays))
			{
				std::filesystem::remove(entry.path(), ec);
				continue;
			}
			if (HasMinidump(entry.path()) && std::filesystem::exists(reporter, ec))
				Report(reporter, entry.path());
		}
	}

	// The reporter takes the envelope's path and owns the file from there.
	void Crash::Report(const std::filesystem::path& reporter, const std::filesystem::path& envelope)
	{
		std::wstring command = std::format(L"\"{}\" \"{}\"", reporter.wstring(), envelope.wstring());

		STARTUPINFOW startup{ sizeof(startup) };
		PROCESS_INFORMATION process{};

		if (!CreateProcessW(reporter.c_str(), command.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS, nullptr,
				nullptr, &startup, &process))
			return;

		CloseHandle(process.hProcess);
		CloseHandle(process.hThread);
	}
}
