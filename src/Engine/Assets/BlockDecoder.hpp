#pragma once
#include "Asset.hpp"

namespace IzEngine::Assets
{
	class API BlockDecoder
	{
	public:
		static bool Knows(RHI::Format format);
		static std::vector<uint8_t> Decode(RHI::Format format, std::span<const uint8_t> data, uint32_t width,
			uint32_t height);
		static bool Unpack(Texture& texture);
	};
}
