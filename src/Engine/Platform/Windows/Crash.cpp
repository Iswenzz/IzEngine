#include "Base.hpp"

#include "Engine/Core/Memory/Hook.hpp"
#include "Engine/Core/System/Crash.hpp"
#include "Engine/Core/System/Environment.hpp"

#include <sentry.h>
#include <csignal>
#include <exception>
#include <fstream>

// What crashpad's handler reads from the CPADinfo section of every loaded module (crashpad_info.h, version 1):
// options for the dump and extra memory to put in it. Crashpad's own copy lives inside sentry.dll, out of reach.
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

// One entry of crashpad's SimpleAddressRangeBag, which always holds 64 of them; an empty one is all zero.
struct CrashpadRange
{
	uint64_t Base;
	uint64_t Size;
};

namespace IzEngine
{
	// How long a dump copied out of the database is kept. Crashpad has its own policy for the
	// database itself; this is only about the copies.
	constexpr int RetentionDays = 30;

	// The item header crashpad writes in front of the dump when it packs a crash for the reporter.
	constexpr std::string_view MinidumpMarker = "\"attachment_type\":\"event.minidump\"";

	constexpr uint32_t CrashpadSignature = 0x43506164; // 'CPad'
	constexpr uint8_t CrashpadEnabled = 1;			   // TriState::kEnabled

	// Memory the stacks and registers point at, 512 bytes around each pointer, up to this much in all.
	constexpr uint32_t IndirectMemoryCap = 2 * 1024 * 1024;

	static std::array<CrashpadRange, 64> Ranges = {};
	static std::atomic<size_t> RangeCount = 0;

#pragma section("CPADinfo", read, write)
	__declspec(allocate("CPADinfo")) static CrashpadInfo Info = { CrashpadSignature, sizeof(CrashpadInfo), 1,
		IndirectMemoryCap, 0, 0, 0, CrashpadEnabled, 0, Ranges.data(), nullptr, nullptr, nullptr };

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

		// SEM_NOGPFAULTERRORBOX is deliberately not set: it turns Windows Error Reporting off for
		// the process, and the WER module is what catches the fast fail crashes that never reach an
		// exception filter at all.
		SetErrorMode(SEM_FAILCRITICALERRORS);

		// Reserve stack so the crash path can still run after a stack overflow.
		ULONG stackGuarantee = 32 * 1024;
		SetThreadStackGuarantee(&stackGuarantee);

		// Route the CRT failure paths (abort, terminate, pure virtual call) into an exception, which
		// is the only thing the handler sees.
		signal(SIGABRT, [](int) { RaiseException(0xE0000001, EXCEPTION_NONCONTINUABLE, 0, nullptr); });
		std::set_terminate([] { RaiseException(0xE0000002, EXCEPTION_NONCONTINUABLE, 0, nullptr); });

		// Housekeeping must never keep the handler from starting: the range-for increments and the
		// narrow filenames in there throw on a folder another instance removes mid-walk or an odd name.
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

		// Sending is the reporter's job: crashpad hands it the dump instead of uploading, and it
		// only sends when the player clicks. Sessions are the one thing sentry would still send on
		// its own, so they are off. Without the reporter binary crashpad would launch nothing and
		// then delete the report, so the DSN goes with it and a build without it keeps its dumps
		// locally. Measured: with no DSN crashpad still starts and still writes the dump.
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

	// Crashpad owns the exception filter from here. Every module is held to it, not only the executable's imports: a
	// module loaded later and the CRT's fast fail path (which clears the filter first) would otherwise replace it.
	void Crash::Lock()
	{
		const HMODULE kernelbase = GetModuleHandleW(L"KERNELBASE.dll");
		const FARPROC target = kernelbase ? GetProcAddress(kernelbase, "SetUnhandledExceptionFilter") : nullptr;
		if (!target)
			return;

		FilterLock.Address = reinterpret_cast<uint64_t>(target);
		FilterLock.Install();
	}

	// Memory copied into every crash dump as it was at the crash. Crashpad has room for 64 ranges in all.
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

	// The writable sections of a loaded image: its globals.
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

		// A dump of a loaded game runs to tens of megabytes, and nothing else ever deletes these:
		// crashpad prunes its own database, not the copies taken out of it.
		for (const auto& entry : std::filesystem::directory_iterator(reports, ec))
		{
			if (!entry.path().filename().string().ends_with("_minidump.dmp"))
				continue;

			const auto written = entry.last_write_time(ec);
			if (!ec && now - written > std::chrono::days(RetentionDays))
				std::filesystem::remove(entry.path(), ec);
		}

		// Without the reporter crashpad keeps the dumps itself, named by its own uuid and buried in
		// the database layout, so each one is copied out under the name the tooling reads.
		for (const auto& entry : std::filesystem::recursive_directory_iterator(database, ec))
		{
			if (entry.path().extension() != ".dmp")
				continue;

			const auto copy = reports / (entry.path().stem().string() + "_minidump.dmp");
			if (!std::filesystem::exists(copy, ec))
				std::filesystem::copy_file(entry.path(), copy, ec);
		}

		// Crashpad packs each crash into an envelope for the reporter and leaves the file to it, so
		// one still here holds a dump the reporter never finished with: offer it again. The rest
		// are the header-only envelopes sentry pre-writes for every run, dropped once old enough
		// that no running instance can still own one.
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

	// The same call crashpad makes: the reporter takes the envelope path and owns the file from there.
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
