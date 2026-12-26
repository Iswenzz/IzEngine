#pragma once
#include "Engine/Core/Base.hpp"

#include <polyhook2/Detour/NatDetour.hpp>

namespace IzEngine
{
	// PolyHook's detour, whose jump goes in and out in one piece while nobody is in those bytes.
	class API LiveDetour : public PLH::NatDetour
	{
	public:
		using PLH::NatDetour::NatDetour;

		bool hook() override;
		bool unHook() override;
		bool mem_copy(uint64_t dest, uint64_t src, uint64_t size) const override;
		bool safe_mem_read(uint64_t src, uint64_t dest, uint64_t size, size_t& read) const noexcept override;

	private:
		std::vector<uint8_t> Client;
		mutable std::vector<uint8_t> Ours;
		bool Collects = false;

		bool Put(const std::vector<uint8_t>& bytes) const;
	};
}
