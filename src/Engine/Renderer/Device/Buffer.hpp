#pragma once
#include "Types.hpp"

namespace IzEngine::RHI
{
	class API Buffer
	{
	public:
		BufferDesc Desc;

		virtual ~Buffer() = default;
	};
}
