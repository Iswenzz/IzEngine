#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"
#include "Engine/Renderer/3D/SceneRenderer.hpp"

#include <glm/gtc/packing.hpp>

using namespace IzEngine;
using Assets::Material;

constexpr uint32_t Width = 256;
constexpr uint32_t Height = 144;

static void Fill(World::Scene& scene)
{
	const auto material = [&](const std::string& id)
	{
		const Ref<Material> made = Material::Create();
		made->Id = id;
		scene.Library.Add(made);
		return made;
	};
	material("stone")->Color = vec4(0.7f, 0.6f, 0.5f, 1.0f);
	const Ref<Material> metal = material("metal");
	metal->Metallic = 1.0f;
	metal->Roughness = 0.3f;

	const Ref<Material> glass = material("glass");
	glass->Blending = 1;
	glass->Color.w = 0.5f;

	const Ref<Assets::Texture> holes = Assets::Texture::Create();
	holes->Id = "holes";
	holes->Width = holes->Height = 2;
	holes->HasAlpha = true;
	holes->Data = { 255, 0, 0, 255, 0, 255, 0, 0, 0, 0, 255, 0, 255, 255, 255, 255 };
	scene.Library.Add(holes);

	const Ref<Material> fence = material("fence");
	fence->ColorMap = "holes";
	fence->AlphaCutoff = 0.5f;
	fence->TwoSided = true;
	scene.Library.Add(Assets::Shapes::Plane("floor", 20.0f, "stone"));
	scene.Library.Add(Assets::Shapes::Cube("cube", 1.0f, "stone"));
	scene.Library.Add(Assets::Shapes::Sphere("ball", 0.5f, 24, "metal"));
	scene.Library.Add(Assets::Shapes::Cube("pane", 1.0f, "glass"));
	scene.Library.Add(Assets::Shapes::Cube("post", 1.0f, "fence"));

	const auto put =
		[&](const std::string& name, const std::string& mesh, const vec3& at, const vec3& scale = vec3(1.0f))
	{
		World::Entity& entity = scene.Create(name);
		entity.SetLocal({ .Position = at, .Scale = scale });
		entity.Add<World::MeshComponent>()->Mesh = mesh;
		return &entity;
	};
	put("Floor", "floor", vec3(0.0f));
	put("Cube", "cube", vec3(-1.5f, 0.5f, 0.0f));
	put("Ball", "ball", vec3(0.0f, 0.5f, 0.0f));
	put("Pane", "pane", vec3(1.3f, 0.5f, 1.0f), vec3(1.0f, 1.0f, -0.1f));
	put("Fence", "post", vec3(2.5f, 0.5f, 0.0f));

	World::Entity& lamp = scene.Create("Lamp");
	lamp.SetLocal({ .Position = vec3(-0.5f, 1.5f, 1.5f) });
	auto* light = lamp.Add<World::LightComponent>();
	light->Intensity = 4.0f;
	light->CastShadow = true;

	World::Entity& spot = scene.Create("Spot");
	spot.SetLocal({ .Position = vec3(1.0f, 3.0f, 0.0f),
		.Rotation = glm::angleAxis(glm::radians(-90.0f), vec3(1.0f, 0.0f, 0.0f)) });
	light = spot.Add<World::LightComponent>();
	light->Kind = 1;
	light->Intensity = 8.0f;
	light->CastShadow = true;

	auto* environment = scene.Create("Environment").Add<World::EnvironmentComponent>();
	environment->Fog = true;
	environment->Water = true;
	environment->WaterLevel = 0.05f;
	scene.Create("Probe").Add<World::ProbeComponent>();

	World::Entity& decal = scene.Create("Decal");
	decal.SetLocal({ .Position = vec3(0.0f, 0.0f, 2.0f) });
	decal.Add<World::DecalComponent>()->Material = "fence";
}

static Render::ViewSetup Look()
{
	Render::ViewSetup setup;
	setup.Width = Width;
	setup.Height = Height;
	setup.Time = 10.0f;
	setup.Camera.Position = vec3(0.5f, 2.0f, 5.0f);
	setup.Camera.LookAt(vec3(0.3f, 0.5f, 0.0f));
	return setup;
}

static Scope<RHI::Device> Open(RHI::Api api)
{
	RHI::DeviceDesc desc;
	desc.Api = api;
	desc.Software = api == RHI::Api::DX11;
	desc.Debug = true;
	return RHI::Device::Create(desc);
}

static std::string Complaints(RHI::Device& device)
{
	std::string text;
	for (const std::string& message : device.Messages())
		text += message + "\n";
	return text;
}

static std::vector<uint8_t> Shoot(Render::SceneRenderer& renderer, World::Scene& scene, const Render::ViewSetup& setup)
{
	std::vector<uint8_t> pixels;
	RHI::Format format = RHI::Format::Unknown;

	EXPECT_TRUE(renderer.Shoot(scene, setup, pixels, format));
	EXPECT_EQ(pixels.size(), static_cast<size_t>(RHI::FormatInfo::Size(format, setup.Width, setup.Height)));
	return pixels;
}

static size_t Colors(const std::vector<uint8_t>& pixels)
{
	std::set<uint32_t> colors;
	for (size_t i = 0; i + 3 < pixels.size(); i += 4)
		colors.insert(pixels[i] | pixels[i + 1] << 8 | pixels[i + 2] << 16);
	return colors.size();
}

static std::pair<int, size_t> Apart(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
{
	std::pair<int, size_t> apart(0, 0);
	for (size_t i = 0; i < std::min(a.size(), b.size()); i++)
	{
		const int step = std::abs(a[i] - b[i]);
		apart.first = std::max(apart.first, step);
		apart.second += step > 1;
	}
	return apart;
}

class RendererTest : public testing::TestWithParam<RHI::Api>
{
protected:
	Scope<RHI::Device> Device;
	Scope<Render::SceneRenderer> Renderer;
	World::Scene Scene;

	void SetUp() override
	{
		Device = Open(GetParam());
		if (!Device)
			GTEST_SKIP() << "this machine has no such device";

		Renderer = CreateScope<Render::SceneRenderer>(*Device);
		Fill(Scene);
	}
};

TEST_P(RendererTest, EveryModeDrawsWithoutAComplaint)
{
	const Property* modes = Properties::Find(Render::RenderSettings::Describe(), "Mode");
	ASSERT_TRUE(modes);
	for (size_t i = 0; i < modes->Options.size(); i++)
	{
		Render::ViewSetup setup = Look();
		setup.Settings.Mode = static_cast<Render::ViewMode>(i);
		setup.Settings.Grid = setup.Settings.Collision = true;

		const std::vector<uint8_t> pixels = Shoot(*Renderer, Scene, setup);
		if (setup.Settings.Mode != Render::ViewMode::BakedLight)
			EXPECT_GT(Colors(pixels), 10u) << modes->Options[i];
		EXPECT_EQ(Complaints(*Device), "") << modes->Options[i];
	}
	for (const Render::AntiAliasing smooth :
		{ Render::AntiAliasing::Off, Render::AntiAliasing::FXAA, Render::AntiAliasing::TAA })
	{
		Render::ViewSetup setup = Look();
		setup.Settings.Smooth = smooth;
		const World::EntityId selected[] = { Scene.FindByName("Ball")->Id };
		setup.Selected = selected;
		EXPECT_GT(Colors(Shoot(*Renderer, Scene, setup)), 500u);
		EXPECT_EQ(Complaints(*Device), "");
	}
}

TEST_P(RendererTest, NothingIsCompiledOnceItIsPrepared)
{
	RHI::Shaders::SetCache({});
	Renderer->Prepare(true);

	const uint32_t before = RHI::Shaders::Translated();
	Scene.FindByName("Ball")->Get<World::MeshComponent>()->Sky = true;
	Render::ViewSetup setup = Look();
	setup.Settings.Collision = true;
	const World::EntityId selected[] = { Scene.FindByName("Cube")->Id };
	setup.Selected = selected;
	const Property* modes = Properties::Find(Render::RenderSettings::Describe(), "Mode");
	for (size_t i = 0; i < modes->Options.size(); i++)
	{
		setup.Settings.Mode = static_cast<Render::ViewMode>(i);
		for (const Render::AntiAliasing smooth :
			{ Render::AntiAliasing::Off, Render::AntiAliasing::FXAA, Render::AntiAliasing::TAA })
		{
			setup.Settings.Smooth = smooth;
			Shoot(*Renderer, Scene, setup);
		}
	}
	Render::ViewTargets view;
	for (int i = 0; i < 4; i++)
	{
		Device->BeginFrame();
		Renderer->Render(Scene, view, setup);
		Device->EndFrame();
		Renderer->Finish();
	}
	Renderer->Pick(Scene, setup, { 0, 0, 8, 8 }, true);
	EXPECT_EQ(RHI::Shaders::Translated(), before);
}

TEST_P(RendererTest, AnEditedMaterialIsDrawnInItsNewPass)
{
	const std::vector<uint8_t> plain = Shoot(*Renderer, Scene, Look());
	const std::pair<const char*, nlohmann::json> edits[] = {
		{ "stone", { { "Blending", 1 }, { "Color", { 0.7f, 0.6f, 0.5f, 0.3f } } } },
		{ "stone", { { "CastShadow", false } } },
		{ "stone", { { "Decal", true }, { "Sort", 3 } } },
		{ "stone", { { "Shading", static_cast<int>(Assets::Shading::Unlit) } } },
		{ "fence", { { "AlphaCutoff", 0.0f } } },
	};
	for (const auto& [id, values] : edits)
	{
		Scene.EditMaterial(id, values);
		const std::vector<uint8_t> edited = Shoot(*Renderer, Scene, Look());
		if (!values.contains("Decal"))
			EXPECT_NE(edited, plain) << values;

		Scene.Destroy(Scene.Create("Nothing").Id);
		EXPECT_EQ(Shoot(*Renderer, Scene, Look()), edited) << values;
		Scene.EditMaterial(id, nullptr);
		EXPECT_EQ(Shoot(*Renderer, Scene, Look()), plain) << values;
	}
}

TEST_P(RendererTest, TheSameSceneGivesTheSamePicture)
{
	const std::vector<uint8_t> first = Shoot(*Renderer, Scene, Look());
	EXPECT_EQ(Shoot(*Renderer, Scene, Look()), first);
	Scene.FindByName("Ball")->Visible = false;
	Scene.Moved();
	EXPECT_NE(Shoot(*Renderer, Scene, Look()), first);
	Scene.FindByName("Ball")->Visible = true;
	Scene.Moved();
	EXPECT_EQ(Shoot(*Renderer, Scene, Look()), first);
}

TEST_P(RendererTest, EverySwitchChangesThePicture)
{
	const auto put = [&](const std::string& name, const vec3& at) -> World::Entity&
	{
		World::Entity& entity = Scene.Create(name);
		entity.SetLocal({ .Position = at });
		return entity;
	};
	put("Effect", vec3(-1.0f, 2.0f, 0.0f)).Add<World::EffectComponent>();
	put("Blocked", vec3(0.0f, 1.5f, 0.0f)).Add<World::CollisionComponent>()->Mesh = "cube";

	const Ref<Material> painted = Material::Create();
	painted->Id = "painted";
	painted->Shading = static_cast<int>(Assets::Shading::Baked);
	painted->Emissive = vec3(4.0f);
	Scene.Library.Add(painted);

	auto* mesh = put("Painted", vec3(-2.5f, 0.5f, 1.0f)).Add<World::MeshComponent>();
	mesh->Mesh = "cube";
	mesh->Material = "painted";

	const Ref<Assets::Texture> sky = Assets::Texture::Create();
	sky->Id = "sky";
	sky->Shape = RHI::TextureKind::Cube;
	sky->Width = sky->Height = 1;

	for (int i = 0; i < 6; i++)
		sky->Data.insert(sky->Data.end(), { 255, 0, 255, 255 });

	Scene.Library.Add(sky);
	Scene.Environment()->Sky = static_cast<int>(World::SkyKind::Cube);
	Scene.Environment()->SkyMap = "sky";

	const std::vector<uint8_t> first = Shoot(*Renderer, Scene, Look());
	const auto differs = [&](const std::string& name, const Property& property, const nlohmann::json& value)
	{
		Render::ViewSetup setup = Look();
		ASSERT_TRUE(Properties::Write(property, &setup.Settings, value)) << name;
		EXPECT_NE(Shoot(*Renderer, Scene, setup), first) << name;
		EXPECT_EQ(Complaints(*Device), "") << name;
	};
	const Render::RenderSettings usual;
	int switches = 0;

	for (const Property& property : Render::RenderSettings::Describe())
	{
		if (property.Type != PropertyType::Bool || std::string_view(property.Name) == "HideBehind")
			continue;

		switches++;
		differs(property.Name, property, !Properties::Read(property, &usual).get<bool>());
	}
	EXPECT_GE(switches, 14);
	differs("Smooth", *Properties::Find(Render::RenderSettings::Describe(), "Smooth"), 0);

	for (const auto& [name, value] : { std::pair("BloomIntensity", 0.5f), std::pair("BloomThreshold", 0.3f) })
		differs(name, *Properties::Find(Render::RenderSettings::Describe(), name), value);

	Render::ViewSetup setup = Look();
	const World::EntityId selected[] = { Scene.FindByName("Ball")->Id };

	setup.Selected = selected;
	EXPECT_NE(Shoot(*Renderer, Scene, setup), first);
	setup = Look();

	const Render::DebugLine lines[] = { { vec3(-3.0f, 1.0f, 2.0f), vec3(3.0f, 1.0f, 2.0f) } };
	setup.Lines = lines;
	EXPECT_NE(Shoot(*Renderer, Scene, setup), first);
	EXPECT_EQ(Shoot(*Renderer, Scene, Look()), first);
}

TEST_P(RendererTest, EveryValueOfTheEnvironmentChangesThePicture)
{
	World::EnvironmentComponent& environment = *Scene.Environment();
	environment.AmbientIntensity = 0.2f;
	environment.FogStart = 1.0f;
	environment.FogEnd = 60.0f;
	environment.WaterLevel = -0.5f;

	const World::ComponentType* type = World::ComponentTypes::Find(World::EnvironmentComponent::TypeName);
	ASSERT_TRUE(type);
	const auto change = [&](const char* name, const nlohmann::json& value)
	{
		const Property* property = Properties::Find(type->Properties, name);
		ASSERT_TRUE(property) << name;
		const std::vector<uint8_t> first = Shoot(*Renderer, Scene, Look());
		const nlohmann::json before = Properties::Read(*property, environment.Object());

		ASSERT_TRUE(Properties::Write(*property, environment.Object(), value)) << name;
		Scene.Changed(environment);
		EXPECT_NE(Shoot(*Renderer, Scene, Look()), first) << name;
		Properties::Write(*property, environment.Object(), before);
		Scene.Changed(environment);
	};
	const std::vector<uint8_t> first = Shoot(*Renderer, Scene, Look());

	for (const auto& [name, value] : std::initializer_list<std::pair<const char*, nlohmann::json>>{
			 { "SunDirection", { -0.5f, 0.5f, 0.2f } }, { "SunColor", { 1.0f, 0.2f, 0.2f } }, { "SunIntensity", 0.5f },
			 { "SunShadows", false }, { "AmbientColor", { 1.0f, 0.0f, 0.0f } }, { "AmbientIntensity", 1.0f },
			 { "SkyLight", 0.2f }, { "HorizonColor", { 1.0f, 0.0f, 0.0f } }, { "ZenithColor", { 1.0f, 0.0f, 0.0f } },
			 { "Clouds", false }, { "Fog", false }, { "FogColor", { 1.0f, 0.0f, 0.0f } },
			 { "FogTopColor", { 1.0f, 0.0f, 0.0f } }, { "FogStart", 4.0f }, { "FogEnd", 40.0f }, { "FogHeight", -3.0f },
			 { "FogFalloff", 0.5f }, { "Water", false }, { "WaterLevel", 0.4f }, { "WaterColor", { 1.0f, 0.0f, 0.0f } },
			 { "AutoExposure", true }, { "Exposure", 2.0f }, { "Tint", { 1.0f, 0.5f, 0.5f } }, { "Brightness", 0.2f },
			 { "Contrast", 0.2f }, { "Saturation", 0.4f }, { "Hue", 1.0f }, { "Vignette", 1.0f } })
		change(name, value);

	EXPECT_EQ(Shoot(*Renderer, Scene, Look()), first);

	const Ref<Assets::Texture> sky = Assets::Texture::Create();
	sky->Id = "sky";
	sky->Shape = RHI::TextureKind::Cube;
	sky->Width = sky->Height = 1;

	for (uint8_t i = 0; i < 6; i++)
		sky->Data.insert(sky->Data.end(),
			{ static_cast<uint8_t>(40 * i), 128, static_cast<uint8_t>(255 - 40 * i), 255 });

	Scene.Library.Add(sky);
	environment.SkyMap = "sky";
	environment.Sky = static_cast<int>(World::SkyKind::Cube);
	Scene.Changed(environment);
	EXPECT_NE(Shoot(*Renderer, Scene, Look()), first);

	for (const auto& [name, value] : std::initializer_list<std::pair<const char*, nlohmann::json>>{ { "SkyMap", "" },
			 { "SkyRotation", 90.0f }, { "SkyTint", { 1.0f, 0.0f, 0.0f } }, { "SkyIntensity", 0.3f } })
		change(name, value);
	EXPECT_EQ(Complaints(*Device), "");
}

TEST_P(RendererTest, WhatMovesIsDrawnAsIfItHadAlwaysBeenThere)
{
	const World::Transform there = { .Position = vec3(-0.8f, 1.4f, 1.0f), .Scale = vec3(0.7f) };
	World::Scene fresh;

	Fill(fresh);
	for (World::Scene* scene : { &Scene, &fresh })
		scene->Destroy(scene->FindByName("Probe")->Id);

	fresh.FindByName("Cube")->SetLocal(there);
	const std::vector<uint8_t> before = Shoot(*Renderer, Scene, Look());
	Scene.FindByName("Cube")->SetLocal(there);
	const std::vector<uint8_t> after = Shoot(*Renderer, Scene, Look());
	EXPECT_NE(after, before);
	EXPECT_EQ(Shoot(*Renderer, fresh, Look()), after);
}

TEST_P(RendererTest, WhatAWallHidesIsLeftOutUnseen)
{
	const auto put = [&](const std::string& mesh, const vec3& at, const vec3& scale) -> World::Entity&
	{
		World::Entity& entity = Scene.Create(mesh);
		entity.SetLocal({ .Position = at, .Scale = scale });
		entity.Add<World::MeshComponent>()->Mesh = mesh;
		return entity;
	};
	for (int i = 0; i < 16; i++)
		put("ball", vec3(static_cast<float>(i) * 0.6f - 5.0f, 0.5f, -3.0f), vec3(0.8f));

	const World::EntityId wall = put("cube", vec3(-1.5f, 1.5f, 2.0f), vec3(3.0f, 3.0f, 0.1f)).Id;

	Render::ViewTargets view;
	Render::ViewSetup setup = Look();

	setup.Settings.Smooth = Render::AntiAliasing::Off;
	setup.Settings.Occlusion = false;
	setup.Delta = 1000.0f;

	uint32_t hidden = 0;
	const auto same = [&]
	{
		std::vector<uint8_t> pixels;
		for (int i = 0; i < 8; i++)
		{
			Device->BeginFrame();
			Renderer->Render(Scene, view, setup);
			Device->EndFrame();
			Renderer->Finish();

			const Ref<RHI::Readback> back = Device->Read(*view.Output());
			if (!back || !back->Read(pixels, true))
				return false;
		}
		hidden = Renderer->Stats.Hidden;
		return pixels == Shoot(*Renderer, Scene, setup);
	};
	EXPECT_TRUE(same());
	EXPECT_GT(hidden, 3u);
	setup.Camera.Position += vec3(-4.0f, 1.0f, 0.0f);
	EXPECT_TRUE(same());
	EXPECT_GT(hidden, 0u);
	Scene.Destroy(wall);
	EXPECT_TRUE(same());
	EXPECT_EQ(Complaints(*Device), "");
}

TEST_P(RendererTest, ShadowsAreKeptWhileNothingChanges)
{
	const auto calls = [&](const Render::ViewSetup& setup)
	{
		Render::ViewTargets view;
		Device->BeginFrame();
		Renderer->Render(Scene, view, setup);
		Device->EndFrame();
		return Renderer->Stats.DrawCalls;
	};
	Shoot(*Renderer, Scene, Look());
	const uint32_t still = calls(Look());
	EXPECT_EQ(calls(Look()), still);

	Scene.EditMaterial("fence", { { "Scroll", { 0.5f, 0.0f } } });
	calls(Look());
	EXPECT_GT(calls(Look()), still);
	Scene.EditMaterial("fence", nullptr);
	calls(Look());
	EXPECT_EQ(calls(Look()), still);

	Render::ViewSetup turned = Look();
	turned.Camera.Position += vec3(0.0f, 4.0f, 0.0f);
	turned.Camera.LookAt(vec3(0.3f, 0.5f, 0.0f));

	const uint32_t first = calls(turned);
	EXPECT_GT(first, calls(turned));

	const std::vector<uint8_t> cast = Shoot(*Renderer, Scene, Look());
	auto* cube = Scene.FindByName("Cube")->Get<World::MeshComponent>();

	cube->CastShadow = false;
	Scene.Changed(*cube);

	const uint32_t changed = calls(Look());
	EXPECT_GT(changed, calls(Look()));
	EXPECT_NE(Shoot(*Renderer, Scene, Look()), cast);

	if (!Device->Caps.Compute)
		return;

	World::Entity* lamp = Scene.FindByName("Lamp");
	lamp->SetLocal({ .Position = lamp->Local().Position + vec3(0.2f, 0.0f, 0.0f) });
	const uint32_t moved = calls(Look());
	EXPECT_GT(moved, calls(Look()));
	lamp->Get<World::LightComponent>()->Range *= 0.9f;

	const uint32_t shorter = calls(Look());
	EXPECT_GT(shorter, calls(Look()));
	EXPECT_EQ(Complaints(*Device), "");
}

TEST_P(RendererTest, ABakeGoesBeyondWhiteAndRepeats)
{
	const auto shoot = [&](uint32_t gray, float brightness, float shift, Assets::Wrap wrap)
	{
		World::Scene scene;
		Fill(scene);
		const Ref<Material> baked = Material::Create();
		baked->Id = "baked";
		baked->Shading = static_cast<int>(Assets::Shading::Baked);
		baked->Color = vec4(0.4f, 0.4f, 0.4f, 1.0f);
		baked->VertexColorIsLight = true;
		baked->LightMap = "holes";
		baked->LightMapWrapU = baked->LightMapWrapV = static_cast<int>(wrap);
		scene.Library.Add(baked);

		const Ref<Assets::Mesh> wall = Assets::Shapes::Plane("wall", 3.0f, "baked");
		for (Assets::Vertex& vertex : wall->Vertices)
		{
			vertex.Color = 0xFF000000 | gray * 0x010101;
			vertex.UV2 = vertex.UV + shift;
		}
		wall->Parts[0].Brightness = brightness;
		scene.Library.Add(wall);

		World::Entity& entity = scene.Create("Wall");
		entity.SetLocal({ .Position = vec3(0.0f, 1.2f, 1.0f) });
		entity.Add<World::MeshComponent>()->Mesh = "wall";

		const std::vector<uint8_t> pixels = Shoot(*Renderer, scene, Look());
		Renderer->Forget();
		return pixels;
	};
	const std::vector<uint8_t> plain = shoot(200, 1.0f, 0.0f, Assets::Wrap::Repeat);

	EXPECT_LE(Apart(shoot(100, 2.0f, 0.0f, Assets::Wrap::Repeat), plain).first, 1);
	EXPECT_GT(Apart(shoot(200, 2.0f, 0.0f, Assets::Wrap::Repeat), plain).first, 20);
	EXPECT_LE(Apart(shoot(200, 1.0f, 3.0f, Assets::Wrap::Repeat), plain).first, 1);
	EXPECT_GT(Apart(shoot(200, 1.0f, 3.0f, Assets::Wrap::Clamp), plain).first, 20);
	EXPECT_EQ(Complaints(*Device), "");
}

TEST_P(RendererTest, WhatLiesOnAnotherIsSeenWithNothingBehind)
{
	const auto shoot = [&](bool hung, bool decal)
	{
		World::Scene scene;
		Fill(scene);
		const Ref<Material> shutter = Material::Create();
		shutter->Id = "shutter";
		shutter->Shading = static_cast<int>(Assets::Shading::Baked);
		shutter->Color = vec4(0.9f, 0.1f, 0.1f, 1.0f);
		shutter->TwoSided = true;
		shutter->Decal = decal;
		shutter->CastShadow = false;
		scene.Library.Add(shutter);
		scene.Library.Add(Assets::Shapes::Plane("panel", 2.0f, "shutter"));

		World::Entity& entity = scene.Create("Shutter");
		entity.SetLocal({ .Position = vec3(0.0f, 4.0f, -4.0f),
			.Rotation = glm::angleAxis(glm::radians(90.0f), vec3(1.0f, 0.0f, 0.0f)) });
		entity.Add<World::MeshComponent>()->Mesh = hung ? "panel" : "";

		Render::ViewSetup setup = Look();
		setup.Camera.LookAt(vec3(0.0f, 4.0f, -4.0f));
		const std::vector<uint8_t> pixels = Shoot(*Renderer, scene, setup);
		Renderer->Forget();
		return pixels;
	};
	const std::vector<uint8_t> plain = shoot(true, false);
	const auto lying = Apart(shoot(true, true), plain);
	const auto none = Apart(shoot(false, false), plain);

	EXPECT_EQ(lying.second, 0u) << lying.first;
	EXPECT_GT(none.second, 1000u);
	EXPECT_EQ(Complaints(*Device), "");
}

TEST_P(RendererTest, ADecalStaysOnItsSideOfAWallFarAway)
{
	const auto shoot = [&](float depth)
	{
		World::Scene scene;
		Fill(scene);
		for (const bool decal : { false, true })
		{
			const Ref<Material> look = Material::Create();
			look->Id = decal ? "mark" : "wall";
			look->Shading = static_cast<int>(Assets::Shading::Unlit);
			look->Color = decal ? vec4(0.9f, 0.1f, 0.1f, 1.0f) : vec4(0.2f, 0.5f, 0.2f, 1.0f);
			look->TwoSided = true;
			look->Decal = decal;
			look->Sort = decal ? 13 : 0;
			scene.Library.Add(look);
			scene.Library.Add(Assets::Shapes::Plane(look->Id + "s", decal ? 10.0f : 30.0f, look->Id));

			World::Entity& entity = scene.Create(look->Id);
			entity.SetLocal({ .Position = vec3(0.0f, 100.0f, decal ? -depth : 0.0f),
				.Rotation = glm::angleAxis(glm::radians(90.0f), vec3(1.0f, 0.0f, 0.0f)) });
			entity.Add<World::MeshComponent>()->Mesh = look->Id + "s";
		}
		Render::ViewSetup setup = Look();
		setup.Camera.Position = vec3(0.0f, 100.0f, 60.0f);
		setup.Camera.LookAt(vec3(0.0f, 100.0f, 0.0f));

		const std::vector<uint8_t> pixels = Shoot(*Renderer, scene, setup);
		Renderer->Forget();
		return pixels;
	};
	const std::vector<uint8_t> none = shoot(100.0f);

	EXPECT_EQ(Apart(shoot(0.03f), none).second, 0u);
	EXPECT_GT(Apart(shoot(0.0f), none).second, 100u);
	EXPECT_EQ(Complaints(*Device), "");
}

TEST_P(RendererTest, TheGridLiesOnAFloorAtItsHeight)
{
	Scene.Environment()->Water = false;
	const auto drawn = [&](Render::AntiAliasing smooth, float height)
	{
		Scene.FindByName("Floor")->SetLocal({ .Position = vec3(0.0f, height, 0.0f) });
		Render::ViewSetup setup = Look();
		setup.Settings.Smooth = smooth;
		const std::vector<uint8_t> plain = Shoot(*Renderer, Scene, setup);
		setup.Settings.Grid = true;
		return static_cast<float>(Apart(Shoot(*Renderer, Scene, setup), plain).second);
	};
	const float below = drawn(Render::AntiAliasing::Off, -0.01f);
	EXPECT_GT(below, 1000.0f);
	EXPECT_NEAR(drawn(Render::AntiAliasing::Off, 0.0f) / below, 1.0f, 0.1f);
	EXPECT_NEAR(drawn(Render::AntiAliasing::TAA, 0.0f) / below, 1.0f, 0.1f);
	EXPECT_LT(drawn(Render::AntiAliasing::TAA, 0.2f) / below, 0.3f);
	EXPECT_EQ(Complaints(*Device), "");
}

TEST_P(RendererTest, ColorsThatAreNoNumbersStayWhereTheyAre)
{
	const Ref<Material> broken = Scene.Library.FindMaterial("metal");
	broken->Emissive = vec3(std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 0.0f);
	broken->Version++;

	Render::ViewSetup setup = Look();
	setup.Settings.Raw = true;
	std::vector<uint8_t> pixels;
	RHI::Format format;

	ASSERT_TRUE(Renderer->Shoot(Scene, setup, pixels, format));
	ASSERT_EQ(format, RHI::Format::RGBA16F);

	size_t bad = 0;
	for (size_t i = 0; i + 7 < pixels.size(); i += 8)
	{
		uint64_t halves;
		std::memcpy(&halves, pixels.data() + i, 8);
		const vec4 color = glm::unpackHalf4x16(halves);
		bad += !std::isfinite(color.x + color.y + color.z);
	}
	EXPECT_EQ(bad, 0u);
}

TEST_P(RendererTest, ALostDeviceComesBackWithTheSamePicture)
{
	const std::vector<uint8_t> first = Shoot(*Renderer, Scene, Look());
	const uint32_t generation = Device->Generation;

	ASSERT_TRUE(Device->Restore(true));
	if (GetParam() == RHI::Api::DX9)
		EXPECT_NE(Device->Generation, generation);

	EXPECT_EQ(Shoot(*Renderer, Scene, Look()), first);
	EXPECT_EQ(Complaints(*Device), "");
}

TEST_P(RendererTest, AProbeAddedLaterIsCapturedUnasked)
{
	if (!Device->Caps.Compute)
		GTEST_SKIP() << "this device has no reflection probes";

	const std::vector<uint8_t> first = Shoot(*Renderer, Scene, Look());
	World::Entity& late = Scene.Create("Late");

	late.SetLocal({ .Position = vec3(0.0f, 0.2f, 0.0f) });
	late.Add<World::ProbeComponent>()->Extent = vec3(6.0f);
	EXPECT_NE(Shoot(*Renderer, Scene, Look()), first);
	EXPECT_EQ(Complaints(*Device), "");
}

TEST_P(RendererTest, AThumbnailLeavesTheProbesAlone)
{
	if (!Device->Caps.Compute)
		GTEST_SKIP() << "this device has no reflection probes";

	for (int i = 0; i < 9; i++)
	{
		World::Entity& probe = Scene.Create("More");
		probe.SetLocal({ .Position = vec3(static_cast<float>(i) - 4.0f, 1.0f, 0.0f) });
		probe.Add<World::ProbeComponent>();
	}
	Render::ViewSetup setup = Look();
	setup.Settings.Smooth = Render::AntiAliasing::Off;
	const std::vector<uint8_t> before = Shoot(*Renderer, Scene, setup);
	std::vector<uint8_t> small;

	ASSERT_TRUE(Renderer->Thumbnail(Scene.Library, *Scene.Library.FindAny("ball"), 64, small));
	EXPECT_LE(Apart(before, Shoot(*Renderer, Scene, setup)).first, 1);
}

TEST_P(RendererTest, TheStrongestLampsCastTheShadows)
{
	if (!Device->Caps.Compute)
		GTEST_SKIP() << "lamps cast no shadows on this device";

	Scene.Destroy(Scene.FindByName("Lamp")->Id);
	Scene.Destroy(Scene.FindByName("Spot")->Id);

	const auto add = [&](const vec3& at, float intensity)
	{
		World::Entity& entity = Scene.Create("Another");
		entity.SetLocal({ .Position = at });
		auto* light = entity.Add<World::LightComponent>();
		light->Intensity = intensity;
		light->CastShadow = true;
		return light;
	};
	for (int i = 0; i < 12; i++)
		add(vec3(static_cast<float>(i) - 6.0f, 2.0f, -6.0f), 0.05f);

	World::LightComponent* strong = add(vec3(1.0f, 2.5f, 2.0f), 12.0f);
	Render::ViewSetup setup = Look();

	setup.Settings.Smooth = Render::AntiAliasing::Off;
	const std::vector<uint8_t> with = Shoot(*Renderer, Scene, setup);
	strong->CastShadow = false;
	EXPECT_GT(Apart(with, Shoot(*Renderer, Scene, setup)).first, 20);
}

TEST_P(RendererTest, EveryLampThatFindsAPlaceCasts)
{
	if (!Device->Caps.Compute)
		GTEST_SKIP() << "lamps cast no shadows on this device";

	Scene.Destroy(Scene.FindByName("Lamp")->Id);
	Scene.Destroy(Scene.FindByName("Spot")->Id);

	std::vector<World::LightComponent*> lamps;
	for (int i = 0; i < 10; i++)
	{
		World::Entity& entity = Scene.Create("Another");
		entity.SetLocal({ .Position = vec3(static_cast<float>(i) * 0.4f - 2.0f, 2.5f, 2.0f) });
		lamps.push_back(entity.Add<World::LightComponent>());
		lamps.back()->Intensity = 4.0f;
		lamps.back()->CastShadow = true;
	}
	Render::ViewSetup setup = Look();
	setup.Settings.Smooth = Render::AntiAliasing::Off;
	const std::vector<uint8_t> with = Shoot(*Renderer, Scene, setup);
	for (World::LightComponent* lamp : lamps)
	{
		lamp->CastShadow = false;
		EXPECT_NE(Shoot(*Renderer, Scene, setup), with);
		lamp->CastShadow = true;
	}
}

TEST_P(RendererTest, AProbeWaitsForWhatIsStillLoading)
{
	if (!Device->Caps.Compute)
		GTEST_SKIP() << "this device has no reflection probes";

	const std::vector<uint8_t> first = Shoot(*Renderer, Scene, Look());
	Renderer->RefreshProbes();
	EXPECT_EQ(Shoot(*Renderer, Scene, Look()), first);
}

TEST_P(RendererTest, PickingFindsWhatIsUnderThePixel)
{
	const Render::ViewSetup setup = Look();
	for (const char* name : { "Cube", "Ball", "Pane" })
	{
		const World::Entity* entity = Scene.FindByName(name);
		const mat4 view = setup.Camera.Projection(static_cast<float>(Width) / Height) * setup.Camera.View();
		vec4 clip = view * entity->World()[3];

		clip /= clip.w;
		const RHI::Rect area = { static_cast<int>((clip.x * 0.5f + 0.5f) * Width),
			static_cast<int>((0.5f - clip.y * 0.5f) * Height), 1, 1 };
		EXPECT_EQ(Renderer->Pick(Scene, setup, area, true), std::vector{ entity->Id }) << name;
	}
	EXPECT_TRUE(Renderer->Pick(Scene, setup, { 0, 0, 1, 1 }, true).empty());
	EXPECT_GE(Renderer->Pick(Scene, setup, { 0, 0, Width, Height }, true).size(), 5u);
	EXPECT_EQ(Complaints(*Device), "");
}

TEST_P(RendererTest, WhiteBallsVanishInAWhiteFurnace)
{
	World::Scene scene;
	auto* sky = scene.Create("Sky").Add<World::EnvironmentComponent>();

	sky->Sky = static_cast<int>(World::SkyKind::Color);
	sky->HorizonColor = vec3(1.0f);
	sky->SunIntensity = 0.0f;

	constexpr int Metals = 3;
	constexpr int Steps = 6;

	for (int i = 0; i < Metals * Steps; i++)
	{
		const Ref<Material> white = Material::Create();
		white->Id = std::format("white{}", i);
		white->Metallic = static_cast<float>(i / Steps) / (Metals - 1);
		white->Roughness = static_cast<float>(i % Steps) / (Steps - 1);
		scene.Library.Add(white);
		scene.Library.Add(Assets::Shapes::Sphere(std::format("ball{}", i), 0.45f, 24, white->Id));

		World::Entity& entity = scene.Create("Ball");
		entity.SetLocal({ .Position = vec3(i % Steps - 2.5f, i / Steps - 1.0f, 0.0f) });
		entity.Add<World::MeshComponent>()->Mesh = std::format("ball{}", i);
	}
	Render::ViewSetup setup = Look();
	setup.Camera.Position = vec3(0.0f, 0.0f, 4.0f);
	setup.Camera.LookAt(vec3(0.0f));
	setup.Settings.Raw = true;
	setup.Settings.Occlusion = false;
	setup.Settings.Smooth = Render::AntiAliasing::Off;

	std::vector<uint8_t> pixels;
	RHI::Format format;

	ASSERT_TRUE(Renderer->Shoot(scene, setup, pixels, format));
	ASSERT_EQ(format, RHI::Format::RGBA16F);

	float low = FLT_MAX;
	float high = 0.0f;

	for (size_t i = 0; i + 7 < pixels.size(); i += 8)
	{
		uint64_t halves;
		std::memcpy(&halves, pixels.data() + i, 8);
		const vec4 color = glm::unpackHalf4x16(halves);
		low = std::min({ low, color.x, color.y, color.z });
		high = std::max({ high, color.x, color.y, color.z });
	}
	EXPECT_GE(low, 0.98f);
	EXPECT_LE(high, 1.02f);

	EXPECT_EQ(Renderer->Pick(scene, setup, { 0, 0, Width, Height }, true).size(), static_cast<size_t>(Metals * Steps));
	sky->SkyLight = 0.0f;
	scene.Changed(*scene.Of(World::EnvironmentComponent::TypeName)[0]);
	ASSERT_TRUE(Renderer->Shoot(scene, setup, pixels, format));

	size_t dark = 0;
	for (size_t i = 0; i + 7 < pixels.size(); i += 8)
	{
		uint64_t halves;
		std::memcpy(&halves, pixels.data() + i, 8);
		dark += glm::unpackHalf4x16(halves).x < 0.01f;
	}
	EXPECT_GT(dark, Width * Height / 5u);
}

TEST_P(RendererTest, ForgettingGivesEverythingBack)
{
	Shoot(*Renderer, Scene, Look());
	Renderer->Forget();

	const uint32_t textures = Device->Stats.Textures;
	const uint32_t buffers = Device->Stats.Buffers;

	for (int i = 0; i < 5; i++)
	{
		Shoot(*Renderer, Scene, Look());
		Renderer->Forget();
	}
	EXPECT_EQ(Device->Stats.Textures, textures);
	EXPECT_EQ(Device->Stats.Buffers, buffers);
}

TEST(Camera, LooksWhereItIsTold)
{
	Camera camera;
	camera.Position = vec3(1.0f, 2.0f, 3.0f);
	const vec3 target = vec3(4.0f, 1.0f, -2.0f);
	camera.LookAt(target);
	const vec3 forward = glm::normalize(target - camera.Position);
	EXPECT_LT(glm::distance(camera.Forward(), forward), 1e-5f);
	EXPECT_LT(glm::distance(glm::cross(camera.Right(), camera.Up()), -camera.Forward()), 1e-5f);
	EXPECT_NEAR(camera.Right().y, 0.0f, 1e-5f);
	EXPECT_GT(camera.Up().y, 0.0f);

	const vec4 seen = camera.View() * vec4(target, 1.0f);
	EXPECT_LT(glm::distance(vec3(seen), vec3(0.0f, 0.0f, -glm::distance(target, camera.Position))), 1e-4f);

	const auto depth = [&](float distance)
	{
		const vec4 clip = camera.Projection(1.5f) * vec4(0.0f, 0.0f, -distance, 1.0f);
		return clip.z / clip.w;
	};
	EXPECT_NEAR(depth(camera.Near), 1.0f, 1e-4f);
	EXPECT_GT(depth(10.0f), depth(20.0f));
	EXPECT_GE(depth(camera.Far * 0.99f), 0.0f);

	const float edge = std::tan(glm::radians(camera.FieldOfView) * 0.5f);
	const vec4 corner = camera.Projection(1.5f) * vec4(edge * 1.5f, edge, -1.0f, 1.0f);

	EXPECT_NEAR(corner.x / corner.w, 1.0f, 1e-4f);
	EXPECT_NEAR(corner.y / corner.w, 1.0f, 1e-4f);
}

INSTANTIATE_TEST_SUITE_P(, RendererTest, testing::Values(RHI::Api::DX11, RHI::Api::DX9),
	[](const auto& info) { return info.param == RHI::Api::DX11 ? "Warp" : "DX9"; });
