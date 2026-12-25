#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Renderer/Drawing/Draw2D.hpp"
#include "Engine/Renderer/Drawing/Group.hpp"
#include "Engine/Renderer/Drawing/HUD.hpp"
#include "Engine/Renderer/Drawing/Text.hpp"

using namespace IzEngine;

class Box : public Element2D
{
public:
	vec2 Content;
	int Asked = 0;

	explicit Box(const vec2& size) : Element2D(vec2(0.0f), size, vec4(1.0f)), Content(size) { }

	vec2 Measure(const vec2& room) override
	{
		Asked++;
		return Content;
	}

	void Draw() override { }
};

class LayoutTest : public testing::Test
{
protected:
	void SetUp() override
	{
		Draw2D::Screen = Canvas(vec2(1280, 960));
		Draw2D::Screen.Scale = 0.8f;
	}

	void TearDown() override { Draw2D::Screen = {}; }

	static void ExpectAt(const Element2D& element, float x, float y, float w, float h)
	{
		EXPECT_LT(glm::distance(element.Bounds.Position, vec2(x, y)), 0.01f)
			<< glm::to_string(element.Bounds.Position) << " is not " << x << " " << y;
		EXPECT_LT(glm::distance(element.Bounds.Size, vec2(w, h)), 0.01f)
			<< glm::to_string(element.Bounds.Size) << " is not " << w << " " << h;
	}
};

TEST_F(LayoutTest, ElementsHangOnTheScreen)
{
	Box box({ 100, 40 });
	box.SetAnchor(Anchors::BottomRight);
	box.Position = { -10, -10 };
	box.Render();
	ExpectAt(box, 690, 550, 100, 40);
	EXPECT_LT(glm::distance(box.RenderPosition, vec2(690, 550) * 1.6f), 0.01f);
	EXPECT_LT(glm::distance(box.RenderSize, vec2(100, 40) * 1.6f), 0.01f);

	Draw2D::Screen.SafeArea = 0.1f;
	box.Render();
	ExpectAt(box, 610, 490, 100, 40);
	box.IgnoreSafeArea = true;
	box.Render();
	ExpectAt(box, 690, 550, 100, 40);
	box.Visible = false;
	box.Position = vec2(0.0f);
	box.Render();
	ExpectAt(box, 690, 550, 100, 40);
}

TEST_F(LayoutTest, RowsShareTheirRoom)
{
	Group row(Flow::Row, 10, 5);
	row.SetSizing(Sizing::Percent, Sizing::Fixed);
	row.Size = { 0.5f, 60 };

	Box first({ 100, 20 });
	Box middle({ 0, 0 });
	Box last({ 50, 30 });

	middle.SetSizing(Sizing::Fill, Sizing::Fill);
	last.SetAnchor(Anchors::Left);

	for (Box* box : { &first, &middle, &last })
		row.Add(*box);

	row.Render();
	ExpectAt(row, 0, 0, 400, 60);
	ExpectAt(first, 5, 5, 100, 20);
	ExpectAt(middle, 115, 5, 220, 50);
	ExpectAt(last, 345, 15, 50, 30);

	middle.Visible = false;
	row.Align = Anchors::Center;
	row.Render();
	ExpectAt(first, 120, 5, 100, 20);
	ExpectAt(last, 230, 15, 50, 30);

	first.SetSizing(Sizing::Percent, Sizing::Percent);
	first.Size = { 0.25f, 0.5f };
	row.Align = Anchors::Right;
	row.Render();
	ExpectAt(first, 237.5f, 5, 97.5f, 25);
	ExpectAt(last, 345, 15, 50, 30);
}

TEST_F(LayoutTest, ColumnsFitWhatIsInThem)
{
	Group column(Flow::Column, 4, Edges(10, 6));
	column.SetAnchor(Anchors::Top);
	Box title({ 120, 20 });
	Box rule({ 0, 1 });
	Box line({ 80, 15 });

	title.SetAnchor(Anchors::Top);
	rule.Width = Sizing::Fill;
	line.SetAnchor(Anchors::TopRight);
	line.Margin = Edges(0, 3, 8, 0);

	for (Box* box : { &title, &rule, &line })
		column.Add(*box);

	column.Render();
	ExpectAt(column, 330, 0, 140, 59);
	ExpectAt(title, 340, 6, 120, 20);
	ExpectAt(rule, 340, 30, 120, 1);
	ExpectAt(line, 372, 38, 80, 15);

	title.Size.x = 200;
	column.Render();
	ExpectAt(column, 290, 0, 220, 59);
	ExpectAt(rule, 300, 30, 200, 1);
}

TEST_F(LayoutTest, GridsLineUp)
{
	Group grid(Flow::Grid, 2);
	grid.Columns = 3;
	Box boxes[] = { Box({ 10, 10 }), Box({ 30, 10 }), Box({ 10, 10 }), Box({ 20, 10 }), Box({ 10, 40 }) };
	for (Box& box : boxes)
		grid.Add(box);

	grid.Render();
	ExpectAt(grid, 0, 0, 64, 52);
	ExpectAt(boxes[1], 22, 0, 30, 10);
	ExpectAt(boxes[2], 54, 0, 10, 10);
	ExpectAt(boxes[3], 0, 12, 20, 10);
	ExpectAt(boxes[4], 22, 12, 10, 40);

	grid.SetSizing(Sizing::Fixed, Sizing::Fixed);
	grid.Size = { 104, 60 };
	boxes[1].Width = Sizing::Fill;
	grid.Align = Anchors::Bottom;
	grid.Render();
	ExpectAt(boxes[1], 22, 8, 70, 10);
	ExpectAt(boxes[2], 94, 8, 10, 10);
	grid.Columns = 0;
	grid.Render();
	ExpectAt(boxes[4], 0, 20, 10, 40);
}

TEST_F(LayoutTest, GroupsNest)
{
	Group outer(Flow::Column, 5);
	Group top(Flow::Row, 5);
	Group free;
	Box a({ 30, 10 });
	Box b({ 40, 20 });
	Box c({ 12, 12 });

	outer.SetAnchor(Anchors::BottomLeft);
	outer.Add(top);
	outer.Add(free);
	top.Add(a);
	top.Add(b);
	free.Width = Sizing::Fill;
	free.Add(c);
	c.SetAnchor(Anchors::TopRight);
	outer.Render();
	ExpectAt(outer, 0, 563, 75, 37);
	ExpectAt(b, 35, 563, 40, 20);
	ExpectAt(free, 0, 588, 75, 12);
	ExpectAt(c, 63, 588, 12, 12);
}

TEST_F(LayoutTest, DeepTreesStayCheap)
{
	std::vector<Scope<Group>> groups;
	Box leaf({ 10, 10 });

	leaf.SetSizing(Sizing::Fit, Sizing::Fit);
	for (int i = 0; i < 6; i++)
	{
		groups.push_back(CreateScope<Group>(i % 2 ? Flow::Row : Flow::Column, 1.0f));
		if (i > 0)
			groups[i - 1]->Add(*groups[i]);
	}
	groups.back()->Add(leaf);
	groups.front()->Render();
	ExpectAt(leaf, 0, 0, 10, 10);
	EXPECT_LE(leaf.Asked, 64);
}

TEST_F(LayoutTest, ElementsComeAndGo)
{
	Group group(Flow::Row);
	Box stays({ 10, 10 });

	{
		Box goes({ 20, 10 });
		group.Add(goes);
		group.Add(stays);
		EXPECT_EQ(goes.Parent(), &group);

		const Box copy = goes;
		EXPECT_EQ(copy.Parent(), nullptr);
		EXPECT_EQ(group.Children().size(), 2u);
		group.Render();
		ExpectAt(stays, 20, 0, 10, 10);
	}
	ASSERT_EQ(group.Children().size(), 1u);
	group.Render();
	ExpectAt(stays, 0, 0, 10, 10);

	{
		Group other;
		other.Add(stays);
		EXPECT_TRUE(group.Children().empty());
		EXPECT_EQ(stays.Parent(), &other);
		group.Add(other);
		other.Add(group);
		other.Add(other);
		EXPECT_EQ(group.Parent(), nullptr) << "a group is never inside itself";
		EXPECT_EQ(other.Children().size(), 1u);
	}
	EXPECT_EQ(stays.Parent(), nullptr);
	stays = Box({ 5, 5 });
	group.Add(stays);
	stays = Box({ 6, 6 });
	EXPECT_EQ(stays.Parent(), &group) << "new settings do not move it";
	group.Remove(stays);
	group.Add(stays);
	group.Clear();
	EXPECT_EQ(stays.Parent(), nullptr);
}

TEST_F(LayoutTest, TextWrapsAtItsWidth)
{
	Text text("one two three four", FONT_OPENSANS, 0, 0, 2, vec4(1.0f));
	text.Render();
	const vec2 line = text.Bounds.Size;
	EXPECT_GT(line.x, line.y * 3.0f);

	text.Wrap = true;
	text.Render();
	EXPECT_EQ(text.Bounds.Size, line) << "all of the screen is room enough";
	text.Width = Sizing::Fixed;
	text.Size.x = line.x * 0.6f;
	text.Render();
	EXPECT_NEAR(text.Bounds.Size.y, line.y * 2.0f, 0.01f);
	text.Size.x = 1.0f;
	text.Render();
	EXPECT_NEAR(text.Bounds.Size.y, line.y * 4.0f, 0.01f) << "a word is never broken";

	Group column(Flow::Column);
	column.Width = Sizing::Fixed;
	column.Size.x = line.x * 0.6f;

	Box below({ 10, 10 });
	text.Width = Sizing::Fill;
	column.Add(text);
	column.Add(below);
	column.Render();
	EXPECT_NEAR(below.Bounds.Position.y, line.y * 2.0f, 0.01f) << "what follows makes room";
}

TEST_F(LayoutTest, SavedPlacesOfOldAreLeft)
{
	const nlohmann::json old = { { "Value", "Speed" }, { "Position", { { "x", 4.0f }, { "y", -8.0f } } },
		{ "Color", { { "x", 1.0f }, { "y", 0.5f }, { "z", 0.25f }, { "w", 1.0f } } }, { "HorizontalAlign", 2 },
		{ "AlignY", 2 }, { "FontName", FONT_SPACERANGER }, { "FontSize", 2.0f } };
	Text text("0", FONT_OPENSANS, 7, 9, 1, vec4(1.0f));

	text.SetAnchor(Anchors::Bottom);
	text.Deserialize(old);
	EXPECT_EQ(text.Position, vec2(7, 9));
	EXPECT_EQ(text.Anchor, Anchors::Bottom);
	EXPECT_EQ(text.Color, vec4(1.0f, 0.5f, 0.25f, 1.0f)) << "what is not a place is kept";
	EXPECT_EQ(text.FontName, FONT_SPACERANGER);

	text.Position = { 1, 2 };
	nlohmann::json saved;
	text.Serialize(saved);
	Text again;
	again.Deserialize(saved);
	EXPECT_EQ(again.Position, vec2(1, 2));
	EXPECT_EQ(again.Anchor, Anchors::Bottom);
	EXPECT_EQ(again.Value, "Speed");
}
