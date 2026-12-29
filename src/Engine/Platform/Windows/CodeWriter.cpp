#include "Base.hpp"

#include "Engine/Core/Memory/CodeWriter.hpp"

namespace IzEngine
{
	namespace
	{
		using NextThreadFn = LONG(NTAPI*)(HANDLE process, HANDLE thread, ACCESS_MASK access, ULONG attributes,
			ULONG flags, HANDLE* next);

		constexpr ACCESS_MASK ThreadAccess =
			THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION | SYNCHRONIZE;
		constexpr DWORD Executable =
			PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
		constexpr uint8_t CallNear = 0xE8;
		constexpr uint8_t JumpNear = 0xE9;
		constexpr uint8_t CallFar = 0xFF;
		constexpr size_t NearSize = 5;
		constexpr size_t MostThreads = 1024;
		constexpr uint32_t TellEvery = 500;

		std::mutex Mutex;
		std::array<HANDLE, MostThreads> Threads = {};
		std::array<bool, MostThreads> Asleep = {};
		size_t Stopped = 0;
		std::array<uintptr_t, 2048> StackPart = {};
		HANDLE Last = nullptr;
		uintptr_t PlacesFrom = 0;
		uintptr_t PlacesTo = 0;
		NextThreadFn NextThread = nullptr;
		thread_local uintptr_t NewModule = 0;

		struct KeptCode
		{
			uintptr_t At = 0;
			std::vector<uint8_t> Bytes;
		};

		// Of the one thread that collects.
		std::vector<KeptCode> Kept;
		std::atomic<DWORD> Collector = 0;
		std::atomic<bool> Late = false;
		uint32_t Fails = 0;
		uint32_t Rest = 0;
		std::atomic<uint32_t> StopCount = 0;
		std::atomic<uint64_t> StopTicks = 0;
		std::atomic<uint64_t> LongestStop = 0;
		std::atomic<bool> Followed = false;
		std::atomic<uint32_t> StopsBefore = 0;
		std::atomic<uint64_t> FollowedAt = 0;

		// As the decompiled code has it, wherever the module lies this time.
		std::string Whereabouts(uintptr_t at)
		{
			HMODULE mod = nullptr;
			std::array<char, MAX_PATH> path = {};
			if (!GetModuleHandleExA(
					GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
					reinterpret_cast<const char*>(at), &mod)
				|| !GetModuleFileNameA(mod, path.data(), static_cast<DWORD>(path.size())))
				return std::format("{:#x}", at);
			const std::string_view whole = path.data();
			return std::format("{}+{:#x}", whole.substr(whole.find_last_of('\\') + 1), at - reinterpret_cast<uintptr_t>(mod));
		}

		uint64_t Ticks()
		{
			LARGE_INTEGER now = {};
			QueryPerformanceCounter(&now);
			return static_cast<uint64_t>(now.QuadPart);
		}

		double Milliseconds(uint64_t ticks)
		{
			LARGE_INTEGER second = {};
			QueryPerformanceFrequency(&second);
			return 1000.0 * static_cast<double>(ticks) / static_cast<double>(second.QuadPart);
		}

		// The first byte is no harm: whoever is there has not begun.
		bool IsInside(std::span<const CodePlace> places, uintptr_t address)
		{
			if (address <= PlacesFrom || address >= PlacesTo)
				return false;
			for (const CodePlace& place : places)
				if (address > place.At && address < place.At + place.Bytes.size())
					return true;
			return false;
		}

		// Whether a call can come back into one of the places, by what is there now: a near call, or one by a pointer.
		bool HasReturns(std::span<const CodePlace> places)
		{
			constexpr uint8_t KindMask = 0x38;
			constexpr uint8_t ByPointer = 0x10;
			for (const CodePlace& place : places)
			{
				const auto* now = reinterpret_cast<const uint8_t*>(place.At);
				for (size_t i = 0; i < place.Bytes.size(); i++)
					if ((now[i] == CallNear && i + NearSize < place.Bytes.size())
						|| (now[i] == CallFar && i + 2 < place.Bytes.size() && (now[i + 1] & KindMask) == ByPointer))
						return true;
			}
			return false;
		}

#ifdef _WIN64
		uintptr_t CodeAt(const CONTEXT& context)
		{
			return context.Rip;
		}

		uintptr_t StackAt(const CONTEXT& context)
		{
			return context.Rsp;
		}
#else
		uintptr_t CodeAt(const CONTEXT& context)
		{
			return context.Eip;
		}

		uintptr_t StackAt(const CONTEXT& context)
		{
			return context.Esp;
		}
#endif

		bool IsAway(HANDLE thread, std::span<const CodePlace> places, bool returns, CodeWriter::BusyFn busy)
		{
			CONTEXT context = {};
			context.ContextFlags = CONTEXT_CONTROL;
			if (!GetThreadContext(thread, &context))
				return WaitForSingleObject(thread, 0) == WAIT_OBJECT_0;
			if (IsInside(places, CodeAt(context)) || (busy && busy(CodeAt(context))))
				return false;
			if (!returns)
				return true;

			// Read by the system, as the stack of a thread that is just ending can go meanwhile.
			MEMORY_BASIC_INFORMATION stack = {};
			if (!VirtualQuery(reinterpret_cast<const void*>(StackAt(context)), &stack, sizeof(stack))
				|| stack.State != MEM_COMMIT)
				return false;
			uintptr_t at = StackAt(context) & ~(sizeof(uintptr_t) - 1);
			const uintptr_t end = reinterpret_cast<uintptr_t>(stack.BaseAddress) + stack.RegionSize;
			while (at < end)
			{
				const size_t size = std::min<size_t>(end - at, sizeof(StackPart));
				SIZE_T read = 0;
				if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), StackPart.data(), size, &read)
					|| read != size)
					return false;
				for (size_t i = 0; i < size / sizeof(uintptr_t); i++)
					if (IsInside(places, StackPart[i]))
						return false;
				at += size;
			}
			return true;
		}
	}

	// Code of a module that others may be in: not what we made ourselves, and not a module that was just loaded.
	bool CodeWriter::IsLive(uintptr_t at)
	{
		MEMORY_BASIC_INFORMATION memory = {};
		return VirtualQuery(reinterpret_cast<const void*>(at), &memory, sizeof(memory)) && memory.Type == MEM_IMAGE
			&& (memory.Protect & Executable) && reinterpret_cast<uintptr_t>(memory.AllocationBase) != NewModule;
	}

	// The module whose patches this thread is putting in before anything runs it, or nothing. Gives back the one before,
	// as a module can be loaded while another is being patched.
	uintptr_t CodeWriter::SetNew(uintptr_t module)
	{
		return std::exchange(NewModule, module);
	}

	// Many places of one module, with one stop if others may be in it.
	void CodeWriter::WriteAll(std::span<const CodePlace> places)
	{
		if (places.empty())
			return;
		const bool live = IsLive(places[0].At);
		if (live && Put(places))
			return;
		if (live)
			Log::WriteLine(Channel::Error, "A thread stays in one of {} places from {:#x} on, each takes its own stop.",
				places.size(), places[0].At);
		for (const CodePlace& place : places)
			live ? Write(place.At, place.Bytes, true) : Copy(place.At, place.Bytes);
	}

	// Anywhere. False when it could not be written, or somebody never left that code: then only force writes it.
	bool CodeWriter::Write(uintptr_t at, std::span<const uint8_t> bytes, bool force)
	{
		if (bytes.empty())
			return true;
		if (!IsLive(at))
			return Copy(at, bytes);
		// One byte is there or not, and nobody can stand in it.
		if (bytes.size() == 1)
			return Copy(at, bytes);
		if (Collector == GetCurrentThreadId())
		{
			Keep(at, bytes);
			return true;
		}
		const CodePlace place{ at, bytes };
		if (!std::memcmp(reinterpret_cast<const void*>(at), bytes.data(), bytes.size()) || Retarget(at, bytes)
			|| Put({ &place, 1 }))
			return true;
		Log::WriteLine(Channel::Error, "A thread stays in the code at {:#x}.", at);
		return force && Copy(at, bytes);
	}

	// One value. Tables of a protected module lie in pages that may be executed, and there can be thousands of them: where
	// the processor stores it in one piece nobody has to stop.
	bool CodeWriter::Value(uintptr_t at, std::span<const uint8_t> bytes)
	{
		const bool whole = at % sizeof(LONG64) + bytes.size() <= sizeof(LONG64);
		return whole && Collector != GetCurrentThreadId() && IsLive(at) ? Store(at, bytes) : Write(at, bytes, true);
	}

	// From here on what this thread writes over code waits for Flush, so that all of it takes one stop.
	void CodeWriter::Collect()
	{
		Collector = GetCurrentThreadId();
	}

	// Whether what this thread writes over code waits for Flush.
	bool CodeWriter::Collects()
	{
		return Collector == GetCurrentThreadId();
	}

	// False when somebody never left one of the places: all of it is kept then, and tried again with a later frame. The
	// frames between grow, as each try costs one a stop.
	bool CodeWriter::Flush()
	{
		constexpr uint32_t MostRest = 64;
		if (const DWORD collector = Collector; collector && collector != GetCurrentThreadId())
			return false;
		Collector = 0;
		if (Rest)
		{
			Rest--;
			return false;
		}
		const bool in = PutKept();
		Fails = in ? 0 : Fails + 1;
		Rest = in ? 0 : std::min(Fails * Fails / 4, MostRest);
		return in;
	}

	bool CodeWriter::PutKept()
	{
		if (Kept.empty())
			return true;
		std::vector<CodePlace> places;
		for (const KeptCode& kept : Kept)
			places.push_back({ kept.At, kept.Bytes });
		const uint64_t began = GetTickCount64();
		const bool in = Put(places, Late ? 1 : FewTries);
		if (const bool late = Late.exchange(!in); in)
			Log::WriteLine("{} places of the client's code from {:#x} on are ours in one stop, {} ms{}.", places.size(),
				places[0].At, GetTickCount64() - began, late ? ", what waited for them goes on" : "");
		else if (!late)
			Log::WriteLine(Channel::Error,
				"{} places of the client's code from {:#x} on wait for a thread to leave, what needs them is off.",
				places.size(), places[0].At);
		if (in)
			Kept.clear();
		return in;
	}

	// For whoever writes there without collecting: what is kept for the place goes in first.
	bool CodeWriter::Settle(uintptr_t at, size_t size)
	{
		if (Collector != GetCurrentThreadId()
			|| std::ranges::none_of(Kept,
				[&](const KeptCode& kept) { return at < kept.At + kept.Bytes.size() && kept.At < at + size; }))
			return true;
		return PutKept();
	}

	// The places a stop is needed for. A single byte goes in without one and is not among them.
	std::vector<uintptr_t> CodeWriter::Collected()
	{
		std::vector<uintptr_t> places;
		for (const KeptCode& kept : Kept)
			places.push_back(kept.At);
		return places;
	}

	// What was collected is not in though its frame is over.
	bool CodeWriter::IsWaiting()
	{
		return Late.load(std::memory_order_relaxed);
	}

	// For this thread while it collects: what is switched on now would be on without its calls.
	bool CodeWriter::Holds()
	{
		return Late && Collector == GetCurrentThreadId();
	}

	// What is there, or will be when all that is kept is in.
	void CodeWriter::Look(uintptr_t at, std::span<uint8_t> into)
	{
		std::memcpy(into.data(), reinterpret_cast<const void*>(at), into.size());
		Overlay(at, into);
	}

	// Lays what is kept over bytes that were read there.
	void CodeWriter::Overlay(uintptr_t at, std::span<uint8_t> into) noexcept
	{
		if (Collector != GetCurrentThreadId())
			return;
		for (const KeptCode& kept : Kept)
			for (size_t i = 0; i < into.size(); i++)
				if (at + i >= kept.At && at + i < kept.At + kept.Bytes.size())
					into[i] = kept.Bytes[at + i - kept.At];
	}

	// Where a near call goes, or 0 for what is none.
	uintptr_t CodeWriter::Target(uintptr_t call)
	{
		std::array<uint8_t, NearSize> code = {};
		Look(call, code);
		int32_t offset = 0;
		std::memcpy(&offset, code.data() + 1, sizeof(offset));
		return code[0] == CallNear ? call + NearSize + offset : 0;
	}

	// For whoever stops a thread for another reason: two that stop each other would never go on.
	std::unique_lock<std::mutex> CodeWriter::Alone(int tries)
	{
		std::unique_lock lock(Mutex, std::try_to_lock);
		while (!lock && --tries > 0)
		{
			Sleep(1);
			lock = std::unique_lock(Mutex, std::try_to_lock);
		}
		return lock;
	}

	uint32_t CodeWriter::Stops()
	{
		return StopCount;
	}

	// From here on every stop is told with its place, as somebody may be playing.
	void CodeWriter::Follow()
	{
		StopsBefore = StopCount.load();
		FollowedAt = GetTickCount64();
		Followed = true;
	}

	std::string CodeWriter::Report()
	{
		const std::string after = Followed ? std::format(", {} of them after the first frame", StopCount - StopsBefore) : "";
		return std::format("all threads were stopped {} times so far to change the client's code{}, {:.1f} ms in all, longest {:.2f}",
			StopCount.load(), after, Milliseconds(StopTicks), Milliseconds(LongestStop));
	}

	// They go in in this order, so one that lies over another only in part is right too.
	void CodeWriter::Keep(uintptr_t at, std::span<const uint8_t> bytes)
	{
		for (KeptCode& kept : Kept)
			if (at >= kept.At && at + bytes.size() <= kept.At + kept.Bytes.size())
			{
				std::ranges::copy(bytes, kept.Bytes.begin() + (at - kept.At));
				return;
			}
		Kept.push_back({ at, { bytes.begin(), bytes.end() } });
	}

	// A pointer in one piece, as others may be calling through it.
	bool CodeWriter::Copy(uintptr_t at, std::span<const uint8_t> bytes)
	{
		void* const place = reinterpret_cast<void*>(at);
		DWORD before = 0;
		if (!VirtualProtect(place, bytes.size(), PAGE_EXECUTE_READWRITE, &before))
			return false;
		if (bytes.size() == sizeof(void*) && at % sizeof(void*) == 0)
		{
			void* value = nullptr;
			std::memcpy(&value, bytes.data(), sizeof(value));
			InterlockedExchangePointer(static_cast<void**>(place), value);
		}
		else
			std::memcpy(place, bytes.data(), bytes.size());
		VirtualProtect(place, bytes.size(), before, &before);
		FlushInstructionCache(GetCurrentProcess(), place, bytes.size());
		return true;
	}

	// Another target for a jump or call goes in at once, where the processor stores it in one piece.
	bool CodeWriter::Retarget(uintptr_t at, std::span<const uint8_t> bytes)
	{
		const uint8_t kind = *reinterpret_cast<const uint8_t*>(at);
		return bytes.size() == NearSize && kind == bytes[0] && (kind == CallNear || kind == JumpNear)
			&& (at + 1) % sizeof(LONG64) + sizeof(int32_t) <= sizeof(LONG64) && Store(at + 1, bytes.subspan(1));
	}

	// In one piece with what lies around it, all within eight bytes at an address the processor stores whole.
	bool CodeWriter::Store(uintptr_t at, std::span<const uint8_t> bytes)
	{
		const uintptr_t word = at & ~uintptr_t(sizeof(LONG64) - 1);
		const std::scoped_lock lock(Mutex);
		DWORD before = 0;
		auto* const place = reinterpret_cast<LONG64*>(word);
		if (!VirtualProtect(place, sizeof(*place), PAGE_EXECUTE_READWRITE, &before))
			return false;
		LONG64 now = *place;
		std::memcpy(reinterpret_cast<uint8_t*>(&now) + (at - word), bytes.data(), bytes.size());
		InterlockedExchange64(place, now);
		VirtualProtect(place, sizeof(*place), before, &before);
		FlushInstructionCache(GetCurrentProcess(), place, sizeof(*place));
		return true;
	}

	// Writes all of them while every other thread stands still outside of them, or none of them.
	bool CodeWriter::Put(std::span<const CodePlace> places, int tries, BusyFn busy)
	{
		const std::scoped_lock lock(Mutex);
		if (!NextThread)
			NextThread = reinterpret_cast<NextThreadFn>(
				reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtGetNextThread")));
		if (!NextThread)
			return false;

		std::vector<DWORD> before(places.size());
		size_t open = 0;
		for (; open < places.size(); open++)
			if (!VirtualProtect(reinterpret_cast<void*>(places[open].At), places[open].Bytes.size(),
					PAGE_EXECUTE_READWRITE, &before[open]))
				break;

		// A stack has thousands of values, and there can be thousands of places.
		PlacesFrom = UINTPTR_MAX;
		PlacesTo = 0;
		for (const CodePlace& place : places)
		{
			PlacesFrom = std::min(PlacesFrom, place.At);
			PlacesTo = std::max(PlacesTo, place.At + place.Bytes.size());
		}
		const bool returns = HasReturns(places);
		if (busy)
			busy(0);
		bool put = false;
		const uint32_t stopsBefore = StopCount;
		const uint64_t ticksBefore = StopTicks;
		for (int i = 0; open == places.size() && !put && i < tries; i++)
		{
			if (i)
				Sleep(1);
			// Nothing until Go may allocate or lock: a stopped thread can hold the heap.
			StopCount++;
			const uint64_t began = Ticks();
			put = Stop();
			for (size_t t = 0; put && t < Stopped; t++)
				put = !Asleep[t] || IsAway(Threads[t], places, returns, busy);
			if (put)
				for (const CodePlace& place : places)
					std::memcpy(reinterpret_cast<void*>(place.At), place.Bytes.data(), place.Bytes.size());
			Go();
			const uint64_t took = Ticks() - began;
			StopTicks += took;
			LongestStop = std::max<uint64_t>(LongestStop, took);
			if (StopCount % TellEvery == 0)
				Log::WriteLine(Channel::Error, "At {:#x}: {}.", places[0].At, Report());
		}

		while (open--)
		{
			void* const at = reinterpret_cast<void*>(places[open].At);
			VirtualProtect(at, places[open].Bytes.size(), before[open], &before[open]);
			FlushInstructionCache(GetCurrentProcess(), at, places[open].Bytes.size());
		}
		if (Followed && StopCount != stopsBefore)
			Log::WriteLine(Channel::Warning,
				"{:.1f} s after the first frame all threads were stopped {} times, {:.2f} ms, for {} places from {} on, {}.",
				static_cast<double>(GetTickCount64() - FollowedAt) / 1000.0, StopCount - stopsBefore,
				Milliseconds(StopTicks - ticksBefore), places.size(), Whereabouts(places[0].At),
				put ? "which are in" : "in vain");
		return put;
	}

	// All threads but this one. One that is begun meanwhile comes at the end of the system's list. No handle is closed
	// before Go: that call is one others put themselves in front of.
	bool CodeWriter::Stop()
	{
		HANDLE thread = nullptr;
		while (NextThread(GetCurrentProcess(), Last, ThreadAccess, 0, 0, &thread) >= 0)
		{
			Last = thread;
			if (Stopped == MostThreads)
				return false;
			Threads[Stopped] = thread;
			Asleep[Stopped++] = GetThreadId(thread) != GetCurrentThreadId() && SuspendThread(thread) != static_cast<DWORD>(-1);
		}
		return true;
	}

	void CodeWriter::Go()
	{
		for (size_t i = 0; i < Stopped; i++)
			if (Asleep[i])
				ResumeThread(Threads[i]);
		for (size_t i = 0; i < Stopped; i++)
			CloseHandle(Threads[i]);
		if (Last && (!Stopped || Threads[Stopped - 1] != Last))
			CloseHandle(Last);
		Stopped = 0;
		Last = nullptr;
	}
}
