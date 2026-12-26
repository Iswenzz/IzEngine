#pragma once
#include "Canvas.hpp"

namespace IzEngine
{
	// Points of an area, from its top left corner at 0 to its bottom right one at 1.
	namespace Anchors
	{
		inline constexpr vec2 TopLeft = { 0.0f, 0.0f };
		inline constexpr vec2 Top = { 0.5f, 0.0f };
		inline constexpr vec2 TopRight = { 1.0f, 0.0f };
		inline constexpr vec2 Left = { 0.0f, 0.5f };
		inline constexpr vec2 Center = { 0.5f, 0.5f };
		inline constexpr vec2 Right = { 1.0f, 0.5f };
		inline constexpr vec2 BottomLeft = { 0.0f, 1.0f };
		inline constexpr vec2 Bottom = { 0.5f, 1.0f };
		inline constexpr vec2 BottomRight = { 1.0f, 1.0f };
	}

	enum class Sizing
	{
		Fixed,	 // Size, in units.
		Percent, // Size, as a part of the area from 0 to 1.
		Fit,	 // As large as what is in it.
		Fill	 // All that others leave.
	};

	struct API Edges
	{
		float Left = 0.0f;
		float Top = 0.0f;
		float Right = 0.0f;
		float Bottom = 0.0f;

		Edges() = default;
		Edges(float all);
		Edges(float across, float down);
		Edges(float left, float top, float right, float bottom);

		vec2 Start() const;
		vec2 Total() const;
	};

	// Its Pivot is put on the area's Anchor, then moved by Position. Lengths are in units of the Canvas.
	// An app that moves its own defaults adds to Version before anything is loaded.
	class API Placement
	{
	public:
		static inline int Version = 1; // Saved with every placement: one of another version is ignored.

		vec2 Position = vec2(0.0f);
		vec2 Size = vec2(0.0f);
		vec2 Anchor = Anchors::TopLeft;
		vec2 Pivot = Anchors::TopLeft;
		Sizing Width = Sizing::Fixed;
		Sizing Height = Sizing::Fixed;
		Edges Margin;
		vec2 MinSize = vec2(0.0f); // None where it is zero.
		vec2 MaxSize = vec2(0.0f);

		void SetAnchor(const vec2& anchor);
		void SetAnchor(const vec2& anchor, const vec2& pivot);
		void SetSizing(Sizing width, Sizing height);
		void SetRect(const vec2& position, const vec2& size);
		void SetRect(float x, float y, float w, float h);

		float Length(int axis, float room, float space, float content) const;
		Rect2D Place(const Rect2D& area, const vec2& size) const;
		void Put(const Rect2D& area, const Rect2D& rect);
		void Attach(const Rect2D& area, const Rect2D& rect);

		static Rect2D Snap(const Rect2D& area, const Rect2D& rect, float reach);

		friend API void to_json(nlohmann::json& json, const Placement& placement);
		friend API void from_json(const nlohmann::json& json, Placement& placement);
	};
}
