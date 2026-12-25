#include "Base.hpp"

#include "Engine/Renderer/Drawing/Font.hpp"

namespace IzEngine
{
	static int CALLBACK OnFamily(const LOGFONTA* font, const TEXTMETRICA*, DWORD kind, LPARAM names)
	{
		// '@' marks a font turned for vertical writing.
		if (kind & TRUETYPE_FONTTYPE && font->lfFaceName[0] != '@')
			reinterpret_cast<std::vector<std::string>*>(names)->emplace_back(font->lfFaceName);
		return TRUE;
	}

	std::vector<std::string> Font::SystemNames()
	{
		std::vector<std::string> names;
		const HDC screen = GetDC(nullptr);

		EnumFontFamiliesA(screen, nullptr, OnFamily, reinterpret_cast<LPARAM>(&names));
		ReleaseDC(nullptr, screen);
		return names;
	}

	// One file may hold several fonts; start is where this one begins.
	std::vector<uint8_t> Font::SystemFile(const FontSpecification& spec, size_t& start)
	{
		std::vector<uint8_t> data;
		const HDC memory = CreateCompatibleDC(nullptr);
		const HFONT font = CreateFontA(-16, 0, 0, 0, spec.Weight, spec.Italic, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, spec.ID.c_str());
		const HGDIOBJ before = SelectObject(memory, font);

		// Windows gives some other font for a name it does not know.
		char given[LF_FACESIZE] = {};
		GetTextFaceA(memory, LF_FACESIZE, given);
		if (!_stricmp(given, spec.ID.c_str()))
		{
			constexpr DWORD collection = 'fctt';
			const DWORD alone = GetFontData(memory, 0, 0, nullptr, 0);
			const DWORD whole = GetFontData(memory, collection, 0, nullptr, 0);
			const bool shared = whole != GDI_ERROR && alone != GDI_ERROR && whole > alone;
			const DWORD size = shared ? whole : alone;

			if (size != GDI_ERROR && size)
			{
				data.resize(size);
				if (GetFontData(memory, shared ? collection : 0, 0, data.data(), size) != size)
					data.clear();
				start = shared ? whole - alone : 0;
			}
		}
		SelectObject(memory, before);
		DeleteObject(font);
		DeleteDC(memory);
		return data;
	}
}
