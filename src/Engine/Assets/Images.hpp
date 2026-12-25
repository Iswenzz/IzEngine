#pragma once
#include "Asset.hpp"

namespace IzEngine::Assets
{
	class API Images
	{
	public:
		static constexpr uint32_t MaxSide = 16384;

		static Ref<Texture> Decode(std::span<const uint8_t> file, std::string& error);
		static Ref<Texture> Load(const std::filesystem::path& path, std::string& error);
		static bool SavePng(const std::filesystem::path& path, std::span<const uint8_t> rgba, uint32_t width,
			uint32_t height, std::string& error);
		static std::vector<uint8_t> EncodePng(std::span<const uint8_t> rgba, uint32_t width, uint32_t height,
			std::string& error);
		static void MakeMips(Texture& texture);

	private:
		static bool Unpack(std::span<const uint8_t> file, Texture& texture, std::string& error);
	};
}
