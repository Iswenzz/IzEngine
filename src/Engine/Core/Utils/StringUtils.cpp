#include "StringUtils.hpp"

namespace IzEngine
{
	std::string StringUtils::ToLower(const std::string& str)
	{
		std::string result = str;
		std::ranges::transform(result, result.begin(), [](unsigned char c) { return std::tolower(c); });
		return result;
	}

	std::string StringUtils::NormalizePath(const std::string& path)
	{
		std::string result = path;
		std::ranges::replace(result, '\\', '/');
		std::ranges::transform(result, result.begin(), [](unsigned char c) { return std::tolower(c); });
		return result;
	}

	// What Windows' Latin code page has where Latin 1 has control codes.
	constexpr uint32_t Windows1252[] = { 0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030,
		0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
		0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178 };

	// A byte that is not UTF-8 is a letter of Windows' Latin code page, as in the older games.
	std::vector<uint32_t> StringUtils::Codepoints(const std::string& text)
	{
		std::vector<uint32_t> codes;
		codes.reserve(text.size());
		for (size_t i = 0; i < text.size();)
		{
			const auto lead = static_cast<uint8_t>(text[i]);
			const size_t size = lead < 0x80	  ? 1
				: lead >= 0xC2 && lead < 0xE0 ? 2
				: lead >= 0xE0 && lead < 0xF0 ? 3
				: lead >= 0xF0 && lead < 0xF5 ? 4
											  : 0;
			uint32_t code = size > 1 ? lead & (0xFF >> (size + 1)) : lead;
			bool whole = size && i + size <= text.size();

			for (size_t k = 1; k < size && whole; k++)
			{
				const auto next = static_cast<uint8_t>(text[i + k]);
				whole = (next & 0xC0) == 0x80;
				code = code << 6 | (next & 0x3F);
			}
			codes.push_back(whole ? code : lead < 0xA0 ? Windows1252[lead - 0x80] : lead);
			i += whole ? size : 1;
		}
		return codes;
	}

	std::string StringUtils::Base64(std::span<const uint8_t> bytes)
	{
		static constexpr char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		std::string text;

		text.reserve((bytes.size() + 2) / 3 * 4);
		for (size_t i = 0; i < bytes.size(); i += 3)
		{
			const size_t count = std::min<size_t>(bytes.size() - i, 3);
			uint32_t bits = 0;

			for (size_t k = 0; k < 3; k++)
				bits = bits << 8 | (k < count ? bytes[i + k] : 0u);

			for (size_t k = 0; k < 4; k++)
				text += k <= count ? letters[bits >> (18 - 6 * k) & 63] : '=';
		}
		return text;
	}

	// What the zip library takes paths in, which path::string() is not: that is the system's code page.
	std::string StringUtils::ToUtf8(const std::filesystem::path& path)
	{
		const auto text = path.u8string();
		return { text.begin(), text.end() };
	}

	std::filesystem::path StringUtils::FromUtf8(const std::string& path)
	{
		return std::u8string(path.begin(), path.end());
	}
}
