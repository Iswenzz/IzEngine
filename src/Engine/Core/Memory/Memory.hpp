#pragma once
#include "Engine/Core/Base.hpp"

namespace IzEngine
{
	class API Memory
	{
	public:
		static void Read(uintptr_t address, void* data, size_t size);
		static void Probe(uintptr_t address, void* data, size_t size);
		static void SetDirect(int mode);
		static uint64_t Reads();
		static uint64_t SystemReads();
		static uint64_t CheckedReads();
		static uint64_t DifferentReads();
		static void Write(uintptr_t address, const std::string& bytes);
		static void Write(uintptr_t address, const std::vector<uint8_t>& bytes);
		static void Value(uintptr_t address, const void* value, size_t size);

		static void NOP(uintptr_t address, int size);
		static void JMP(uintptr_t address, uintptr_t to, int size = 5);
		static void JMPABS(uintptr_t address, uintptr_t to, int size = 14);
		static void CALL(uintptr_t address, uintptr_t to, int size = 5);
		static bool CALLPTR(uintptr_t address, uintptr_t to, int size = 6);

		static bool KeepRoom(size_t size);
		static void* Reserve(uintptr_t anchor, size_t size);
		static void* ReserveAbove(uintptr_t anchor, size_t size);

		static void** FindImport(uintptr_t base, const char* dllName, const char* funcName);
		static void* PatchImport(uintptr_t base, const char* dllName, const char* funcName, void* detour);

		static uintptr_t Swap(uintptr_t value);
		static uintptr_t LE(uintptr_t value);
		static uintptr_t BE(uintptr_t value);

		static std::vector<int> Pattern(const std::string& pattern);

		template <typename T>
		static inline void Set(uintptr_t address, T value)
		{
			// Anything else may be several instructions.
			if constexpr (std::is_arithmetic_v<T> || std::is_pointer_v<T>)
				Value(address, &value, sizeof(T));
			else
				Write(address, std::string(reinterpret_cast<char*>(&value), sizeof(T)));
		}

		template <typename T>
		static inline T Get(uintptr_t address)
		{
			T value{};
			Read(address, &value, sizeof(T));
			return value;
		}
	};
}
