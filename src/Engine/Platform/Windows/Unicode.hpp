#pragma once
#include "Engine/Core/Base.hpp"

namespace IzEngine
{
	class API Unicode
	{
	public:
		static std::wstring Widen(std::string_view text);
		static std::string Narrow(std::wstring_view text);
	};
}
