#pragma once
#include "Engine/Core/IO/File.hpp"
#include "Engine/Renderer/Device/Device.hpp"

#define FONT_DEFAULT_HEIGHT 22
#define FONT_OPENSANS "Open Sans"
#define FONT_SPACERANGER "Space Ranger"

namespace IzEngine
{
	// Source is only needed the first time its ID is asked for. Without one it is a font of the engine's own,
	// or one of the system's.
	struct FontSpecification
	{
		std::string ID;
		int Height = FONT_DEFAULT_HEIGHT;
		int Weight = 400;
		bool Italic = false;
		File Source;
	};

	// In pixels from the text's own corner.
	struct GlyphQuad
	{
		vec2 Position;
		vec2 Size;
		vec2 Min;
		vec2 Max;
	};

	struct Glyph
	{
		int Index = 0;
		float Advance = 0.0f;
		bool Drawn = false;
		glm::ivec2 At = glm::ivec2(0);
		glm::ivec2 Size = glm::ivec2(0);
		glm::ivec2 Offset = glm::ivec2(0);
	};

	struct FontFile;

	class API Font
	{
	public:
		FontSpecification Spec;

		Font(const FontSpecification& spec, const Ref<FontFile>& file);
		~Font();

		vec2 GetTextSize(const std::string& text);
		Ref<RHI::Texture> Layout(const std::string& text, std::vector<GlyphQuad>& quads);

		static Ref<Font> Load(const std::string& path, int height = FONT_DEFAULT_HEIGHT);
		static Ref<Font> Create(const FontSpecification& spec);
		static Ref<Font> Default();
		static const std::vector<std::string>& Names();
		static void Release();

	private:
		Ref<FontFile> File;
		float Scale = 1.0f;
		int Baseline = 0;
		std::unordered_map<uint32_t, Glyph> Glyphs;

		Ref<RHI::Texture> Atlas;
		std::vector<uint32_t> Pixels;
		glm::ivec2 AtlasSize = glm::ivec2(0);
		glm::ivec2 Pen = glm::ivec2(0);
		int RowHeight = 0;
		int DirtyFrom = 0;
		int DirtyTo = 0;

		Glyph& Measure(uint32_t code);
		bool Draw(Glyph& glyph);
		bool Reserve(const glm::ivec2& size);
		void Restart();
		void Upload();

		static std::vector<std::string>& List();
		static Ref<FontFile> Find(const FontSpecification& spec);
		static std::vector<std::string> SystemNames();
		static std::vector<uint8_t> SystemFile(const FontSpecification& spec, size_t& start);
	};
}
