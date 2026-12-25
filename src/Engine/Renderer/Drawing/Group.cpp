#include "Group.hpp"
#include "Draw2D.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

namespace IzEngine
{
	Group::Group() : Group(Flow::Free) { }

	Group::Group(IzEngine::Flow flow, float gap, const Edges& padding)
		: Element2D(vec2(0.0f), vec2(0.0f), vec4(0.0f)), Flow(flow), Gap(gap), Padding(padding)
	{
		SetSizing(Sizing::Fit, Sizing::Fit);
	}

	void Group::Add(Element2D& child)
	{
		for (const Element2D* above = this; above; above = above->Tree.Parent)
		{
			if (above == &child)
				return;
		}
		if (child.Tree.Parent)
			std::erase(child.Tree.Parent->Tree.Children, &child);

		child.Tree.Parent = this;
		Tree.Children.push_back(&child);
	}

	void Group::Remove(Element2D& child)
	{
		if (child.Tree.Parent != this)
			return;

		child.Tree.Parent = nullptr;
		std::erase(Tree.Children, &child);
	}

	void Group::Clear()
	{
		for (Element2D* child : Tree.Children)
			child->Tree.Parent = nullptr;
		Tree.Children.clear();
	}

	const std::vector<Element2D*>& Group::Children() const
	{
		return Tree.Children;
	}

	std::vector<Element2D*> Group::Shown() const
	{
		std::vector<Element2D*> shown;
		std::ranges::copy_if(Tree.Children, std::back_inserter(shown), &Element2D::Visible);
		return shown;
	}

	int Group::Across(size_t count) const
	{
		if (Flow == Flow::Row)
			return std::max(static_cast<int>(count), 1);
		return Flow == Flow::Grid ? std::max(Columns, 1) : 1;
	}

	static void Line(Tracks& tracks, float start, float gap)
	{
		tracks.Starts.clear();
		for (const float length : tracks.Lengths)
		{
			tracks.Starts.push_back(start);
			start += length + gap;
		}
		tracks.Total = std::accumulate(tracks.Lengths.begin(), tracks.Lengths.end(), 0.0f)
			+ gap * static_cast<float>(std::max<size_t>(tracks.Lengths.size(), 1) - 1);
	}

	// A child that fills needs nothing. Heights follow from the widths, which must be settled by then.
	Tracks Group::Measure(int axis, const std::vector<Element2D*>& shown, const vec2& room,
		const std::vector<float>& widths) const
	{
		const int across = Across(shown.size());
		const int count = axis == 0 ? across : (static_cast<int>(shown.size()) + across - 1) / across;
		Tracks tracks = { .Lengths = std::vector<float>(count, 0.0f) };

		for (int i = 0; i < static_cast<int>(shown.size()); i++)
		{
			Element2D& child = *shown[i];
			const float margin = child.Margin.Total()[axis];
			vec2 cell = room;

			if (axis == 1)
				cell.x = widths[i % across];

			const bool fills = (axis == 0 ? child.Width : child.Height) == Sizing::Fill;
			const float length = fills ? child.Length(axis, 0.0f, 0.0f, 0.0f)
									   : child.Extent({ vec2(0.0f), cell }, room)[axis];
			float& track = tracks.Lengths[axis == 0 ? i % across : i / across];
			track = std::max(track, length + margin);
		}
		Line(tracks, 0.0f, Gap[axis]);
		return tracks;
	}

	// What is left goes to the only cell, else to those with a child that fills, else Align moves the cells.
	void Group::Spread(int axis, const std::vector<Element2D*>& shown, float room, Tracks& tracks) const
	{
		const float left = room - tracks.Total;
		if (Flow == (axis == 0 ? Flow::Column : Flow::Row))
		{
			tracks.Lengths.assign(1, room);
			Line(tracks, 0.0f, 0.0f);
			return;
		}
		const int across = Across(shown.size());
		std::vector<bool> fills(tracks.Lengths.size());

		for (int i = 0; i < static_cast<int>(shown.size()); i++)
		{
			if ((axis == 0 ? shown[i]->Width : shown[i]->Height) == Sizing::Fill)
				fills[axis == 0 ? i % across : i / across] = true;
		}
		const auto count = static_cast<float>(std::ranges::count(fills, true));
		for (size_t i = 0; i < fills.size(); i++)
		{
			if (fills[i])
				tracks.Lengths[i] += std::max(left, 0.0f) / count;
		}
		Line(tracks, count > 0.0f ? 0.0f : left * Align[axis], Gap[axis]);
	}

	vec2 Group::Measure(const vec2& room)
	{
		const std::vector<Element2D*> shown = Shown();
		const vec2 inner = glm::max(room - Padding.Total(), vec2(0.0f));
		vec2 size(0.0f);

		if (Flow == Flow::Free)
		{
			for (Element2D* child : shown)
				size = glm::max(size,
					child->Extent({ vec2(0.0f), inner }, inner) + child->Margin.Total() + glm::abs(child->Position));
		}
		else if (!shown.empty())
		{
			Tracks columns = Measure(0, shown, inner, {});
			size.x = columns.Total;
			Spread(0, shown, Width == Sizing::Fit ? columns.Total : inner.x, columns);
			size.y = Measure(1, shown, inner, columns.Lengths).Total;
		}
		return size + Padding.Total();
	}

	void Group::Arrange(const Rect2D& area, const vec2& room)
	{
		Element2D::Arrange(area, room);
		const std::vector<Element2D*> shown = Shown();
		const Rect2D inner = { Bounds.Position + Padding.Start(), glm::max(Bounds.Size - Padding.Total(), vec2(0.0f)) };

		if (Flow == Flow::Free)
		{
			for (Element2D* child : shown)
				child->Arrange(inner, inner.Size);
			return;
		}
		if (shown.empty())
			return;

		Tracks columns = Measure(0, shown, inner.Size, {});
		Spread(0, shown, inner.Size.x, columns);
		Tracks rows = Measure(1, shown, inner.Size, columns.Lengths);
		Spread(1, shown, inner.Size.y, rows);
		const int across = Across(shown.size());
		for (int i = 0; i < static_cast<int>(shown.size()); i++)
		{
			const int column = i % across;
			const int row = i / across;
			shown[i]->Arrange({ inner.Position + vec2(columns.Starts[column], rows.Starts[row]),
								  { columns.Lengths[column], rows.Lengths[row] } },
				inner.Size);
		}
	}

	void Group::Draw()
	{
		if (Color.w > 0.0f)
			Draw2D::DrawQuad(vec3(RenderPosition, 0.0f), RenderSize, Color);
		if (Clip)
			Draw2D::PushClip({ RenderPosition, RenderSize });

		for (Element2D* child : Tree.Children)
		{
			if (child->Visible)
				child->Draw();
		}
		if (Clip)
			Draw2D::PopClip();
	}

	void Group::Properties()
	{
		ImGui::Property("Gap");
		ImGui::DragFloat2("##gap", &Gap.x);
	}
}
