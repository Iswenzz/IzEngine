#pragma once
#include "Base.hpp"

namespace IzEngine::RHI
{
	struct DX9Timer
	{
		std::string Name;
		ComPtr<IDirect3DQuery9> Begin;
		ComPtr<IDirect3DQuery9> End;
	};

	struct DX9TimerFrame
	{
		ComPtr<IDirect3DQuery9> Frequency;
		std::vector<DX9Timer> Timers;
		size_t Used = 0;
		bool Pending = false;
	};
}
