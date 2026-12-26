#include "Text.hpp"
#include "Draw2D.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

namespace IzEngine
{
	Text::Text()
	{
		SetSizing(Sizing::Fit, Sizing::Fit);
	}

	Text::Text(const std::string& text, const std::string& font, float x, float y, float size, const vec4& color)
		: Element2D({ x, y }, vec2(0.0f), color), Value(text), FontName(font), FontSize(size)
	{
		SetSizing(Sizing::Fit, Sizing::Fit);
	}

	int Text::PixelHeight() const
	{
		return static_cast<int>(std::floor(Draw2D::Screen.PixelsPerUnit() * FontSize * FontRescale));
	}

	void Text::SetFont(const std::string& font)
	{
		FontHeight = PixelHeight();
		FontName = font;
		Font = Font::Create({ .ID = font, .Height = FontHeight });
	}

	// The width is in pixels.
	std::vector<std::string> Text::Lines(float width)
	{
		std::vector<std::string> lines;
		for (const auto part : std::views::split(Value, '\n'))
		{
			std::string rest(part.begin(), part.end());
			size_t end = 0;

			while (Wrap && (end = rest.find(' ', end)) != std::string::npos)
			{
				const size_t next = std::min(rest.find(' ', end + 1), rest.size());
				if (end > 0 && Draw2D::GetTextSize(rest.substr(0, next), Font).x > width)
				{
					lines.push_back(rest.substr(0, end));
					rest.erase(0, end + 1);
					end = 0;
				}
				else
					end++;
			}
			lines.push_back(std::move(rest));
		}
		return lines;
	}

	vec2 Text::Measure(const vec2& room)
	{
		if (!Font || FontHeight != PixelHeight())
			SetFont(FontName);

		const float scale = Draw2D::Screen.PixelsPerUnit();
		if (!Wrap)
			return Draw2D::GetTextSize(Value, Font) / scale;

		vec2 size(0.0f);

		// Half a pixel of grace, for what was rounded on the way to units and back.
		for (const std::string& line : Lines(room.x * scale + 0.5f))
			size = { std::max(size.x, Draw2D::GetTextSize(line, Font).x), size.y + static_cast<float>(FontHeight) };
		return size / scale;
	}

	void Text::Draw()
	{
		if (!Font || FontHeight != PixelHeight())
			SetFont(FontName);
		if (!Wrap && Align == 0.0f)
		{
			Draw2D::DrawText(Value, Font, vec3(RenderPosition, 0.0f), Color, Skew);
			return;
		}
		vec2 at = RenderPosition;
		for (const std::string& line : Lines(RenderSize.x + 0.5f))
		{
			const float left = RenderSize.x - Draw2D::GetTextSize(line, Font).x;
			Draw2D::DrawText(line, Font, vec3(at.x + left * Align, at.y, 0.0f), Color, Skew);
			at.y += static_cast<float>(FontHeight);
		}
	}

	void Text::Properties()
	{
		ImGui::Property("Skew");
		ImGui::DragFloat2("##skew", &Skew.x, 0.01f, -0.5f, 0.5f);
		ImGui::Property("Font Size");
		ImGui::InputFloat("##fontsize", &FontSize, 0.1f);

		const std::vector<std::string>& fonts = Font::Names();
		int index = static_cast<int>(std::distance(fonts.begin(), std::ranges::find(fonts, FontName)));

		ImGui::Property("Font");
		if (ImGui::Combo("##font", &index, fonts))
			SetFont(fonts[index]);
	}
}
