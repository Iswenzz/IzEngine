#pragma once
#include "Element2D.hpp"
#include "Font.hpp"

namespace IzEngine
{
	class API Text : public Element2D
	{
	public:
		std::string Value;
		vec2 Skew = vec2(0.0f);
		bool Wrap = false;
		float Align = 0.0f; // From 0 at the left to 1 at the right.

		std::string FontName;
		float FontRescale = 13.33f; // Units of the layout for a font size of one.
		float FontSize = 1.4f;

		Text();
		Text(const std::string& text, const std::string& font, float x, float y, float size, const vec4& color);

		void SetFont(const std::string& font);
		vec2 Measure(const vec2& room) override;
		void Draw() override;

	private:
		Ref<Font> Font = nullptr;
		int FontHeight = 0;

		int PixelHeight() const;
		std::vector<std::string> Lines(float width);
		void Properties() override;

		SERIALIZE_POLY(Text, Element2D, Value, Skew, FontName, FontSize)
	};
}
