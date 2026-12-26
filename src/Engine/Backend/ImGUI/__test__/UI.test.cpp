#include "Engine/Common.hpp"

#include "Engine/Core/Tests/Base.hpp"

using namespace IzEngine;

class Sample : public Frame
{
public:
	int Drawn = 0;
	std::function<void()> Inside;

	Sample(const std::string& name = "Sample") : Frame(name)
	{
		SetRect(10, 10, 100, 50);
	}

	void OnRender() override
	{
		Drawn++;
		if (Begin() && Inside)
			Inside();
		End();
	}
};

class Other : public Sample
{
public:
	Other() : Sample("Other") { }
};

class UITest : public testing::Test
{
protected:
	void SetUp() override
	{
		UI::Serialized = {};
		ASSERT_TRUE(Window::Initialize({ .Title = "UI", .Width = 640, .Height = 360, .Hidden = true }));
	}

	void TearDown() override
	{
		Stop();
		Window::Shutdown();
		UI::Serialized = {};
	}

	static bool Start(UIDesc desc)
	{
		desc.Persist = false;
		return Renderer::Initialize({}, desc);
	}

	static void Stop()
	{
		OnEvent = nullptr;
		if (Renderer::Active)
			Renderer::Shutdown();
	}

	static void Draw(int frames = 1)
	{
		OnEvent = [](Event& event) { UI::Dispatch(event); };
		for (int i = 0; i < frames; i++)
			Renderer::Frame();
		OnEvent = nullptr;
	}
};

TEST_F(UITest, DrawsWindowsThatAreOpen)
{
	if (!Start({}))
		GTEST_SKIP() << "no graphics device here";

	Sample* sample = UI::Add<Sample>();
	EXPECT_EQ(UI::GetWindow("Sample"), sample);

	UI::OpenMenu();
	Draw();
	EXPECT_EQ(sample->Drawn, 0);

	UI::OpenWindow("Sample");
	Draw();
	EXPECT_EQ(sample->Drawn, 1);
	EXPECT_GT(sample->RenderSize.x, 0.0f);
}

TEST_F(UITest, WindowsComeBackAsTheyWereLeft)
{
	if (!Start({}))
		GTEST_SKIP() << "no graphics device here";

	Sample* sample = UI::Add<Sample>();
	sample->Open = true;
	sample->SetRect(50, 60, 200, 120);
	Stop();
	EXPECT_FALSE(UI::GetWindow("Sample"));

	ASSERT_TRUE(Start({}));
	sample = UI::Add<Sample>();
	EXPECT_TRUE(sample->Open);
	EXPECT_EQ(sample->Position, vec2(50, 60));
	EXPECT_EQ(sample->Size, vec2(200, 120));
}

TEST_F(UITest, ALayoutItCannotReadIsGivenUp)
{
	if (!Start({}))
		GTEST_SKIP() << "no graphics device here";

	UI::Serialized["Sample"] = { { "Open", "a text" } };
	const Sample* sample = UI::Add<Sample>();
	EXPECT_FALSE(sample->Open);
	EXPECT_EQ(sample->Size, vec2(100, 50));
}

TEST_F(UITest, WindowsLeaveWithTheirPlugin)
{
	if (!Start({}))
		GTEST_SKIP() << "no graphics device here";

	Sample* sample = UI::Add<Sample>();
	Sample* other = UI::Add<Other>("Plugin");
	sample->Open = other->Open = true;

	// In the middle of a frame, before its own turn.
	sample->Inside = [] { Registry::RemovePlugin("Plugin"); };
	UI::OpenMenu();
	Draw(2);
	EXPECT_EQ(sample->Drawn, 2);
	EXPECT_FALSE(UI::GetWindow("Other"));
}

TEST_F(UITest, DocksWindowsThatHaveASide)
{
#ifndef IMGUI_HAS_DOCK
	GTEST_SKIP() << "ImGui was built without docking";
#endif
	if (!Start({ .Overlay = false, .Docking = true }))
		GTEST_SKIP() << "no graphics device here";

	Sample* left = UI::Add<Sample>();
	Sample* right = UI::Add<Other>();
	left->Side = DockSide::Left;
	right->Side = DockSide::Right;
	left->Open = right->Open = true;

	OnEvent = [](Event& event)
	{
		Docking::Space();
		UI::Dispatch(event);
	};
	Docking::Reset();
	for (int i = 0; i < 4; i++)
		Renderer::Frame();

	EXPECT_EQ(left->RenderPosition.x, 0.0f);
	EXPECT_NEAR(right->RenderPosition.x + right->RenderSize.x, 640.0f, 1.0f);
	EXPECT_LE(left->RenderPosition.x + left->RenderSize.x, right->RenderPosition.x);

	// Without a side its placement counts, whatever the others do.
	right->Side = DockSide::None;
	left->Fullscreen = true;
	for (int i = 0; i < 2; i++)
		Renderer::Frame();
	EXPECT_EQ(left->RenderSize, vec2(640, 360));
	EXPECT_LT(right->RenderSize.x, 640.0f);
}

TEST_F(UITest, CollapsesAWindowToTheEdge)
{
#ifndef IMGUI_HAS_DOCK
	GTEST_SKIP() << "ImGui was built without docking";
#endif
	if (!Start({ .Overlay = false, .Docking = true }))
		GTEST_SKIP() << "no graphics device here";

	Sample* middle = UI::Add<Sample>();
	Sample* right = UI::Add<Other>();
	middle->Side = DockSide::Center;
	right->Side = DockSide::Right;
	middle->Open = right->Open = true;

	const auto draw = [](int frames)
	{
		OnEvent = [](Event& event)
		{
			Docking::Space();
			UI::Dispatch(event);
		};
		for (int i = 0; i < frames; i++)
			Renderer::Frame();
	};
	Docking::Reset();
	draw(4);
	const vec2 docked = middle->RenderSize;
	const float place = right->RenderPosition.x;

	Docking::Collapse("Other");
	draw(4);
	const int drawn = right->Drawn;
	draw(2);
	EXPECT_EQ(right->Drawn, drawn) << "it is only a name in the strip";
	EXPECT_GT(middle->RenderSize.x, docked.x + 50.0f);
	EXPECT_LT(middle->RenderSize.x, 640.0f) << "the strip needs its room";
	const vec2 clean = middle->RenderSize;
	const std::string layout = Docking::Save();

	// Slid out it lies over the others, until one of them is clicked.
	UI::OpenWindow("Other");
	draw(3);
	EXPECT_TRUE(Docking::IsPeeked("Other"));
	EXPECT_GT(right->Drawn, drawn);
	EXPECT_EQ(middle->RenderSize, clean);
	ImGui::SetWindowFocus(middle->Label().c_str());
	draw(2);
	EXPECT_FALSE(Docking::IsPeeked("Other"));

	Docking::Expand("Other");
	draw(4);
	EXPECT_EQ(middle->RenderSize, docked);
	EXPECT_EQ(right->RenderPosition.x, place);

	Docking::Load(layout);
	draw(4);
	EXPECT_TRUE(Docking::IsCollapsed("Other"));
	EXPECT_EQ(middle->RenderSize, clean);

	Docking::Reset();
	draw(4);
	EXPECT_FALSE(Docking::IsCollapsed("Other"));
	EXPECT_EQ(middle->RenderSize, docked);
}

TEST_F(UITest, EachPresetHasItsLook)
{
	if (!Start({ .Overlay = false }))
		GTEST_SKIP() << "no graphics device here";

	EXPECT_EQ(Theme::Accent(), IM_COL32(0, 112, 224, 255));
	EXPECT_TRUE(UI::Open) << "the interface is the program";
	EXPECT_NE(Theme::Regular, Theme::Mono);
	Stop();

	ASSERT_TRUE(Start({}));
	EXPECT_NE(Theme::Accent(), IM_COL32(0, 112, 224, 255));
	EXPECT_FALSE(UI::Open);
	EXPECT_TRUE(UI::GetWindow("Themes"));
}
