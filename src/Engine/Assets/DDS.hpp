#pragma once
#include "Asset.hpp"

namespace IzEngine::Assets
{
	class API DDS
	{
	public:
		static bool Is(std::span<const uint8_t> file);
		static bool Decode(std::span<const uint8_t> file, Texture& texture, std::string& error);
	};
}
