#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/Math/Placement.hpp"

using namespace IzEngine;

TEST(Canvas, KeepsShapesOnEveryScreen)
{
	const Canvas wide(vec2(1920, 1080));
	EXPECT_EQ(wide.PixelsPerUnit(), 2.25f);
	EXPECT_EQ(wide.Stretch(), vec2(3.0f, 2.25f));
	EXPECT_LT(glm::distance(wide.Full().Size, vec2(1920, 1080) / 2.25f), 1e-3f);

	const Canvas tall(vec2(640, 1280));
	EXPECT_EQ(tall.PixelsPerUnit(), 1.0f);
	EXPECT_EQ(tall.Full().Size, vec2(640, 1280));

	const Canvas none;
	EXPECT_EQ(none.PixelsPerUnit(), 1.0f);
	EXPECT_EQ(none.Safe(), Rect2D());
}

TEST(Canvas, FollowsThePlayer)
{
	Canvas canvas(vec2(1280, 960));
	canvas.Scale = 2.0f;
	EXPECT_EQ(canvas.PixelsPerUnit(), 4.0f);
	EXPECT_EQ(canvas.Full().Size, vec2(320, 240));
	EXPECT_EQ(canvas.Stretch(), vec2(2.0f)) << "what covers the screen still does";
	canvas.SafeArea = 0.125f;
	EXPECT_EQ(canvas.Safe(), (Rect2D{ { 40, 30 }, { 240, 180 } }));
	EXPECT_EQ(canvas.ToPixels(canvas.Safe()), (Rect2D{ { 160, 120 }, { 960, 720 } }));
	EXPECT_EQ(canvas.ToUnits(canvas.ToPixels(canvas.Safe())), canvas.Safe());
	canvas.SafeArea = 7.0f;
	EXPECT_EQ(canvas.Safe().Size, vec2(0.0f));
}

TEST(Placement, HangsAPointOnAPoint)
{
	const Rect2D area = { { 100, 50 }, { 800, 400 } };
	Placement placement;

	placement.Position = { -10, -20 };
	placement.SetAnchor(Anchors::BottomRight);
	EXPECT_EQ(placement.Place(area, { 40, 30 }), (Rect2D{ { 850, 400 }, { 40, 30 } }));
	placement.SetAnchor(Anchors::Center, Anchors::Top);
	EXPECT_EQ(placement.Place(area, { 40, 30 }), (Rect2D{ { 470, 230 }, { 40, 30 } }));
	placement.Margin = Edges(10, 20, 30, 40);
	placement.Position = vec2(0.0f);
	placement.SetAnchor(Anchors::TopLeft);
	EXPECT_EQ(placement.Place(area, { 40, 30 }).Position, vec2(110, 70));
	placement.SetAnchor(Anchors::BottomRight);
	EXPECT_EQ(placement.Place(area, { 40, 30 }).Position, vec2(830, 380));
}

TEST(Placement, HasFourWaysToBeLong)
{
	Placement placement;
	placement.Size = { 0.5f, 25.0f };
	placement.Margin = Edges(4.0f);
	placement.Width = Sizing::Percent;
	EXPECT_EQ(placement.Length(0, 200.0f, 60.0f, 7.0f), 92.0f);
	placement.Width = Sizing::Fill;
	EXPECT_EQ(placement.Length(0, 200.0f, 60.0f, 7.0f), 52.0f);
	EXPECT_EQ(placement.Length(0, 200.0f, 2.0f, 7.0f), 0.0f) << "never less than nothing";
	placement.Width = Sizing::Fit;
	EXPECT_EQ(placement.Length(0, 200.0f, 60.0f, 7.0f), 7.0f);
	EXPECT_EQ(placement.Length(1, 200.0f, 60.0f, 7.0f), 25.0f);
	placement.MaxSize.y = 20.0f;
	EXPECT_EQ(placement.Length(1, 200.0f, 60.0f, 7.0f), 20.0f);
	placement.MinSize.y = 30.0f;
	EXPECT_EQ(placement.Length(1, 200.0f, 60.0f, 7.0f), 30.0f) << "what it needs comes first";
}

TEST(Placement, FindsItsWayBack)
{
	const Rect2D area = { { 13, 7 }, { 853, 480 } };
	const Rect2D wanted = { { 700, 31 }, { 90, 45 } };

	for (const vec2& anchor : { Anchors::TopLeft, Anchors::Top, Anchors::Right, Anchors::Center, Anchors::BottomLeft })
	{
		for (const Sizing sizing : { Sizing::Fixed, Sizing::Percent })
		{
			Placement placement;
			placement.SetAnchor(anchor, Anchors::BottomRight);
			placement.SetSizing(sizing, sizing);
			placement.Margin = Edges(1, 2, 3, 4);

			const auto place = [&](const Rect2D& in)
			{
				const vec2 size = { placement.Length(0, in.Size.x, in.Size.x, 0.0f),
					placement.Length(1, in.Size.y, in.Size.y, 0.0f) };
				return placement.Place(in, size);
			};
			placement.Put(area, wanted);
			EXPECT_LT(glm::distance(place(area).Position, wanted.Position), 1e-3f);
			EXPECT_LT(glm::distance(place(area).Size, wanted.Size), 1e-3f);

			placement.Attach(area, wanted);
			EXPECT_EQ(placement.Anchor, Anchors::TopRight);
			EXPECT_EQ(placement.Pivot, Anchors::BottomRight) << "which way it grows is not for a drag to change";
			EXPECT_LT(glm::distance(place(area).Position, wanted.Position), 1e-3f);
		}
	}
	Placement placement;
	placement.Attach({}, wanted);
	EXPECT_EQ(placement.Anchor, Anchors::TopLeft);
}

TEST(Placement, SnapsWhereItAlmostIs)
{
	const Rect2D area = { { 10, 10 }, { 200, 100 } };
	EXPECT_EQ(Placement::Snap(area, { { 13, 48 }, { 20, 20 } }, 4.0f), (Rect2D{ { 10, 50 }, { 20, 20 } }));
	EXPECT_EQ(Placement::Snap(area, { { 187, 92 }, { 20, 20 } }, 4.0f), (Rect2D{ { 190, 90 }, { 20, 20 } }));
	EXPECT_EQ(Placement::Snap(area, { { 60, 20 }, { 20, 20 } }, 4.0f), (Rect2D{ { 60, 20 }, { 20, 20 } }));
}

TEST(Placement, IsSavedByVersion)
{
	Placement moved;
	moved.SetRect(1, 2, 0.25f, 4);
	moved.SetAnchor(Anchors::Right, Anchors::Bottom);
	moved.SetSizing(Sizing::Percent, Sizing::Fit);

	const nlohmann::json saved = moved;

	const auto read = [](const nlohmann::json& json)
	{
		Placement placement;
		placement.Position = vec2(9.0f);
		json.get_to(placement);
		return placement;
	};
	const Placement same = read(saved);

	EXPECT_EQ(nlohmann::json(same), saved);
	EXPECT_EQ(same.Width, Sizing::Percent);

	nlohmann::json none = saved;
	none.erase("Version");
	EXPECT_EQ(read(none).Position, vec2(9.0f)) << "saved before there were versions";
	EXPECT_EQ(read(none).Anchor, Anchors::TopLeft);
	EXPECT_EQ(read(nullptr).Position, vec2(9.0f));

	Placement::Version++;
	const vec2 afresh = read(saved).Position;
	Placement::Version--;
	EXPECT_EQ(afresh, vec2(9.0f)) << "the app moved its defaults";

	nlohmann::json odd = saved;
	odd["Width"] = 40;
	EXPECT_EQ(read(odd).Position, vec2(9.0f));
}
