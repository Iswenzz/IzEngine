#pragma once
#include "Engine/Core/Base.hpp"

namespace IzEngine
{
	class API StringUtils
	{
	public:
		static std::string ToLower(const std::string& str);
		static std::string NormalizePath(const std::string& path);
		static std::string ToUtf8(const std::filesystem::path& path);
		static std::filesystem::path FromUtf8(const std::string& path);
		static std::vector<uint32_t> Codepoints(const std::string& text);
		static std::string Base64(std::span<const uint8_t> bytes);
	};
}
