#pragma once
#include "Engine/Core/Common.hpp"

#define SCREEN_WIDTH 640
#define SCREEN_HEIGHT 480

namespace IzEngine
{
	struct Rect2D
	{
		vec2 Position = vec2(0.0f);
		vec2 Size = vec2(0.0f);

		bool operator==(const Rect2D&) const = default;
	};

	// 480 units are the height, or 640 the width where that is the tighter fit. A unit is as long across as down.
	class API Canvas
	{
	public:
		// In pixels.
		vec2 Size = vec2(0.0f);
		float Scale = 1.0f;
		// From 0 to 1, kept free along each side.
		float SafeArea = 0.0f;

		Canvas() = default;
		explicit Canvas(const vec2& size);

		float PixelsPerUnit() const;
		vec2 Stretch() const;
		Rect2D Full() const;
		Rect2D Safe() const;

		Rect2D ToPixels(const Rect2D& rect) const;
		Rect2D ToUnits(const Rect2D& rect) const;
	};
}
