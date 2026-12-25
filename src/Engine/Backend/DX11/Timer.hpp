#pragma once
#include "Base.hpp"

namespace IzEngine::RHI
{
	struct DX11Timer
	{
		std::string Name;
		Com<ID3D11Query> Begin;
		Com<ID3D11Query> End;
	};

	struct DX11TimerFrame
	{
		Com<ID3D11Query> Disjoint;
		std::vector<DX11Timer> Timers;
		size_t Used = 0;
		bool Pending = false;
	};
}
