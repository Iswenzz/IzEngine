#pragma once
#include "Element2D.hpp"

namespace IzEngine
{
	enum class Flow
	{
		Free,	// Each where its own anchor puts it.
		Row,	// Side by side.
		Column, // Below each other.
		Grid	// In rows of as many as there are Columns.
	};

	struct Tracks
	{
		std::vector<float> Lengths;
		std::vector<float> Starts;
		float Total = 0.0f;
	};

	// Does not own its children. Every flow but Free gives a child a cell, in which its anchor, size and
	// position count as they do on the screen.
	class API Group : public Element2D
	{
	public:
		Flow Flow = Flow::Free;
		int Columns = 2;
		vec2 Gap = vec2(0.0f);
		Edges Padding;
		vec2 Align = Anchors::TopLeft;
		bool Clip = false;

		Group();
		explicit Group(IzEngine::Flow flow, float gap = 0.0f, const Edges& padding = {});

		void Add(Element2D& child);
		void Remove(Element2D& child);
		void Clear();
		const std::vector<Element2D*>& Children() const;

		vec2 Measure(const vec2& room) override;
		void Arrange(const Rect2D& area, const vec2& room) override;
		void Draw() override;

	private:
		std::vector<Element2D*> Shown() const;
		int Across(size_t count) const;
		Tracks Measure(int axis, const std::vector<Element2D*>& shown, const vec2& room,
			const std::vector<float>& widths) const;
		void Spread(int axis, const std::vector<Element2D*>& shown, float room, Tracks& tracks) const;
		void Properties() override;

		SERIALIZE_POLY(Group, Element2D, Gap)
	};
}
