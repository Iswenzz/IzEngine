#include "Volatile.hpp"

namespace IzEngine::RHI
{
	static std::set<DX9Guest*>& Guests()
	{
		static std::set<DX9Guest*> guests;
		return guests;
	}

	DX9Guest::DX9Guest()
	{
		Guests().insert(this);
	}

	DX9Guest::~DX9Guest()
	{
		Guests().erase(this);
	}

	bool DX9Guest::Recreate()
	{
		return true;
	}

	void DX9Guest::ReleaseAll()
	{
		for (DX9Guest* guest : Guests())
			guest->Release();
	}
}
