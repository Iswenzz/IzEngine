#include "Base.hpp"

#include "Unicode.hpp"

namespace IzEngine
{
	std::wstring Unicode::Widen(std::string_view text)
	{
		const int length = static_cast<int>(text.size());
		std::wstring out(MultiByteToWideChar(CP_UTF8, 0, text.data(), length, nullptr, 0), L'\0');

		MultiByteToWideChar(CP_UTF8, 0, text.data(), length, out.data(), static_cast<int>(out.size()));
		return out;
	}

	std::string Unicode::Narrow(std::wstring_view text)
	{
		const int length = static_cast<int>(text.size());
		std::string out(WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr), '\0');

		WideCharToMultiByte(CP_UTF8, 0, text.data(), length, out.data(), static_cast<int>(out.size()), nullptr, nullptr);
		return out;
	}
}
