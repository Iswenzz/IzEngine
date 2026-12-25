#include "Placement.hpp"

namespace IzEngine
{
	Edges::Edges(float all) : Edges(all, all, all, all) { }

	Edges::Edges(float across, float down) : Edges(across, down, across, down) { }

	Edges::Edges(float left, float top, float right, float bottom) : Left(left), Top(top), Right(right), Bottom(bottom)
	{
	}

	vec2 Edges::Start() const
	{
		return { Left, Top };
	}

	vec2 Edges::Total() const
	{
		return { Left + Right, Top + Bottom };
	}

	void Placement::SetAnchor(const vec2& anchor)
	{
		SetAnchor(anchor, anchor);
	}

	void Placement::SetAnchor(const vec2& anchor, const vec2& pivot)
	{
		Anchor = anchor;
		Pivot = pivot;
	}

	void Placement::SetSizing(Sizing width, Sizing height)
	{
		Width = width;
		Height = height;
	}

	void Placement::SetRect(const vec2& position, const vec2& size)
	{
		Position = position;
		Size = size;
	}

	void Placement::SetRect(float x, float y, float w, float h)
	{
		SetRect({ x, y }, { w, h });
	}

	// Axis 0 is the width, 1 the height. Percent is of the room, Fill takes what others left of it.
	float Placement::Length(int axis, float room, float space, float content) const
	{
		const float margin = Margin.Total()[axis];
		float length = Size[axis];

		switch (axis == 0 ? Width : Height)
		{
		case Sizing::Fixed:
			break;
		case Sizing::Percent:
			length = room * Size[axis] - margin;
			break;
		case Sizing::Fit:
			length = content;
			break;
		case Sizing::Fill:
			length = space - margin;
			break;
		}
		if (MaxSize[axis] > 0.0f)
			length = std::min(length, MaxSize[axis]);
		return std::max({ length, MinSize[axis], 0.0f });
	}

	Rect2D Placement::Place(const Rect2D& area, const vec2& size) const
	{
		const vec2 room = area.Size - Margin.Total();
		return { area.Position + Margin.Start() + room * Anchor - size * Pivot + Position, size };
	}

	void Placement::Put(const Rect2D& area, const Rect2D& rect)
	{
		const vec2 room = area.Size - Margin.Total();
		Position = rect.Position - area.Position - Margin.Start() - room * Anchor + rect.Size * Pivot;
		for (const int axis : { 0, 1 })
		{
			const Sizing sizing = axis == 0 ? Width : Height;
			if (sizing == Sizing::Fixed)
				Size[axis] = rect.Size[axis];
			else if (sizing == Sizing::Percent && area.Size[axis] > 0.0f)
				Size[axis] = (rect.Size[axis] + Margin.Total()[axis]) / area.Size[axis];
		}
	}

	// Put, from the nearest corner, edge or middle of the area: there it stays when the area changes its shape.
	void Placement::Attach(const Rect2D& area, const Rect2D& rect)
	{
		const vec2 middle = rect.Position + rect.Size * 0.5f - area.Position;
		for (const int axis : { 0, 1 })
		{
			const float part = area.Size[axis] > 0.0f ? middle[axis] / area.Size[axis] : 0.0f;
			Anchor[axis] = part < 1.0f / 3.0f ? 0.0f : part > 2.0f / 3.0f ? 1.0f : 0.5f;
		}
		Put(area, rect);
	}

	Rect2D Placement::Snap(const Rect2D& area, const Rect2D& rect, float reach)
	{
		Rect2D snapped = rect;
		for (const int axis : { 0, 1 })
		{
			float nearest = reach;
			for (const float point : { 0.0f, 0.5f, 1.0f })
			{
				const float at = area.Position[axis] + (area.Size[axis] - rect.Size[axis]) * point;
				const float distance = std::abs(at - rect.Position[axis]);

				if (distance >= nearest)
					continue;

				nearest = distance;
				snapped.Position[axis] = at;
			}
		}
		return snapped;
	}

	void to_json(nlohmann::json& json, const Placement& placement)
	{
		json = { { "Version", Placement::Version }, { "Position", placement.Position }, { "Size", placement.Size },
			{ "Anchor", placement.Anchor }, { "Pivot", placement.Pivot }, { "Width", placement.Width },
			{ "Height", placement.Height } };
	}

	void from_json(const nlohmann::json& json, Placement& placement)
	{
		if (!json.is_object() || json.value("Version", 0) != Placement::Version)
			return;

		Placement read = placement;
		json.at("Position").get_to(read.Position);
		json.at("Size").get_to(read.Size);
		json.at("Anchor").get_to(read.Anchor);
		json.at("Pivot").get_to(read.Pivot);
		json.at("Width").get_to(read.Width);
		json.at("Height").get_to(read.Height);

		const auto known = [](Sizing sizing) { return sizing >= Sizing::Fixed && sizing <= Sizing::Fill; };
		if (known(read.Width) && known(read.Height))
			placement = read;
	}
}
