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

	Docking::Reset({ "Other" }, { DockSide::Right });
	draw(4);
	EXPECT_TRUE(Docking::IsCollapsed("Other"));
	EXPECT_EQ(middle->RenderSize, clean);
	Docking::Expand("Other");
	draw(4);
	EXPECT_EQ(middle->RenderSize, docked);
	EXPECT_EQ(right->RenderPosition.x, place);
}

static void ClickAt(const ImVec2& place, const std::function<void()>& draw)
{
	ImGui::GetIO().AddMousePosEvent(place.x, place.y);
	draw();
	for (const bool down : { true, false })
	{
		ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, down);
		draw();
	}
}

// Slow work stands there with a bar and a way to end it, whatever else is told meanwhile.
TEST_F(UITest, KeepsANotificationThatStays)
{
	if (!Start({ .Overlay = false }))
		GTEST_SKIP() << "no graphics device here";

	Notifications::Clear();
	int cancelled = 0;
	int read = 0;
	const uint64_t stays = Notifications::Push({ .Message = "Packaging",
		.Time = -1.0, // It has slid in already.
		.Duration = Notifications::Stays,
		.Buttons = { { "Cancel", [&cancelled] { cancelled++; } } },
		.Progress = 0.5f });
	for (size_t i = 0; i < Notifications::Max * 2; i++)
		Notifications::Push("news");
	EXPECT_EQ(Notifications::List.size(), Notifications::Max);
	ASSERT_TRUE(Notifications::Find(stays));

	std::erase_if(Notifications::List, [stays](const Notification& one) { return one.ID != stays; });
	const uint64_t told = Notifications::Push(
		{ .Message = "Done", .Time = -1.0, .Duration = 60.0f, .Buttons = { { "Read", [&read] { read++; } } } });
	Draw(4);
	const auto press = [](uint64_t id)
	{
		const ImGuiWindow* window = ImGui::FindWindowByName(std::format("##notification{}", id).c_str());
		ASSERT_TRUE(window && window->Active);
		const float font = ImGui::GetFontSize();
		ClickAt(ImVec2(window->Pos.x + font * 1.5f, window->Pos.y + window->Size.y - font), [] { Draw(); });
	};
	press(stays);
	EXPECT_EQ(cancelled, 1);
	EXPECT_TRUE(Notifications::Find(stays));

	press(told);
	EXPECT_EQ(read, 1);
	EXPECT_FALSE(Notifications::Find(told));

	Notifications::Dismiss(stays);
	EXPECT_TRUE(Notifications::List.empty());
}

// One bar at the bottom, below the strips at the sides, with or without windows in it.
TEST_F(UITest, KeepsAFooterInTheBottomStrip)
{
#ifndef IMGUI_HAS_DOCK
	GTEST_SKIP() << "ImGui was built without docking";
#else
	if (!Start({ .Overlay = false, .Docking = true }))
		GTEST_SKIP() << "no graphics device here";

	Sample* middle = UI::Add<Sample>();
	Sample* below = UI::Add<Other>();
	middle->Side = DockSide::Center;
	below->Side = DockSide::Bottom;
	middle->Open = below->Open = true;

	int drawn = 0;
	Docking::Footer = [&drawn] { drawn++; };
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
	EXPECT_EQ(drawn, 4);
	const ImGuiWindow* strip = ImGui::FindWindowByName("##strip5");
	ASSERT_TRUE(strip);
	EXPECT_EQ(strip->Size.x, ImGui::GetMainViewport()->Size.x);
	const float docked = middle->RenderSize.y;

	Docking::Reset({}, { DockSide::Bottom });
	draw(4);
	EXPECT_TRUE(Docking::IsCollapsed("Other"));
	EXPECT_GT(middle->RenderSize.y, docked);
	EXPECT_EQ(strip->Pos.y + strip->Size.y, ImGui::GetMainViewport()->Size.y);

	UI::OpenWindow("Other");
	draw(3);
	const ImGuiWindow* peek = ImGui::FindWindowByName("##peekOther");
	ASSERT_TRUE(peek);
	EXPECT_EQ(peek->Size.x, strip->Size.x);
	EXPECT_EQ(peek->Pos.y + peek->Size.y, strip->Pos.y);
	Docking::Footer = {};
#endif
}

// The window is hidden, so none of this moves the real cursor.
TEST_F(UITest, HearsNothingOfAMouseThatAGameHas)
{
	constexpr int pressed = 0x0201; // WM_LBUTTONDOWN
	constexpr int released = 0x0202;
	ASSERT_TRUE(Start({ .Overlay = false }));
	const ImGuiIO& io = ImGui::GetIO();

	UI::Process(Window::Handle, pressed, 0, 0);
	Draw();
	EXPECT_TRUE(io.MouseDown[0]);

	// What was pressed before is still let go.
	Mouse::Take(vec2(5.0f));
	UI::Process(Window::Handle, released, 0, 0);
	Draw();
	EXPECT_FALSE(io.MouseDown[0]);

	ImGui::GetIO().AddMousePosEvent(20.0f, 20.0f);
	UI::Process(Window::Handle, pressed, 0, 0);
	Draw();
	EXPECT_FALSE(io.MouseDown[0]);
	EXPECT_FALSE(ImGui::IsMousePosValid());

	Mouse::Hold(false);
	EXPECT_FALSE(Mouse::IsTaken());
	UI::Process(Window::Handle, pressed, 0, 0);
	Draw();
	EXPECT_TRUE(io.MouseDown[0]);
	UI::Process(Window::Handle, released, 0, 0);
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
