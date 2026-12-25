#pragma once
#include "Types.hpp"

namespace IzEngine::RHI
{
	class API Program
	{
	public:
		ProgramDesc Desc;

		virtual ~Program() = default;
	};
}
