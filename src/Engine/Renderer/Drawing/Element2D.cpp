#include "Element2D.hpp"
#include "Draw2D.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

namespace IzEngine
{
	// Counts the times a whole tree was laid out.
	static uint64_t Layouts = 0;

	Element2D::Element2D(const vec2& position, const vec2& size, const vec4& color) : Color(color)
	{
		SetRect(position, size);
	}

	Element2D::~Element2D()
	{
		if (Tree.Parent)
			std::erase(Tree.Parent->Tree.Children, this);

		for (Element2D* child : Tree.Children)
			child->Tree.Parent = nullptr;
	}

	Element2D* Element2D::Parent() const
	{
		return Tree.Parent;
	}

	void Element2D::Render()
	{
		if (Tree.Parent || !Visible)
			return;

		const Canvas& canvas = Draw2D::Screen;
		const Rect2D area = IgnoreSafeArea ? canvas.Full() : canvas.Safe();

		Arrange(area, area.Size);
		Drag(area);
		Draw();
	}

	vec2 Element2D::Measure(const vec2& room)
	{
		return Size;
	}

	// Once for each room in one layout: every level above asks several times.
	vec2 Element2D::Content(const vec2& room)
	{
		if (Measured != Layouts)
			Contents.clear();

		Measured = Layouts;

		const auto known = std::ranges::find(Contents, room, &ContentSize::Room);
		if (known != Contents.end())
			return known->Size;

		const vec2 size = Measure(room);
		Contents.push_back({ room, size });
		return size;
	}

	// Height comes last, as it may depend on the width. Percent is of the room, which is more than the area
	// when a group has divided it.
	vec2 Element2D::Extent(const Rect2D& area, const vec2& room)
	{
		const vec2 inner = area.Size - Margin.Total();
		vec2 content(0.0f);

		if (Width == Sizing::Fit)
			content.x = Content(inner).x;

		vec2 size(Length(0, room.x, area.Size.x, content.x), 0.0f);
		if (Height == Sizing::Fit)
			content.y = Content({ size.x, inner.y }).y;

		size.y = Length(1, room.y, area.Size.y, content.y);
		return size;
	}

	void Element2D::Arrange(const Rect2D& area, const vec2& room)
	{
		if (!Tree.Parent)
			Layouts++;

		Bounds = Place(area, Extent(area, room));
		const Rect2D pixels = Draw2D::Screen.ToPixels(Bounds);
		RenderPosition = pixels.Position;
		RenderSize = pixels.Size;
	}

	void Element2D::Serialize(nlohmann::json& json) const
	{
		ISerializable::To(json["Layout"], static_cast<const Placement&>(*this));
		ISerializable::To(json["Color"], Color);
	}

	void Element2D::Deserialize(const nlohmann::json& json)
	{
		if (json.contains("Layout"))
			ISerializable::From(json["Layout"], static_cast<Placement&>(*this));
		if (json.contains("Color"))
			ISerializable::From(json["Color"], Color);
	}

	void Element2D::Menu(const std::string& label, bool open)
	{
		if (!ImGui::BeginSection(label, open))
			return;

		ImGui::PlacementEditor(*this);
		Properties();
		ImGui::Property("Color");
		ImGui::ColorEdit4("##color", &Color.x, ImGuiColorEditFlags_Float);
		ImGui::EndSection();
	}

	void Element2D::Properties() { }

	void Element2D::Drag(const Rect2D& area)
	{
		constexpr float reach = 4.0f;
		vec2 position = RenderPosition;
		vec2 size = RenderSize;

		if (!ImGui::Movable(ID, position, size))
			return;

		Rect2D rect = Draw2D::Screen.ToUnits({ position, size });
		if (size == RenderSize)
			rect = Snap(area, rect, reach);

		Attach(area, rect);
		Arrange(area, area.Size);
	}
}
