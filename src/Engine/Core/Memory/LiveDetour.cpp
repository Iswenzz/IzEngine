#include "LiveDetour.hpp"
#include "CodeWriter.hpp"

namespace IzEngine
{
	// PolyHook makes the way back and tells it before it writes the jump, which is kept here until all of it is there.
	bool LiveDetour::hook()
	{
		Ours.clear();
		Collects = true;
		const bool made = PLH::NatDetour::hook();
		Collects = false;
		if (!made || Ours.empty())
			return false;

		Client.resize(Ours.size());
		CodeWriter::Look(m_fnAddress, Client);
		m_hooked = Put(Ours);
		return m_hooked;
	}

	// The way back stays: somebody may still be on it.
	bool LiveDetour::unHook()
	{
		if (!m_hooked || !Put(Client))
			return false;
		m_hooked = false;
		return true;
	}

	bool LiveDetour::mem_copy(uint64_t dest, uint64_t src, uint64_t size) const
	{
		if (!Collects || !m_hookSize || dest < m_fnAddress || dest + size > m_fnAddress + m_hookSize)
			return PLH::NatDetour::mem_copy(dest, src, size);
		if (Ours.empty())
		{
			Ours.resize(m_hookSize);
			CodeWriter::Look(m_fnAddress, Ours);
		}
		std::memcpy(Ours.data() + (dest - m_fnAddress), reinterpret_cast<const void*>(src), size);
		return true;
	}

	// All that PolyHook reads of the client goes through here. It has to see a jump that is still kept: a second hook on
	// the same function goes behind it.
	bool LiveDetour::safe_mem_read(uint64_t src, uint64_t dest, uint64_t size, size_t& read) const noexcept
	{
		if (!PLH::NatDetour::safe_mem_read(src, dest, size, read))
			return false;
		CodeWriter::Overlay(src, { reinterpret_cast<uint8_t*>(dest), read });
		return true;
	}

	bool LiveDetour::Put(const std::vector<uint8_t>& bytes) const
	{
		return CodeWriter::Write(m_fnAddress, bytes);
	}
}
