#pragma once
#include "Asset.hpp"

namespace IzEngine::Assets
{
	// An asset as bytes, whole and ready to use, for the package of a finished game.
	class API AssetFile
	{
	public:
		static constexpr uint32_t Version = 1; // Raised with every change to what an asset holds.

		static std::vector<uint8_t> Write(const Asset& asset);
		static Ref<Asset> Read(std::span<const uint8_t> bytes, std::string& error);
	};
}
