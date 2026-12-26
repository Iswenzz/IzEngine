#include "Font.hpp"
#include "Draw2D.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/IO/VFS.hpp"
#include "Engine/Core/Utils/StringUtils.hpp"

#pragma warning(push, 0)
#define STBRP_STATIC
#define STB_RECT_PACK_IMPLEMENTATION
#include <stb_rect_pack.h> // the interface names its types ahead, which the other header would make anew
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>
#pragma warning(pop)

namespace IzEngine
{
	struct FontFile
	{
		std::vector<uint8_t> Data;
		stbtt_fontinfo Info = {};
	};

	constexpr std::pair<const char*, const char*> Bundled[] = {
		{ FONT_OPENSANS, "Fonts/OpenSans-Regular.ttf" },
		{ FONT_SPACERANGER, "Fonts/SpaceRanger.ttf" },
	};

	static std::unordered_map<std::string, Ref<FontFile>>& Files()
	{
		static std::unordered_map<std::string, Ref<FontFile>> files;
		return files;
	}

	static std::unordered_map<std::string, Ref<Font>>& Fonts()
	{
		static std::unordered_map<std::string, Ref<Font>> fonts;
		return fonts;
	}

	static std::set<Font*>& Living()
	{
		static std::set<Font*> living;
		return living;
	}

	static Ref<FontFile> Open(std::vector<uint8_t> data, size_t start = 0)
	{
		constexpr size_t smallest = 12;
		if (data.size() < smallest)
			return nullptr;

		auto file = CreateRef<FontFile>();
		file->Data = std::move(data);
		const int offset = start ? static_cast<int>(start) : stbtt_GetFontOffsetForIndex(file->Data.data(), 0);
		if (offset < 0 || !stbtt_InitFont(&file->Info, file->Data.data(), offset))
			return nullptr;
		return file;
	}

	template <typename T>
	static void ForEachLetter(const std::string& text, const T& use)
	{
		for (const uint32_t code : StringUtils::Codepoints(text))
		{
			if (code == '\t')
			{
				for (int i = 0; i < 4; i++)
					use(uint32_t(' '));
			}
			else if (code == '\n' || code >= ' ')
				use(code);
		}
	}

	Font::Font(const FontSpecification& spec, const Ref<FontFile>& file) : Spec(spec), File(file)
	{
		Living().insert(this);
		Spec.Source = {};

		int ascent = 0;
		int descent = 0;
		int gap = 0;

		stbtt_GetFontVMetrics(&File->Info, &ascent, &descent, &gap);
		Scale = static_cast<float>(Spec.Height) / static_cast<float>(std::max(ascent - descent, 1));
		Baseline = static_cast<int>(std::lround(static_cast<float>(ascent) * Scale));
	}

	Font::~Font()
	{
		Living().erase(this);
	}

	Ref<Font> Font::Load(const std::string& path, int height)
	{
		return Create({ .ID = path, .Height = height, .Source = VFS::GetFile(path) });
	}

	// Falls back to the default font; null only when that is missing too.
	Ref<Font> Font::Create(const FontSpecification& spec)
	{
		FontSpecification wanted = spec;
		wanted.Height = std::clamp(spec.Height, 1, 512);
		if (wanted.ID.empty())
			wanted.ID = spec.Source.Path.string();

		const std::string key = std::format("{}|{}|{}|{}", wanted.ID, wanted.Height, spec.Weight, spec.Italic);
		const auto it = Fonts().find(key);

		// The default font may stand in for one whose file comes only now.
		if (it != Fonts().end() && (it->second->Spec.ID == wanted.ID || !wanted.Source.IsValid()))
			return it->second;

		Ref<FontFile> file = Find(wanted);
		if (!file)
		{
			Log::WriteLine(Channel::Warning, "Font not found: {}", wanted.ID);
			if (wanted.ID == FONT_OPENSANS)
				return nullptr;

			const Ref<Font> font = Create({ .ID = FONT_OPENSANS, .Height = wanted.Height });
			if (font)
				Fonts()[key] = font;
			return font;
		}
		auto font = CreateRef<Font>(wanted, file);
		Fonts()[key] = font;
		return font;
	}

	Ref<Font> Font::Default()
	{
		return Create({ .ID = FONT_OPENSANS });
	}

	Ref<FontFile> Font::Find(const FontSpecification& spec)
	{
		if (const auto it = Files().find(spec.ID); it != Files().end())
			return it->second;

		Ref<FontFile> file = spec.Source.IsValid() ? Open(spec.Source.Data) : nullptr;
		for (const auto& [name, path] : Bundled)
		{
			if (!file && spec.ID == name)
				file = Open(VFS::GetFile(path).Data);
		}
		if (file)
		{
			if (!std::ranges::contains(List(), spec.ID))
				List().push_back(spec.ID);
			return Files()[spec.ID] = file;
		}
		const std::string key = std::format("{}|{}|{}", spec.ID, spec.Weight, spec.Italic);
		if (const auto it = Files().find(key); it != Files().end())
			return it->second;

		size_t start = 0;
		std::vector<uint8_t> data = SystemFile(spec, start);

		file = data.empty() ? nullptr : Open(std::move(data), start);
		if (file)
			Files()[key] = file;
		return file;
	}

	std::vector<std::string>& Font::List()
	{
		static std::vector<std::string> names = []
		{
			std::vector<std::string> list;
			for (const auto& [name, path] : Bundled)
				list.emplace_back(name);

			std::ranges::copy(SystemNames(), std::back_inserter(list));
			return list;
		}();
		return names;
	}

	const std::vector<std::string>& Font::Names()
	{
		return List();
	}

	void Font::Release()
	{
		for (Font* font : Living())
			font->Restart();
		Fonts().clear();
	}

	Glyph& Font::Measure(uint32_t code)
	{
		const auto [it, fresh] = Glyphs.try_emplace(code);
		if (fresh)
		{
			int advance = 0;
			int bearing = 0;

			it->second.Index = stbtt_FindGlyphIndex(&File->Info, static_cast<int>(code));
			stbtt_GetGlyphHMetrics(&File->Info, it->second.Index, &advance, &bearing);
			it->second.Advance = std::round(static_cast<float>(advance) * Scale);
		}
		return it->second;
	}

	vec2 Font::GetTextSize(const std::string& text)
	{
		if (text.empty())
			return vec2(0.0f);

		vec2 size(0.0f, static_cast<float>(Spec.Height));
		float x = 0.0f;

		ForEachLetter(text,
			[&](uint32_t code)
			{
				if (code == '\n')
				{
					size.y += static_cast<float>(Spec.Height);
					x = 0.0f;
					return;
				}
				x += Measure(code).Advance;
				size.x = std::max(size.x, x);
			});
		return size;
	}

	Ref<RHI::Texture> Font::Layout(const std::string& text, std::vector<GlyphQuad>& quads)
	{
		quads.clear();
		const auto draw = [&]
		{
			bool complete = true;
			ForEachLetter(text,
				[&](uint32_t code)
				{
					if (code != '\n')
						complete &= Draw(Measure(code));
				});
			return complete;
		};
		// Full: only what this text needs is kept. What was laid out before holds on to the old picture.
		if (!draw())
		{
			Restart();
			draw();
		}
		Upload();
		if (!Atlas)
			return nullptr;

		vec2 at(0.0f);
		ForEachLetter(text,
			[&](uint32_t code)
			{
				if (code == '\n')
				{
					at = vec2(0.0f, at.y + static_cast<float>(Spec.Height));
					return;
				}
				const Glyph& glyph = Measure(code);
				if (glyph.Drawn && glyph.Size.x && glyph.Size.y)
					quads.push_back({ at + vec2(glyph.Offset), vec2(glyph.Size), vec2(glyph.At) / vec2(AtlasSize),
						vec2(glyph.At + glyph.Size) / vec2(AtlasSize) });
				at.x += glyph.Advance;
			});
		return Atlas;
	}

	bool Font::Draw(Glyph& glyph)
	{
		if (glyph.Drawn)
			return true;

		int left = 0;
		int top = 0;
		int right = 0;
		int bottom = 0;

		stbtt_GetGlyphBitmapBox(&File->Info, glyph.Index, Scale, Scale, &left, &top, &right, &bottom);
		const glm::ivec2 size(right - left, bottom - top);
		if (size.x <= 0 || size.y <= 0)
			return glyph.Drawn = true;
		if (!Reserve(size))
			return false;

		std::vector<uint8_t> cover(static_cast<size_t>(size.x) * size.y);
		stbtt_MakeGlyphBitmap(&File->Info, cover.data(), size.x, size.y, size.x, Scale, Scale, glyph.Index);
		for (int y = 0; y < size.y; y++)
		{
			uint32_t* row = &Pixels[static_cast<size_t>(Pen.y + y) * AtlasSize.x + Pen.x];
			for (int x = 0; x < size.x; x++)
				row[x] = 0x00FFFFFFu | static_cast<uint32_t>(cover[static_cast<size_t>(y) * size.x + x]) << 24;
		}
		glyph.At = Pen;
		glyph.Size = size;
		glyph.Offset = glm::ivec2(left, Baseline + top);
		glyph.Drawn = true;
		DirtyFrom = std::min(DirtyFrom, Pen.y);
		DirtyTo = std::max(DirtyTo, Pen.y + size.y);
		Pen.x += size.x + 1;
		RowHeight = std::max(RowHeight, size.y + 1);
		return true;
	}

	bool Font::Reserve(const glm::ivec2& size)
	{
		const RHI::Device* device = Draw2D::Device();
		if (!device)
			return false;

		const auto largest = static_cast<int>(std::min(device->Caps.MaxTextureSize, 4096u));
		if (!AtlasSize.x)
			AtlasSize.x = std::clamp(static_cast<int>(std::bit_ceil(static_cast<uint32_t>(Spec.Height) * 8)), 256,
				std::min(largest, 2048));
		if (Pen.x + size.x > AtlasSize.x)
		{
			Pen = glm::ivec2(0, Pen.y + RowHeight);
			RowHeight = 0;
		}
		const int bottom = Pen.y + size.y;
		if (size.x > AtlasSize.x || bottom > largest)
			return false;
		if (bottom > AtlasSize.y)
		{
			AtlasSize.y =
				std::min(static_cast<int>(std::bit_ceil(static_cast<uint32_t>(std::max(bottom, 64)))), largest);
			Pixels.resize(static_cast<size_t>(AtlasSize.x) * AtlasSize.y, 0x00FFFFFFu);
			Atlas = nullptr;
		}
		return true;
	}

	void Font::Restart()
	{
		Glyphs.clear();
		Pixels.clear();
		Atlas = nullptr;
		AtlasSize = Pen = glm::ivec2(0);
		RowHeight = DirtyFrom = DirtyTo = 0;
	}

	void Font::Upload()
	{
		RHI::Device* device = Draw2D::Device();
		if (!device || Pixels.empty())
			return;

		const uint32_t pitch = static_cast<uint32_t>(AtlasSize.x) * 4;
		if (!Atlas)
		{
			const RHI::TextureData data = { Pixels.data(), pitch, static_cast<uint32_t>(Pixels.size() * 4) };
			Atlas = device->CreateTexture({ .Name = std::format("{} {}", Spec.ID, Spec.Height),
											  .Width = static_cast<uint32_t>(AtlasSize.x),
											  .Height = static_cast<uint32_t>(AtlasSize.y) },
				{ &data, 1 });
		}
		else if (DirtyTo > DirtyFrom)
		{
			const RHI::Rect rows = { 0, DirtyFrom, AtlasSize.x, DirtyTo - DirtyFrom };
			const RHI::TextureData data = { &Pixels[static_cast<size_t>(DirtyFrom) * AtlasSize.x], pitch,
				pitch * static_cast<uint32_t>(rows.Height) };
			device->UpdateTexture(*Atlas, 0, 0, data, &rows);
		}
		DirtyFrom = AtlasSize.y;
		DirtyTo = 0;
	}
}
