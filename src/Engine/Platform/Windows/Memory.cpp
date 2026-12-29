#include "Base.hpp"

#include "Engine/Core/Memory/CodeWriter.hpp"
#include "Engine/Core/Memory/Memory.hpp"

namespace IzEngine
{
	namespace
	{
		constexpr uintptr_t PageShift = 12;
		constexpr uintptr_t UserEnd = 0x7FFFFFFF0000;
		constexpr size_t CopyLimit = 64;
		constexpr char Nop = '\x90';
		constexpr DWORD Unreadable = PAGE_NOACCESS | PAGE_GUARD;

		// What a query found of a page, with the second it was asked in; the top bit marks a plain one.
		constexpr int PlainBits = 10;
		constexpr uint64_t PlainBit = uint64_t(1) << 63;
		std::array<std::atomic<uint64_t>, size_t(1) << PlainBits> PlainPages;

		// 0 the system's read every time, 1 direct, 2 direct and each one compared with the system's.
		constexpr int Compared = 2;
		std::atomic<int> DirectReads = 1;
		std::atomic<uint64_t> ReadCount = 0;
		std::atomic<uint64_t> SystemCount = 0;
		std::atomic<uint64_t> CheckCount = 0;
		std::atomic<uint64_t> DifferCount = 0;

		constexpr uintptr_t Granularity = 0x10000;
		constexpr size_t PageSize = size_t(1) << PageShift;
		constexpr uintptr_t SearchReach = 0x7FFF0000;
		constexpr uintptr_t KeptReach = 0x7C000000;
		// Where the system's own shared page lies.
		constexpr uintptr_t KeptEnd = 0x7FFE0000;

		uintptr_t AlignUp(uintptr_t value, uintptr_t to)
		{
			return (value + to - 1) & ~(to - 1);
		}

		// A block that is handed out piece by piece.
		struct Region
		{
			uintptr_t Base = 0;
			size_t Used = 0;
			size_t Size = 0;

			uintptr_t Next(size_t size) const
			{
				return AlignUp(Base + Used, size >= PageSize ? PageSize : sizeof(uintptr_t));
			}

			bool Fits(size_t size) const
			{
				return Size && Next(size) + size <= Base + Size;
			}

			void* Take(size_t size)
			{
				const uintptr_t at = Next(size);
				Used = at + size - Base;
				return reinterpret_cast<void*>(at);
			}
		};

		std::mutex RegionLock;
		std::vector<Region> Regions;
		Region Kept;

		void* TakeKept(size_t size)
		{
			void* const at = reinterpret_cast<void*>(Kept.Next(size));
			return VirtualAlloc(at, size, MEM_COMMIT, PAGE_EXECUTE_READWRITE) ? Kept.Take(size) : nullptr;
		}

		// The first free piece that starts and ends in there. The rest of it is for later ones.
		void* Search(uintptr_t first, uintptr_t last, size_t size)
		{
			const size_t room = AlignUp(size, Granularity);
			MEMORY_BASIC_INFORMATION info = {};
			for (uintptr_t at = first; at + room <= last && VirtualQuery(reinterpret_cast<LPCVOID>(at), &info, sizeof(info));)
			{
				const uintptr_t end = reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
				if (info.State == MEM_FREE && end - at >= room
					&& VirtualAlloc(reinterpret_cast<void*>(at), room, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE))
				{
					Regions.push_back({ at, 0, room });
					return Regions.back().Take(size);
				}
				at = AlignUp(end, Granularity);
			}
			return nullptr;
		}

		void Count(std::atomic<uint64_t>& counter)
		{
			counter.store(counter.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
		}

		std::atomic<uint64_t>& PlainSlot(uintptr_t page)
		{
			return PlainPages[(page * 0x9E3779B97F4A7C15ull) >> (64 - PlainBits)];
		}

		// Never zero, so an empty slot stands for no page.
		uint64_t PlainStamp(uintptr_t page)
		{
			return (static_cast<uint64_t>(page) << 17) | (((GetTickCount64() >> 10) & 0xFFFF) << 1) | 1;
		}

		// Only a loaded module's pages. The heap's and the stacks' can go or turn into guard pages meanwhile:
		// a plain read would use the guard up, and a fault would pass every first chance handler.
		bool Plain(uintptr_t page)
		{
			const uint64_t stamp = PlainStamp(page);
			std::atomic<uint64_t>& slot = PlainSlot(page);
			const uint64_t known = slot.load(std::memory_order_relaxed);

			if ((known & ~PlainBit) == stamp)
				return (known & PlainBit) != 0;

			MEMORY_BASIC_INFORMATION info = {};
			const bool plain = VirtualQuery(reinterpret_cast<LPCVOID>(page << PageShift), &info, sizeof(info))
				&& info.State == MEM_COMMIT && info.Type == MEM_IMAGE && info.Protect && !(info.Protect & Unreadable);

			slot.store(stamp | (plain ? PlainBit : 0), std::memory_order_relaxed);
			return plain;
		}

		int Fault(DWORD code)
		{
			return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_GUARD_PAGE || code == EXCEPTION_IN_PAGE_ERROR
				? EXCEPTION_EXECUTE_HANDLER
				: EXCEPTION_CONTINUE_SEARCH;
		}

		// A module can be unloaded between the query and the copy.
		bool Copy(uintptr_t address, void* data, size_t size)
		{
			__try
			{
				std::memcpy(data, reinterpret_cast<const void*>(address), size);
				return true;
			}
			__except (Fault(GetExceptionCode()))
			{
				return false;
			}
		}
	}

	// The system's read is a call into the kernel, a quarter of a microsecond each, and some callers read
	// hundreds of globals a frame.
	void Memory::Read(uintptr_t address, void* data, size_t size)
	{
		IZ_ASSERT(address, "Address nullptr.");

		Count(ReadCount);

		const int mode = DirectReads.load(std::memory_order_relaxed);
		const uintptr_t end = address + size;
		const uintptr_t first = address >> PageShift;
		const uintptr_t last = (end - 1) >> PageShift;

		if (!mode || !size || size > CopyLimit || end < address || end > UserEnd || !Plain(first)
			|| (last != first && !Plain(last)))
		{
			Probe(address, data, size);
			return;
		}
		// Through a copy, so a read that fails halfway leaves the caller's value as the system's read does.
		uint8_t copy[CopyLimit];
		if (!Copy(address, copy, size))
		{
			PlainSlot(first).store(0, std::memory_order_relaxed);
			PlainSlot(last).store(0, std::memory_order_relaxed);
			Probe(address, data, size);
			return;
		}
		if (mode >= Compared)
		{
			uint8_t system[CopyLimit];
			std::memcpy(system, data, size);
			Probe(address, system, size);
			Count(CheckCount);

			if (std::memcmp(system, copy, size) != 0)
				Count(DifferCount);
		}
		std::memcpy(data, copy, size);
	}

	// For an address that may be anything: it fails without a fault and leaves a guard page armed.
	void Memory::Probe(uintptr_t address, void* data, size_t size)
	{
		Count(SystemCount);

		SIZE_T read = 0;
		ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(address), data, size, &read);
	}

	void Memory::SetDirect(int mode)
	{
		DirectReads = mode;
	}

	uint64_t Memory::Reads()
	{
		return ReadCount.load(std::memory_order_relaxed);
	}

	uint64_t Memory::SystemReads()
	{
		return SystemCount.load(std::memory_order_relaxed);
	}

	uint64_t Memory::CheckedReads()
	{
		return CheckCount.load(std::memory_order_relaxed);
	}

	uint64_t Memory::DifferentReads()
	{
		return DifferCount.load(std::memory_order_relaxed);
	}

	void Memory::Write(uintptr_t address, const std::string& bytes)
	{
		IZ_ASSERT(address, "Address nullptr.");
		CodeWriter::Write(address, { reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size() }, true);
	}

	void Memory::Write(uintptr_t address, const std::vector<uint8_t>& bytes)
	{
		IZ_ASSERT(address, "Address nullptr.");
		CodeWriter::Write(address, { reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size() }, true);
	}

	// One value, which is data or a number inside an instruction, but never several instructions.
	void Memory::Value(uintptr_t address, const void* value, size_t size)
	{
		IZ_ASSERT(address, "Address nullptr.");
		CodeWriter::Value(address, { static_cast<const uint8_t*>(value), size });
	}

	void Memory::NOP(uintptr_t address, int size)
	{
		Write(address, std::string(size, Nop));
	}

	void Memory::JMP(uintptr_t address, uintptr_t to, int size)
	{
		IZ_ASSERT(size >= 5, "JMP needs at least 5 bytes.");

		const intptr_t delta = static_cast<intptr_t>(to) - static_cast<intptr_t>(address + 5);
		IZ_ASSERT(delta >= INT32_MIN && delta <= INT32_MAX, "JMP target out of rel32 range.");

		const int32_t rel = static_cast<int32_t>(delta);
		std::string bytes = "\xE9";

		bytes.append(reinterpret_cast<const char*>(&rel), sizeof(rel));

		bytes.resize(size, Nop);
		Write(address, bytes);
	}

	void Memory::JMPABS(uintptr_t address, uintptr_t to, int size)
	{
#ifdef PLATFORM_64
		IZ_ASSERT(size >= 14, "JMPABS needs at least 14 bytes.");

		std::string bytes("\xFF\x25\x00\x00\x00\x00", 6);
		bytes.append(reinterpret_cast<const char*>(&to), sizeof(to));

		bytes.resize(size, Nop);
		Write(address, bytes);
#else
		JMP(address, to, size);
#endif
	}

	void Memory::CALL(uintptr_t address, uintptr_t to, int size)
	{
		IZ_ASSERT(size >= 5, "CALL needs at least 5 bytes.");

		const intptr_t delta = static_cast<intptr_t>(to) - static_cast<intptr_t>(address + 5);
		IZ_ASSERT(delta >= INT32_MIN && delta <= INT32_MAX, "CALL target out of rel32 range.");

		const int32_t rel = static_cast<int32_t>(delta);
		std::string bytes = "\xE8";

		bytes.append(reinterpret_cast<const char*>(&rel), sizeof(rel));

		bytes.resize(size, Nop);
		Write(address, bytes);
	}

	// Six bytes: an indirect call through a pointer within the operand's reach, for a target too far for
	// CALL's rel32 where JMPABS's fourteen bytes do not fit.
	bool Memory::CALLPTR(uintptr_t address, uintptr_t to, int size)
	{
		IZ_ASSERT(size >= 6, "CALLPTR needs at least 6 bytes.");

		auto* slot = static_cast<uintptr_t*>(Reserve(address, sizeof(uintptr_t)));
		if (!slot)
			return false;

		*slot = to;

		const intptr_t delta = reinterpret_cast<intptr_t>(slot) - static_cast<intptr_t>(address + 6);
		if (delta < INT32_MIN || delta > INT32_MAX)
			return false;

		const int32_t rel = static_cast<int32_t>(delta);
		std::string bytes("\xFF\x15", 2);

		bytes.append(reinterpret_cast<const char*>(&rel), sizeof(rel));

		bytes.resize(size, Nop);
		Write(address, bytes);
		return true;
	}

	// From before the client's first module on, as its heap takes all that is free below 4 GB. Right under 2 GB: above
	// every module, which lie further down, and within reach of the lowest.
	bool Memory::KeepRoom(size_t size)
	{
		const std::scoped_lock lock(RegionLock);
		if (Kept.Size)
			return true;

		uintptr_t best = 0;
		MEMORY_BASIC_INFORMATION info = {};
		for (uintptr_t at = Granularity; at < KeptEnd && VirtualQuery(reinterpret_cast<LPCVOID>(at), &info, sizeof(info));
			at = reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize)
		{
			const uintptr_t start = AlignUp(at, Granularity);
			const uintptr_t end =
				std::min<uintptr_t>(reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize, KeptEnd);
			if (info.State == MEM_FREE && end > start && end - start >= size + Granularity)
				best = (end - size) & ~(Granularity - 1);
		}
		if (!best || !VirtualAlloc(reinterpret_cast<void*>(best), size, MEM_RESERVE, PAGE_NOACCESS))
		{
			Log::WriteLine(Channel::Error, "Memory: no {} KB under 2 GB to keep for code beside the client's.", size >> 10);
			return false;
		}
		Kept = { best, 0, size };
		Log::WriteLine("Memory: {} KB at {:#x} are kept for code beside the client's.", size >> 10, best);
		return true;
	}

	// Memory within a rel32 operand's reach of the anchor, which may be executed; whole pages from a page's start on, as
	// their owners protect them. Permanent, as it backs patched code that lives as long as the process.
	void* Memory::Reserve(uintptr_t anchor, size_t size)
	{
		const std::scoped_lock lock(RegionLock);

		// The anchor's module may go on for some way behind it.
		if (const uintptr_t at = Kept.Next(size); Kept.Fits(size) && at + size < anchor + KeptReach && anchor < at + KeptReach)
			if (void* const place = TakeKept(size))
				return place;

		// Half the range on each side, so a slot handed out now still reaches an anchor patched later.
		for (Region& region : Regions)
		{
			const auto delta = static_cast<intptr_t>(region.Next(size)) - static_cast<intptr_t>(anchor);
			if (region.Fits(size) && delta >= INT32_MIN / 2 && delta <= INT32_MAX / 2)
				return region.Take(size);
		}

		const uintptr_t first = anchor > SearchReach ? (anchor - SearchReach) & ~(Granularity - 1) : Granularity;
		if (void* const place = Search(first, anchor + SearchReach, size))
			return place;
		Log::WriteLine(Channel::Error, "Memory: no room for {} bytes within reach of {:#x}.", size, anchor);
		return nullptr;
	}

	// The same for what has to lie behind the anchor.
	void* Memory::ReserveAbove(uintptr_t anchor, size_t size)
	{
		const std::scoped_lock lock(RegionLock);
		if (const uintptr_t at = Kept.Next(size); Kept.Fits(size) && at > anchor && at + size < anchor + KeptReach)
			if (void* const place = TakeKept(size))
				return place;
		if (void* const place = Search(AlignUp(anchor + 1, Granularity), anchor + KeptReach, size))
			return place;
		Log::WriteLine(Channel::Error, "Memory: no room for {} bytes above {:#x}.", size, anchor);
		return nullptr;
	}

	void** Memory::FindImport(uintptr_t base, const char* dllName, const char* funcName)
	{
		IZ_ASSERT(base, "Base nullptr.");

		const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
		if (dos->e_magic != IMAGE_DOS_SIGNATURE)
			return nullptr;

		const auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		if (nt->Signature != IMAGE_NT_SIGNATURE)
			return nullptr;

		const auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
		if (!dir.VirtualAddress)
			return nullptr;

		auto imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
		for (; imp->Name; ++imp)
		{
			if (_stricmp(reinterpret_cast<const char*>(base + imp->Name), dllName) != 0)
				continue;

			const auto names = imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk;
			auto thunk = reinterpret_cast<IMAGE_THUNK_DATA*>(base + names);
			auto iat = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);

			for (; thunk->u1.AddressOfData; ++thunk, ++iat)
			{
				if (thunk->u1.Ordinal & IMAGE_ORDINAL_FLAG)
					continue;

				const auto name = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + thunk->u1.AddressOfData);
				if (strcmp(reinterpret_cast<const char*>(name->Name), funcName) == 0)
					return reinterpret_cast<void**>(&iat->u1.Function);
			}
		}
		return nullptr;
	}

	void* Memory::PatchImport(uintptr_t base, const char* dllName, const char* funcName, void* detour)
	{
		void** slot = FindImport(base, dllName, funcName);
		if (!slot)
			return nullptr;

		void* original = *slot;
		Set<void*>(reinterpret_cast<uintptr_t>(slot), detour);
		return original;
	}

	uintptr_t Memory::Swap(uintptr_t value)
	{
		uintptr_t result = 0;
		for (size_t i = 0; i < sizeof(value); ++i)
			result |= ((value >> (i * 8)) & 0xFF) << ((sizeof(value) - 1 - i) * 8);
		return result;
	}

	uintptr_t Memory::LE(uintptr_t value)
	{
		if constexpr (std::endian::native == std::endian::little)
			return value;
		else
			return Swap(value);
	}

	uintptr_t Memory::BE(uintptr_t value)
	{
		if constexpr (std::endian::native == std::endian::big)
			return value;
		else
			return Swap(value);
	}

	std::vector<int> Memory::Pattern(const std::string& pattern)
	{
		std::vector<int> result;
		for (size_t i = 0; i < pattern.size(); ++i)
		{
			if (pattern[i] == ' ')
				continue;

			if (pattern[i] == '?')
			{
				result.push_back(-1);
				if (i + 1 < pattern.size() && pattern[i + 1] == '?')
					++i;
				continue;
			}
			const std::string byte = pattern.substr(i, 2);
			char* end = nullptr;
			const long value = std::strtol(byte.c_str(), &end, 16);

			if (end == byte.c_str())
			{
				Log::WriteLine(Channel::Error, "Invalid byte pattern: {}", pattern);
				return {};
			}
			result.push_back(static_cast<int>(value));
			++i;
		}
		return result;
	}
}
