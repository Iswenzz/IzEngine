#pragma once
#include "Base.hpp"

namespace IzEngine::RHI
{
	// Anything in the default pool, which has to go before a reset and come back after it.
	class API DX9Volatile
	{
	public:
		virtual ~DX9Volatile() = default;
		virtual void Release() = 0;
		virtual bool Recreate() = 0;
	};

	// Made on the same device by somebody else, such as a headset's bridge. Its owner makes it again
	// when it is next needed.
	class API DX9Guest : public DX9Volatile
	{
	public:
		DX9Guest();
		~DX9Guest() override;
		DX9Guest(const DX9Guest&) = delete;
		DX9Guest& operator=(const DX9Guest&) = delete;

		bool Recreate() override;
		static void ReleaseAll();
	};
}
