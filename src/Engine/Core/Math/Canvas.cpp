#include "Canvas.hpp"

namespace IzEngine
{
	Canvas::Canvas(const vec2& size) : Size(size) { }

	float Canvas::PixelsPerUnit() const
	{
		const vec2 fit = Stretch();
		return std::min(fit.x, fit.y) * Scale;
	}

	// Pixels of a unit each way when 640x480 are stretched over all of the screen, whatever the player's scale.
	vec2 Canvas::Stretch() const
	{
		if (Size.x <= 0.0f || Size.y <= 0.0f)
			return vec2(1.0f);
		return Size / vec2(SCREEN_WIDTH, SCREEN_HEIGHT);
	}

	Rect2D Canvas::Full() const
	{
		return { vec2(0.0f), Size / PixelsPerUnit() };
	}

	Rect2D Canvas::Safe() const
	{
		const Rect2D full = Full();
		const float margin = std::clamp(SafeArea, 0.0f, 0.5f);
		return { full.Size * margin, full.Size * (1.0f - margin * 2.0f) };
	}

	Rect2D Canvas::ToPixels(const Rect2D& rect) const
	{
		const float scale = PixelsPerUnit();
		return { rect.Position * scale, rect.Size * scale };
	}

	Rect2D Canvas::ToUnits(const Rect2D& rect) const
	{
		const float scale = PixelsPerUnit();
		return { rect.Position / scale, rect.Size / scale };
	}
}
