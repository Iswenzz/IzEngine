#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Assets/Shapes.hpp"
#include "Engine/Plugins/Registry.hpp"
#include "Engine/Renderer/3D/Frame.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"

using namespace IzEngine;
using Assets::PartSlot;
using Assets::ShaderPart;
using Assets::ShaderParts;
using nlohmann::json;

static constexpr const char* Stripes = R"(
// Stripes from top to bottom.
// Two colours take turns.
uniform float Width = 0.25; // 0.01..4 How wide one is, in metres
uniform color Paint = float3(1.0, 0.0, 0.5);
uniform bool Glow = false;
uniform int Count = 2; // 1..8
uniform texture Picture;

Material Read(Varyings input)
{
	Material m = Standard(input);
	if (frac(input.World.x / Width / float(Count)) < 0.5)
		m.Color = Paint * SAMPLE(Picture, input.UV.xy).rgb;
	if (Glow)
		m.Emission += Paint;
	return m;
}
)";

class LookTest : public testing::TestWithParam<RHI::Api>
{
protected:
	static constexpr const char* Own = "Test";
	static constexpr uint32_t Width = 256;
	static constexpr uint32_t Height = 144;

	Scope<RHI::Device> Device;
	Scope<Render::SceneRenderer> Renderer;
	World::Scene Scene;
	World::EnvironmentComponent* Environment = nullptr;
	Ref<Assets::Material> Left;
	Ref<Assets::Material> Right;
	float Time = 0.0f;

	void SetUp() override
	{
		RHI::DeviceDesc desc;
		desc.Api = GetParam();
		desc.Software = GetParam() == RHI::Api::DX11;
		desc.Debug = true;
		Device = RHI::Device::Create(desc);
		if (!Device)
			GTEST_SKIP() << "this machine has no such device";

		Renderer = CreateScope<Render::SceneRenderer>(*Device);
		const auto material = [&](const std::string& id, const vec4& color)
		{
			const Ref<Assets::Material> made = Assets::Material::Create();
			made->Id = id;
			made->Color = color;
			Scene.Library.Add(made);
			return made;
		};
		material("grey", vec4(0.5f, 0.5f, 0.5f, 1.0f));
		Left = material("left", vec4(0.8f, 0.4f, 0.2f, 1.0f));
		Right = material("right", vec4(0.2f, 0.4f, 0.8f, 1.0f));

		Scene.Library.Add(Assets::Shapes::Plane("floor", 20.0f, "grey"));
		Scene.Library.Add(Assets::Shapes::Cube("left cube", 1.0f, "left"));
		Scene.Library.Add(Assets::Shapes::Cube("right cube", 1.0f, "right"));
		Put("floor", vec3(0.0f));
		Put("left cube", vec3(-1.0f, 0.5f, 0.0f));
		Put("right cube", vec3(1.0f, 0.5f, 0.0f));
		Environment = Scene.Create("Environment").Add<World::EnvironmentComponent>();
	}

	void TearDown() override
	{
		Renderer.reset();
		Registry::RemovePlugin(Own);
		if (Device)
		{
			for (const std::string& message : Device->Messages())
				ADD_FAILURE() << message;
		}
	}

	void Put(const std::string& mesh, const vec3& at)
	{
		World::Entity& entity = Scene.Create(mesh);
		entity.SetLocal({ .Position = at });
		entity.Add<World::MeshComponent>()->Mesh = mesh;
	}

	static void Add(const std::string& name, const std::string& text)
	{
		std::string error;
		EXPECT_TRUE(ShaderParts::Add(Own, name, text, error)) << error;
	}

	Render::ViewSetup View() const
	{
		Render::ViewSetup setup;
		setup.Width = Width;
		setup.Height = Height;
		setup.Time = Time;
		setup.Settings.Smooth = Render::AntiAliasing::Off;
		setup.Settings.Bloom = false;
		setup.Settings.Dither = false;
		setup.Settings.Occlusion = false;
		setup.Camera.Position = vec3(0.0f, 2.0f, 5.0f);
		setup.Camera.LookAt(vec3(0.0f, 0.5f, 0.0f));
		return setup;
	}

	std::vector<uint8_t> Shoot(Render::SceneRenderer& renderer)
	{
		std::vector<uint8_t> pixels;
		RHI::Format format = RHI::Format::Unknown;
		Scene.Changed(*Environment);
		Scene.Library.Add(Left);
		EXPECT_TRUE(renderer.Shoot(Scene, View(), pixels, format));
		EXPECT_EQ(pixels.size(), size_t(Width) * Height * 4);
		return pixels;
	}

	std::vector<uint8_t> Shoot()
	{
		return Shoot(*Renderer);
	}

	// How much of each half of the picture is another.
	static vec2 Apart(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
	{
		vec2 count(0.0f);
		for (size_t i = 0; i + 3 < std::min(a.size(), b.size()); i += 4)
		{
			const int apart = std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) + std::abs(a[i + 2] - b[i + 2]);
			count[i / 4 % Width >= Width / 2] += apart > 6 ? 2.0f / (Width * Height) : 0.0f;
		}
		return count;
	}

	static glm::ivec4 At(const std::vector<uint8_t>& pixels, uint32_t x, uint32_t y)
	{
		const size_t i = (size_t(y) * Width + x) * 4;
		return { pixels[i], pixels[i + 1], pixels[i + 2], pixels[i + 3] };
	}
};

TEST_P(LookTest, AMaterialsOwnShaderShowsOnItAloneAndTakesValues)
{
	const std::vector<uint8_t> plain = Shoot();
	const vec4 color = std::exchange(Left->Color, vec4(0.0f, 0.0f, 0.0f, 1.0f));
	const float cube = Apart(plain, Shoot()).x;
	Left->Color = color;

	// Every other stripe is painted, so about half of the cube.
	Add("Stripes", Stripes);
	Left->Shader = { "Stripes" };
	const std::vector<uint8_t> striped = Shoot();
	EXPECT_NEAR(Apart(plain, striped).x, cube * 0.5f, cube * 0.15f);
	EXPECT_LT(Apart(plain, striped).y, 0.01f);

	Left->Shader.Values = { { "Paint", { 0.0f, 1.0f, 0.0f } } };
	const std::vector<uint8_t> green = Shoot();
	EXPECT_NEAR(Apart(striped, green).x, cube * 0.5f, cube * 0.15f);

	// Nobody has a value of that name, and a wrong one is as if it were not there.
	Left->Shader.Values = { { "Nothing", 3 }, { "Width", "wide" } };
	EXPECT_EQ(Shoot(), striped);

	Left->Shader = {};
	EXPECT_EQ(Shoot(), plain);
}

TEST_P(LookTest, TheEnginesGridCountsInMetres)
{
	const std::vector<uint8_t> plain = Shoot();
	const auto grey = std::dynamic_pointer_cast<Assets::Material>(Scene.Library.FindAny("grey"));
	grey->Shader = { "Grid" };
	Scene.Library.Add(grey);

	const std::vector<uint8_t> ruled = Shoot();
	EXPECT_GT(Apart(plain, ruled).x, 0.2f);

	Scene.Library.Add(Assets::Shapes::Plane("floor", 5.0f, "grey"));
	Scene.FindByName("floor")->SetLocal({ .Scale = vec3(4.0f, 1.0f, 4.0f) });
	const vec2 scaled = Apart(ruled, Shoot());
	EXPECT_LT(scaled.x + scaled.y, 0.001f);
}

TEST_P(LookTest, ASurfaceThatMovesTakesItsShadowAlong)
{
	Add("Lift",
		"uniform float Speed = 0.6;\n"
		"void Move(inout float3 world, inout float3 normal, VertexInput input, float time)\n"
		"{\n\tworld.y += Speed * time;\n}\n");
	Left->Shader = { "Lift" };
	const std::vector<uint8_t> low = Shoot();
	Time = 1.0f;
	const std::vector<uint8_t> high = Shoot();
	EXPECT_GT(Apart(low, high).x, 0.05f);

	// As if it had always been there, its shadow with it.
	Render::SceneRenderer fresh(*Device);
	EXPECT_EQ(Shoot(fresh), high);
}

TEST_P(LookTest, AShaderCanCutHoles)
{
	Add("Gone", "bool Cut(Varyings input)\n{\n\treturn true;\n}\n");
	Left->Shader = { "Gone" };
	const std::vector<uint8_t> cut = Shoot();

	Left->Shader = {};
	for (World::Component* component : Scene.Of(World::MeshComponent::TypeName))
	{
		auto& shown = *static_cast<World::MeshComponent*>(component->Object());
		if (shown.Mesh == "left cube")
			component->Owner->Visible = false;
	}
	const vec2 apart = Apart(Shoot(), cut);
	EXPECT_LT(apart.x + apart.y, 0.001f);
}

static constexpr const char* Even =
	"uniform float Strength = 1.0;\n"
	"float3 Direct(Surface surface, float3 V, Light light)\n{\n\treturn 0.0;\n}\n"
	"float3 Ambient(Surface surface, float3 V)\n{\n\treturn surface.Albedo * Strength;\n}\n";

TEST_P(LookTest, OneSceneHoldsTwoKindsOfLight)
{
	const std::vector<uint8_t> plain = Shoot();
	Add("Even", Even);
	Left->Lighting = "Even";
	const std::vector<uint8_t> one = Shoot();
	EXPECT_GT(Apart(plain, one).x, 0.03f);
	EXPECT_LT(Apart(plain, one).y, 0.01f);

	Left->Lighting = {};
	Environment->Lighting = { "Even" };
	const std::vector<uint8_t> all = Shoot();
	EXPECT_GT(Apart(plain, all).y, 0.3f);

	// The same light on both sides of the cube, whichever way a material came to it.
	const glm::ivec4 left = At(one, Width / 2 - 34, Height / 2);
	EXPECT_LE(glm::length(vec4(left - At(all, Width / 2 - 34, Height / 2))), 4.0f);

	Environment->Lighting.Values = { { "Strength", 0.2f } };
	EXPECT_GT(Apart(all, Shoot()).y, 0.3f);
}

TEST_P(LookTest, EffectsRunInTheirOrder)
{
	Add("Invert", "float3 Apply(float3 color, float2 uv)\n{\n\treturn 1.0 - color;\n}\n");
	Add("Halve", "uniform float Part = 0.5;\nfloat3 Apply(float3 color, float2 uv)\n{\n\treturn color * Part;\n}\n");
	Add("Mirror", "float3 Draw(float2 uv)\n{\n\treturn PictureAt(float2(1.0 - uv.x, uv.y));\n}\n");
	const std::vector<uint8_t> plain = Shoot();
	const auto near =
		[&](const std::vector<uint8_t>& pixels, const std::function<float(float)>& expected, bool mirrored)
	{
		for (const uint32_t x : { 40u, 100u, 200u })
		{
			const glm::ivec4 from = At(plain, mirrored ? Width - 1 - x : x, 100);
			const glm::ivec4 now = At(pixels, x, 100);
			for (int i = 0; i < 3; i++)
				EXPECT_NEAR(static_cast<float>(now[i]), expected(static_cast<float>(from[i])), 2.0f) << x << " " << i;
		}
	};
	Environment->Effects = { { "Invert" }, { "Halve" } };
	near(Shoot(), [](float c) { return (255.0f - c) * 0.5f; }, false);
	Environment->Effects = { { "Halve" }, { "Invert" } };
	near(Shoot(), [](float c) { return 255.0f - c * 0.5f; }, false);

	// The same one twice, each with values of its own, and with one between that draws the picture anew.
	Environment->Effects = { { "Halve" }, { "Mirror" }, { "Invert" }, { "Halve", { { "Part", 0.25f } } } };
	near(Shoot(), [](float c) { return (255.0f - c * 0.5f) * 0.25f; }, true);

	Environment->Effects.clear();
	EXPECT_EQ(Shoot(), plain);
}

// Whatever is shown when a value changes has to look as if it had been that way from the start.
TEST_P(LookTest, ValuesMayChangeInEveryFrame)
{
	Add("Lift",
		"uniform float Height = 0.2;\n"
		"void Move(inout float3 world, inout float3 normal, VertexInput input, float time)\n"
		"{\n\tworld.y += Height;\n}\n");
	Add("Even", Even);
	Add("Dim", "uniform float Part = 0.5;\nfloat3 Curve(float3 color)\n{\n\treturn saturate(color) * Part;\n}\n");
	Add("Halve", "uniform float Part = 0.5;\nfloat3 Apply(float3 color, float2 uv)\n{\n\treturn color * Part;\n}\n");
	Environment->Surface = { "Lift" };
	Environment->Tone = { "Dim" };
	Environment->Effects = { { "Halve" }, { "Halve", { { "Part", 0.9f } } } };
	Right->Lighting = "Even";

	const std::vector<uint8_t> before = Shoot();
	for (const char* lighting : { "", "Even" })
	{
		Environment->Lighting = { lighting };
		Shoot();
		Environment->Surface.Values = { { "Height", 0.6f } };
		Environment->Tone.Values = { { "Part", 0.8f } };
		Environment->Effects[0].Values = { { "Part", 0.9f } };
		if (*lighting)
			Environment->Lighting.Values = { { "Strength", 0.4f } };

		const std::vector<uint8_t> after = Shoot();
		EXPECT_NE(after, before);
		Render::SceneRenderer fresh(*Device);
		EXPECT_EQ(Shoot(fresh), after) << lighting;

		Environment->Surface.Values = Environment->Tone.Values = Environment->Effects[0].Values = nullptr;
		Environment->Lighting.Values = nullptr;
	}
	Environment->Lighting = {};
	EXPECT_EQ(Shoot(), before);
}

TEST_P(LookTest, AToneCurveOfItsOwn)
{
	const std::vector<uint8_t> plain = Shoot();
	Add("Red", "uniform float Much = 1.0;\nfloat3 Curve(float3 color)\n{\n\treturn float3(Much, 0.0, 0.0);\n}\n");
	Environment->Tone = { "Red" };
	const std::vector<uint8_t> red = Shoot();
	EXPECT_NE(red, plain);
	EXPECT_EQ(At(red, 20, 100), At(red, 200, 100));

	for (const char* own : { "Neutral", "Linear" })
	{
		Environment->Tone = { own };
		EXPECT_NE(Shoot(), plain) << own;
	}
	Environment->Tone = { "Filmic" };
	EXPECT_EQ(Shoot(), plain);
}

TEST_P(LookTest, ABrokenShaderIsLeftOutAndNamed)
{
	const std::vector<uint8_t> plain = Shoot();
	Add("Broken", "Material Read(Varyings input)\n{\n\treturn Nonsense(input);\n}\n");
	Left->Shader = { "Broken" };
	EXPECT_EQ(Shoot(), plain);
	ASSERT_TRUE(ShaderParts::Faults().contains("Broken.hlsli"));
	EXPECT_NE(ShaderParts::Faults().at("Broken.hlsli").find("Broken.hlsli(3"), std::string::npos)
		<< ShaderParts::Faults().at("Broken.hlsli");

	// Mended while it is shown.
	Add("Broken",
		"Material Read(Varyings input)\n{\n\tMaterial m = Standard(input);\n\tm.Color = 0.0;\n\treturn m;\n}\n");
	EXPECT_GT(Apart(plain, Shoot()).x, 0.03f);
	EXPECT_FALSE(ShaderParts::Faults().contains("Broken.hlsli"));

	Left->Shader = { "Unheard" };
	EXPECT_EQ(Shoot(), plain);
}

class PaintPass : public Render::Pass
{
public:
	static inline int Drawn = 0;

	void Draw(Render::Frame& frame) override
	{
		Drawn++;
		frame.SetTarget(frame.Colors());
		frame.DrawScreen(frame.Screen("Test.Paint.hlsl"));
	}

	void Programs(Render::Frame&, std::vector<RHI::ProgramDesc>& programs) override
	{
		programs.push_back(Render::Frame::ScreenDesc("Test.Paint.hlsl"));
	}
};

TEST_P(LookTest, APassOfItsOwnGoesWhereItIsPut)
{
	const std::vector<uint8_t> plain = Shoot();
	Registry::Add(Own,
		CreateScope<RHI::ShaderFile>("Test.Paint.hlsl",
			"#include \"Common.hlsli\"\n#ifdef PIXEL_STAGE\n"
			"float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0\n{\n\treturn float4(0.0, 1.0, 0.0, 1.0);\n}\n#endif\n"));

	const auto add = [&](Render::PassPlace place, const std::string& of, std::vector<std::string> reads)
	{
		return Registry::Add(Own,
			Render::PassAddition{ .Name = "paint",
				.Place = place,
				.Of = of,
				.Make = [reads]
				{
					auto pass = CreateScope<PaintPass>();
					pass->Reads = reads;
					pass->Writes = { "Output" };
					return pass;
				} });
	};
	Render::PassAddition* over = add(Render::PassPlace::After, "Overlays", { "Output" });
	const std::vector<uint8_t> green = Shoot();
	EXPECT_EQ(At(green, 20, 20), glm::ivec4(0, 255, 0, 255));
	EXPECT_EQ(At(green, 200, 100), glm::ivec4(0, 255, 0, 255));

	over->Enabled = false;
	EXPECT_EQ(Shoot(), plain);
	Registry::Remove(over);

	// One that reads what nobody has written is left out, and the rest is drawn.
	PaintPass::Drawn = 0;
	over = add(Render::PassPlace::After, "Tone", { "Nowhere" });
	EXPECT_EQ(Shoot(), plain);
	EXPECT_EQ(PaintPass::Drawn, 0);
}

TEST_P(LookTest, APipelineOfItsOwnDrawsOnlyWhatIsNeeded)
{
	static int unread = 0;
	class UnreadPass : public Render::Pass
	{
	public:
		UnreadPass()
		{
			Name = "Unread";
			Writes = { "Something" };
		}

		void Draw(Render::Frame&) override
		{
			unread++;
		}
	};
	Registry::Add(Own,
		Render::Pipeline{ .Name = "Small",
			.Build = [](Render::PassList& list)
			{
				for (const char* pass : { "Lit surfaces", "Sky", "Tone" })
					list.Add(pass);

				list.Before("Sky", CreateScope<UnreadPass>());
				EXPECT_FALSE(list.Remove("Bloom"));
			} });
	const std::vector<uint8_t> plain = Shoot();
	Environment->Pipeline = "Small";
	const std::vector<uint8_t> small = Shoot();
	EXPECT_EQ(unread, 0);

	// Without shadows, but with the same things in the same places.
	const vec2 apart = Apart(plain, small);
	EXPECT_GT(apart.x + apart.y, 0.01f);
	EXPECT_LT(apart.x + apart.y, 1.0f);

	Environment->Pipeline = "Unheard";
	EXPECT_EQ(Shoot(), plain);
}

INSTANTIATE_TEST_SUITE_P(Apis, LookTest, testing::Values(RHI::Api::DX11, RHI::Api::DX9),
	[](const testing::TestParamInfo<RHI::Api>& api) { return api.param == RHI::Api::DX9 ? "DX9" : "Warp"; });
