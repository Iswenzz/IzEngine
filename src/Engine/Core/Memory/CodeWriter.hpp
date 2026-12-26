#pragma once
#include "Engine/Core/Base.hpp"

namespace IzEngine
{
	struct CodePlace
	{
		uintptr_t At = 0;
		std::span<const uint8_t> Bytes;
	};

	// Writes over code that other threads may be running.
	class API CodeWriter
	{
	public:
		using BusyFn = bool (*)(uintptr_t address);
		static constexpr int ManyTries = 100;
		static constexpr int FewTries = 5;

		static bool Put(std::span<const CodePlace> places, int tries = ManyTries, BusyFn busy = nullptr);
		static void Collect();
		static bool Collects();
		static bool Flush();
		static bool Settle(uintptr_t at, size_t size);
		static std::vector<uintptr_t> Collected();
		static bool IsWaiting();
		static bool Holds();
		static void Look(uintptr_t at, std::span<uint8_t> into);
		static void Overlay(uintptr_t at, std::span<uint8_t> into) noexcept;
		static uintptr_t Target(uintptr_t call);
		static std::unique_lock<std::mutex> Alone(int tries = 1);
		static uint32_t Stops();
		static void Follow();
		static std::string Report();
		static bool Write(uintptr_t at, std::span<const uint8_t> bytes, bool force = false);
		static bool Value(uintptr_t at, std::span<const uint8_t> bytes);
		static void WriteAll(std::span<const CodePlace> places);
		static uintptr_t SetNew(uintptr_t module);

	private:
		static bool PutKept();
		static void Keep(uintptr_t at, std::span<const uint8_t> bytes);
		static bool IsLive(uintptr_t at);
		static bool Copy(uintptr_t at, std::span<const uint8_t> bytes);
		static bool Retarget(uintptr_t at, std::span<const uint8_t> bytes);
		static bool Store(uintptr_t at, std::span<const uint8_t> bytes);
		static bool Stop();
		static void Go();
	};
}
