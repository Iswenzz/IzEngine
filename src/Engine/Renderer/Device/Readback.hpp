#pragma once
#include "Types.hpp"

namespace IzEngine::RHI
{
	class API Readback
	{
	public:
		uint32_t Width = 0;
		uint32_t Height = 0;
		RHI::Format Format = Format::Unknown;

		virtual ~Readback() = default;
		virtual bool Read(std::vector<uint8_t>& pixels, bool wait) = 0;
	};
}
