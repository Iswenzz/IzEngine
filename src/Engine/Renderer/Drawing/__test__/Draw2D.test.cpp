#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/IO/VFS.hpp"
#include "Engine/Renderer/Drawing/Draw2D.hpp"
#include "Engine/Renderer/Drawing/Group.hpp"
#include "Engine/Renderer/Drawing/HUD.hpp"
#include "Engine/Renderer/Drawing/Text.hpp"

using namespace IzEngine;

constexpr int Side = 128;
constexpr vec4 Red = { 1.0f, 0.0f, 0.0f, 1.0f };
constexpr vec4 Green = { 0.0f, 1.0f, 0.0f, 1.0f };
constexpr vec4 Blue = { 0.0f, 0.0f, 1.0f, 1.0f };
constexpr vec4 White = { 1.0f, 1.0f, 1.0f, 1.0f };

struct Color4
{
	int R = 0;
	int G = 0;
	int B = 0;
	int A = 0;

	bool operator==(const Color4&) const = default;
};

static std::ostream& operator<<(std::ostream& out, const Color4& color)
{
	return out << color.R << " " << color.G << " " << color.B << " " << color.A;
}

class Draw2DTest : public testing::TestWithParam<RHI::Api>
{
protected:
	Scope<RHI::Device> Card;
	Ref<RHI::Texture> Target;
	std::vector<uint8_t> Pixels;

	void SetUp() override
	{
		Card = RHI::Device::Create({ .Api = GetParam(), .Software = GetParam() == RHI::Api::DX11, .Debug = true });
		if (!Card)
			GTEST_SKIP() << "no such device here";

		ASSERT_TRUE(Draw2D::Initialize(*Card));
		Target = Card->CreateTexture({ .Name = "Picture",
			.Width = Side,
			.Height = Side,
			.Use = RHI::TextureUse_Target | RHI::TextureUse_Sampled });
		ASSERT_TRUE(Target);
		ASSERT_TRUE(VFS::GetFile("Fonts/OpenSans-Regular.ttf").IsValid());
	}

	void TearDown() override
	{
		if (!Card)
			return;

		Draw2D::Shutdown();
		std::string complaints;
		for (const std::string& message : Card->Messages())
			complaints += message + "\n";
		EXPECT_EQ(complaints, "");
	}

	void Picture(const std::function<void()>& draw)
	{
		Card->BeginFrame();
		const RHI::TargetView target = { Target.get() };
		Card->SetTargets({ &target, 1 });
		Card->ClearColor(0, vec4(0.0f, 0.0f, 0.0f, 1.0f));
		Draw2D::Begin(vec2(Side));
		draw();
		Draw2D::End();

		const Ref<RHI::Readback> back = Card->Read(*Target);
		Card->EndFrame();
		ASSERT_TRUE(back && back->Read(Pixels, true));
	}

	Color4 At(int x, int y) const
	{
		const uint8_t* pixel = &Pixels[(static_cast<size_t>(y) * Side + x) * 4];
		return { pixel[0], pixel[1], pixel[2], pixel[3] };
	}

	glm::ivec4 Drawn() const
	{
		glm::ivec4 box(Side, Side, 0, 0);
		for (int y = 0; y < Side; y++)
		{
			for (int x = 0; x < Side; x++)
			{
				if (At(x, y) != Color4{ 0, 0, 0, 255 })
					box = glm::ivec4(std::min(box.x, x), std::min(box.y, y), std::max(box.z, x + 1),
						std::max(box.w, y + 1));
			}
		}
		return box;
	}

	Ref<RHI::Texture> Quarters() const
	{
		const uint32_t colors[] = { 0xFF0000FF, 0xFF00FF00, 0xFFFF0000, 0xFFFFFFFF };
		const RHI::TextureData data = { colors, 8, 16 };
		return Card->CreateTexture({ .Name = "Quarters", .Width = 2, .Height = 2 }, { &data, 1 });
	}
};

INSTANTIATE_TEST_SUITE_P(Apis, Draw2DTest, testing::Values(RHI::Api::DX9, RHI::Api::DX11),
	[](const auto& info) { return info.param == RHI::Api::DX9 ? "DX9" : "DX11"; });

TEST_P(Draw2DTest, QuadsCoverTheirPixels)
{
	Picture([] { Draw2D::DrawQuad(vec3(10, 20, 0), vec2(30, 40), Red); });
	EXPECT_EQ(Drawn(), glm::ivec4(10, 20, 40, 60));
	EXPECT_EQ(At(10, 20), (Color4{ 255, 0, 0, 255 }));
	EXPECT_EQ(At(39, 59), (Color4{ 255, 0, 0, 255 }));
}

TEST_P(Draw2DTest, LaterLiesOnTop)
{
	const Ref<RHI::Texture> quarters = Quarters();
	Picture(
		[&]
		{
			Draw2D::DrawQuad(vec3(0, 0, 5), vec2(64), Red);
			Draw2D::DrawQuad(vec3(0, 0, 0), vec2(64), quarters, White);
			Draw2D::DrawLine(vec3(0, 32.5f, 0), vec3(64, 32.5f, 0), Red);
			Draw2D::DrawQuad(vec3(32, 32, -5), vec2(64), Blue);
		});
	EXPECT_EQ(At(8, 8), (Color4{ 255, 0, 0, 255 }));
	EXPECT_EQ(At(56, 8), (Color4{ 0, 255, 0, 255 }));
	EXPECT_EQ(At(8, 56), (Color4{ 0, 0, 255, 255 }));
	EXPECT_EQ(At(16, 32), (Color4{ 255, 0, 0, 255 })) << "the line is over the picture";
	EXPECT_EQ(At(48, 32), (Color4{ 0, 0, 255, 255 })) << "and under the last quad";
}

TEST_P(Draw2DTest, BlendsByAlphaAndKeepsThePictureOpaque)
{
	Picture([] { Draw2D::DrawQuad(vec3(0), vec2(Side), vec4(1.0f, 1.0f, 1.0f, 0.5f)); });
	EXPECT_NEAR(At(64, 64).R, 128, 1);
	EXPECT_EQ(At(64, 64).A, 255);
}

TEST_P(Draw2DTest, TurnsQuadsAboutTheirMiddle)
{
	Picture([] { Draw2D::DrawQuad(vec3(44, 54, 0), vec2(40, 20), 90.0f, Green); });
	const glm::ivec4 box = Drawn();
	EXPECT_NEAR(box.x, 54, 1);
	EXPECT_NEAR(box.y, 44, 1);
	EXPECT_NEAR(box.z, 74, 1);
	EXPECT_NEAR(box.w, 84, 1);
}

TEST_P(Draw2DTest, RectsAreHollow)
{
	Picture([] { Draw2D::DrawRect(vec3(10.5f, 10.5f, 0), vec2(40, 30), Green); });
	const glm::ivec4 box = Drawn();
	EXPECT_NEAR(box.x, 10, 1);
	EXPECT_NEAR(box.w, 41, 1);
	EXPECT_EQ(At(30, 25), (Color4{ 0, 0, 0, 255 }));
	EXPECT_EQ(At(30, 10), (Color4{ 0, 255, 0, 255 }));
}

TEST_P(Draw2DTest, ManyShapesTakeFewCalls)
{
	Draw2D::ResetStatistics();
	Picture(
		[]
		{
			for (int i = 0; i < 40000; i++)
				Draw2D::DrawQuad(vec3(i % Side, i / Side % Side, 0), vec2(1), i < 39999 ? Red : Green);
		});
	EXPECT_EQ(Draw2D::GetStatistics().QuadCount, 40000u);
	EXPECT_LE(Draw2D::GetStatistics().DrawCalls, 3u);
	EXPECT_EQ(At(39999 % Side, 39999 / Side % Side), (Color4{ 0, 255, 0, 255 }));
	EXPECT_EQ(Drawn(), glm::ivec4(0, 0, Side, Side));
}

TEST_P(Draw2DTest, TextIsWhereItsSizeSays)
{
	const Ref<Font> font = Font::Default();
	ASSERT_TRUE(font);
	const vec2 size = Draw2D::GetTextSize("Hamburg", font);
	EXPECT_EQ(size.y, 22.0f);
	EXPECT_GT(size.x, 60.0f);
	EXPECT_EQ(Draw2D::GetTextSize("Ham\nburg", font).y, 44.0f);
	Picture([&] { Draw2D::DrawText("Hamburg", font, vec3(10.9f, 20.9f, 0), Red); });

	const glm::ivec4 box = Drawn();
	EXPECT_NEAR(box.x, 12, 2);
	EXPECT_GE(box.y, 20);
	EXPECT_NEAR(static_cast<float>(box.z), 10 + size.x, 2.0f);
	EXPECT_LE(box.w, 20 + 22);
	EXPECT_EQ(At(box.x, (box.y + box.w) / 2).G, 0);
	EXPECT_GT(box.w - box.y, 15);
}

TEST_P(Draw2DTest, SkewSlantsText)
{
	const auto widest = [&](const vec2& skew)
	{
		Picture([&] { Draw2D::DrawText("l", Font::Default(), vec3(10, 100, 0), White, skew); });
		return Drawn();
	};
	const glm::ivec4 straight = widest(vec2(0.0f));
	const glm::ivec4 slanted = widest(vec2(0.25f, 0.0f));

	EXPECT_NEAR(slanted.x - straight.x, 25, 2);
	EXPECT_GT(slanted.z - slanted.x, straight.z - straight.x + 2);
	EXPECT_EQ(slanted.y, straight.y);
}

TEST_P(Draw2DTest, FontsGrowAsLettersComeIn)
{
	const Ref<Font> font = Font::Create({ .ID = FONT_OPENSANS, .Height = 40 });
	ASSERT_TRUE(font);
	Picture([&] { Draw2D::DrawText("Ag", font, vec3(5, 5, 0), White); });

	const std::vector<uint8_t> first = Pixels;
	for (char letter = '!'; letter < '\x7F'; letter++)
		Picture([&] { Draw2D::DrawText(std::string(1, letter), font, vec3(5, 5, 0), White); });

	Picture(
		[&]
		{
			for (uint32_t code = 0xA1; code < 0x250; code++)
			{
				const char text[] = { static_cast<char>(0xC0 | code >> 6), static_cast<char>(0x80 | (code & 63)), 0 };
				Draw2D::DrawText(text, font, vec3(5, 5, 0), vec4(0.0f));
			}
			Draw2D::DrawText("Ag", font, vec3(5, 5, 0), White);
		});
	EXPECT_EQ(Pixels, first);
}

TEST_P(Draw2DTest, FontsAreFoundByNameAndSize)
{
	const Ref<Font> font = Font::Create({ .ID = FONT_OPENSANS, .Height = 40 });
	EXPECT_EQ(font, Font::Create({ .ID = FONT_OPENSANS, .Height = 40 }));
	EXPECT_NE(font, Font::Default());
	EXPECT_EQ(font->GetTextSize("a").y, 40.0f);
	EXPECT_TRUE(std::ranges::contains(Font::Names(), std::string(FONT_OPENSANS)));

	const Ref<Font> ranger = Font::Create({ .ID = FONT_SPACERANGER, .Height = 40 });
	ASSERT_TRUE(ranger);
	EXPECT_EQ(ranger->Spec.ID, FONT_SPACERANGER);
	EXPECT_NE(ranger->GetTextSize("Wide"), font->GetTextSize("Wide"));

	const Ref<Font> arial = Font::Create({ .ID = "Arial", .Height = 30 });
	ASSERT_TRUE(arial);
	EXPECT_EQ(arial->Spec.ID, "Arial");
	EXPECT_NE(arial->GetTextSize("Wide"), Font::Create({ .ID = FONT_OPENSANS, .Height = 30 })->GetTextSize("Wide"));

	const Ref<Font> missing = Font::Create({ .ID = "No such font", .Height = 30 });
	ASSERT_TRUE(missing);
	EXPECT_EQ(missing->Spec.ID, FONT_OPENSANS);

	// Files stay known for as long as the program runs, so each API has a name of its own.
	const std::string name = GetParam() == RHI::Api::DX9 ? "Broken 9" : "Broken 11";
	const Ref<Font> broken = Font::Create({ .ID = name, .Source = { .Data = { 1, 2, 3 } } });

	ASSERT_TRUE(broken);
	EXPECT_EQ(broken->Spec.ID, FONT_OPENSANS);

	const Ref<Font> found = Font::Create({ .ID = name, .Source = VFS::GetFile("Fonts/SpaceRanger.ttf") });
	ASSERT_TRUE(found);
	EXPECT_EQ(found->Spec.ID, name) << "the stand-in stayed when the file came";
	EXPECT_EQ(Font::Create({ .ID = name }), found);
}

TEST_P(Draw2DTest, TextAndHUDFollowTheScreen)
{
	Textures::Add("quarters", Quarters());
	HUD hud("quarters", 0, 0, 0.25f, 0.25f, White);
	hud.SetSizing(Sizing::Percent, Sizing::Percent);
	Picture([&] { hud.Render(); });
	EXPECT_EQ(Drawn(), glm::ivec4(0, 0, Side / 4, Side / 4));
	EXPECT_EQ(At(2, 2), (Color4{ 255, 0, 0, 255 }));

	Text text("Middle", FONT_OPENSANS, 0, 0, 4, White);
	text.SetAnchor(Anchors::Center, Anchors::Top);
	Picture([&] { text.Render(); });

	const glm::ivec4 box = Drawn();
	EXPECT_NEAR((box.x + box.z) / 2, Side / 2, 2);
	EXPECT_GE(box.y, Side / 2);

	const float small = text.RenderSize.y;
	Card->BeginFrame();
	Draw2D::Begin(vec2(Side * 2));
	text.Render();
	Draw2D::End();
	Card->EndFrame();
	EXPECT_NEAR(text.RenderSize.y, small * 2.0f, 1.0f);
}

TEST_P(Draw2DTest, HUDShowsWhatHasItsNameNow)
{
	HUD hud("later", 0, 0, 0, 0, White);
	hud.SetSizing(Sizing::Fill, Sizing::Fill);
	Picture([&] { hud.Render(); });
	EXPECT_EQ(At(2, 2), (Color4{ 255, 255, 255, 255 })) << "a plain rectangle";
	Textures::Add("later", Quarters());
	Picture([&] { hud.Render(); });
	EXPECT_EQ(At(2, 2), (Color4{ 255, 0, 0, 255 }));
	Textures::Remove("later");
	Picture([&] { hud.Render(); });
	EXPECT_EQ(At(2, 2), (Color4{ 255, 255, 255, 255 }));
}

TEST_P(Draw2DTest, ClipsCutWhatIsOutside)
{
	Picture(
		[]
		{
			Draw2D::PushClip({ { 20, 30 }, { 40, 50 } });
			Draw2D::DrawQuad(vec3(0), vec2(Side), Red);
			Draw2D::PushClip({ { 50, 10 }, { 40, 40 } });
			Draw2D::DrawQuad(vec3(0), vec2(Side), Green);
			Draw2D::PushClip({ { 0, 0 }, { 5, 5 } });
			Draw2D::DrawQuad(vec3(0), vec2(Side), White);
			Draw2D::PopClip();
			Draw2D::PopClip();
			Draw2D::DrawQuad(vec3(0, 70, 0), vec2(Side, 1), Blue);
			Draw2D::PopClip();
			Draw2D::DrawQuad(vec3(100, 100, 0), vec2(10), White);
		});
	EXPECT_EQ(Drawn(), glm::ivec4(20, 30, 110, 110));
	EXPECT_EQ(At(20, 30), (Color4{ 255, 0, 0, 255 }));
	EXPECT_EQ(At(59, 79), (Color4{ 255, 0, 0, 255 }));
	EXPECT_EQ(At(60, 79), (Color4{ 0, 0, 0, 255 }));
	EXPECT_EQ(At(49, 49), (Color4{ 255, 0, 0, 255 }));
	EXPECT_EQ(At(50, 49), (Color4{ 0, 255, 0, 255 })) << "only where both clips are";
	EXPECT_EQ(At(50, 50), (Color4{ 255, 0, 0, 255 }));
	EXPECT_EQ(At(30, 70), (Color4{ 0, 0, 255, 255 })) << "the outer clip is back";
	EXPECT_EQ(At(10, 70), (Color4{ 0, 0, 0, 255 }));
	EXPECT_EQ(At(105, 105), (Color4{ 255, 255, 255, 255 }));
}

TEST_P(Draw2DTest, GroupsDrawTheirChildren)
{
	Group row(Flow::Row, 8, 8);
	row.Color = Blue;
	row.SetSizing(Sizing::Percent, Sizing::Fixed);
	row.Size = { 1.0f, 160.0f };

	HUD left("", 0, 0, 160, 80, Red);
	HUD right("", 0, 0, 1000, 80, Green);

	row.Add(left);
	row.Add(right);
	Picture([&] { row.Render(); });
	EXPECT_EQ(Drawn().w, 32);
	EXPECT_EQ(At(0, 0), (Color4{ 0, 0, 255, 255 }));
	EXPECT_EQ(At(4, 4), (Color4{ 255, 0, 0, 255 }));
	EXPECT_EQ(At(34, 4), (Color4{ 0, 0, 255, 255 }));
	EXPECT_EQ(At(127, 4), (Color4{ 0, 255, 0, 255 })) << "nothing is cut off";
	left.Visible = false;
	Picture([&] { row.Render(); });
	EXPECT_EQ(At(4, 4), (Color4{ 0, 255, 0, 255 }));

	row.Size.x = 0.5f;
	row.Clip = true;
	Picture([&] { row.Render(); });
	EXPECT_EQ(Drawn(), glm::ivec4(0, 0, 64, 32));
	right.Render();
	EXPECT_EQ(right.Bounds.Position, vec2(8.0f)) << "the group places it, also when it is asked itself";
}

TEST_P(Draw2DTest, DrawsThroughACamera)
{
	Camera camera;
	camera.Mode = CameraMode::Orthographic;
	camera.Height = 8.0f;
	camera.Position = vec3(0.0f, 0.0f, 10.0f);
	Picture(
		[&]
		{
			Draw2D::End();
			Draw2D::Begin(camera, vec2(Side));
			Draw2D::DrawQuad(vec3(0.0f, 0.0f, 0.0f), vec2(2.0f), Red);
		});
	EXPECT_EQ(Drawn(), glm::ivec4(64, 32, 96, 64));
}

TEST_P(Draw2DTest, SurvivesALostDevice)
{
	const auto draw = [&]
	{
		Draw2D::DrawText("Ag", Font::Default(), vec3(5, 5, 0), White);
		Draw2D::DrawQuad(vec3(60, 60, 0), vec2(20), Textures::Get("quarters"), White);
	};
	Textures::Add("quarters", Quarters());
	Picture(draw);

	const std::vector<uint8_t> before = Pixels;
	ASSERT_TRUE(Card->Restore(true));
	Picture(draw);
	EXPECT_EQ(Pixels, before);
}

TEST_P(Draw2DTest, MissingPicturesDoNotStopTheRest)
{
	EXPECT_FALSE(Textures::Load("nowhere.png"));
	EXPECT_FALSE(Textures::Load("broken", File{ .Data = { 1, 2, 3, 4 } }));
	Picture([] { Draw2D::DrawQuad(vec3(0), vec2(10), Textures::Get("broken"), Blue); });
	EXPECT_EQ(At(5, 5), (Color4{ 0, 0, 255, 255 }));
}

TEST_P(Draw2DTest, MovesToAnotherDevice)
{
	const Ref<Font> held = Font::Default();
	const Ref<RHI::Texture> kept = Quarters();

	Picture([&] { Draw2D::DrawText("Ag", held, vec3(5, 5, 0), White); });
	const std::vector<uint8_t> before = Pixels;
	for (int i = 0; i < 3; i++)
	{
		EXPECT_EQ(kept->IsAlive(), i == 0);
		Draw2D::Shutdown();
		EXPECT_FALSE(Draw2D::Device());
		Draw2D::DrawQuad(vec3(0), vec2(1), White);
		Target.reset();
		Card = RHI::Device::Create({ .Api = GetParam(), .Software = GetParam() == RHI::Api::DX11 });
		ASSERT_TRUE(Card);
		ASSERT_TRUE(Draw2D::Initialize(*Card));
		Target = Card->CreateTexture({ .Name = "Picture",
			.Width = Side,
			.Height = Side,
			.Use = RHI::TextureUse_Target | RHI::TextureUse_Sampled });
		Picture([&] { Draw2D::DrawText("Ag", held, vec3(5, 5, 0), White); });
		EXPECT_EQ(Pixels, before) << "move " << i;
	}
}
