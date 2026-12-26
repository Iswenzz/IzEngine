#include "Engine/Common.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Core/Tests/Base.hpp"
#include "Engine/Renderer/3D/SceneRenderer.hpp"

using namespace IzEngine;

constexpr uint32_t Width = 320;
constexpr uint32_t Height = 180;

class ProgramTest : public testing::TestWithParam<RHI::Api>
{
protected:
	std::vector<uint8_t> Pixels;

	void TearDown() override
	{
		OnEvent = nullptr;
		if (Renderer::Active)
			Renderer::Shutdown();
		Window::Shutdown();
	}

	vec3 At(uint32_t x, uint32_t y) const
	{
		const uint8_t* pixel = &Pixels[(static_cast<size_t>(y) * Width + x) * 4];
		return vec3(pixel[0], pixel[1], pixel[2]);
	}
};

static std::vector<RHI::Api> Apis()
{
	std::vector<RHI::Api> apis;
#ifdef GRAPHICS_API_DX9
	apis.push_back(RHI::Api::DX9);
#endif
#ifdef GRAPHICS_API_DX11
	apis.push_back(RHI::Api::DX11);
#endif
	return apis;
}

INSTANTIATE_TEST_SUITE_P(Apis, ProgramTest, testing::ValuesIn(Apis()),
	[](const auto& info) { return info.param == RHI::Api::DX9 ? "DX9" : "DX11"; });

// From the window to the picture, as a program on the engine does it.
TEST_P(ProgramTest, ShowsASceneWithAHUD)
{
	ASSERT_TRUE(Window::Initialize({ .Title = "Program", .Width = Width, .Height = Height, .Hidden = true }));
	if (!Renderer::Initialize({ .Api = GetParam(), .ReadableDepth = true }, { .Persist = false }))
		GTEST_SKIP() << "no such device here";

	World::Scene scene;
	const Ref<Assets::Material> blue = Assets::Material::Create();
	blue->Id = "blue";
	blue->Color = vec4(0.0f, 0.1f, 1.0f, 1.0f);
	scene.Library.Add(blue);
	scene.Library.Add(Assets::Shapes::Cube("cube", 1.0f, "blue"));
	scene.Create("Environment").Add<World::EnvironmentComponent>();
	scene.Create("cube").Add<World::MeshComponent>()->Mesh = "cube";

	Camera view;
	view.Position = vec3(0.0f, 0.0f, 3.0f);
	view.LookAt(vec3(0.0f));

	auto painter = CreateScope<Render::SceneRenderer>(*Renderer::Device());
	Render::ViewTargets targets;
	painter->Prepare(true);

	OnEvent = [&](Event& event)
	{
		painter->Render(scene, targets, { .Camera = view, .Width = Width, .Height = Height, .Delta = 0.016f });
		Draw2D::DrawQuad(vec3(0.0f), Window::Size, targets.Flat[targets.OutputAt], vec4(1.0f));
		Draw2D::DrawQuad(vec3(0.0f), vec2(20.0f), vec4(1.0f, 0.0f, 0.0f, 1.0f));
		UI::Dispatch(event);
	};
	for (int i = 0; i < 30; i++)
		Renderer::Frame();

	uint32_t width = 0;
	uint32_t height = 0;
	const bool drawn = Renderer::Picture(Pixels, width, height);
	OnEvent = nullptr;
	targets = {};
	painter = nullptr;

	ASSERT_TRUE(drawn);
	EXPECT_EQ(width, Width);
	EXPECT_EQ(height, Height);
	EXPECT_EQ(At(10, 10), vec3(255.0f, 0.0f, 0.0f)) << "the HUD";

	const vec3 cube = At(Width / 2, Height / 2);
	EXPECT_GT(cube.z, cube.x + 40.0f) << "the blue cube";
}
