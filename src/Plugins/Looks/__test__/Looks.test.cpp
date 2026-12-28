#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Assets/Shapes.hpp"
#include "Engine/Plugins/Common.hpp"
#include "Engine/Plugins/Manager.hpp"
#include "Engine/Renderer/3D/Look.hpp"
#include "Engine/Renderer/3D/Pass.hpp"
#include "Engine/Renderer/3D/SceneRenderer.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"

using namespace IzEngine;
using Assets::PartSlot;
using Assets::ShaderPart;
using Assets::ShaderParts;

static constexpr uint32_t Width = 256;
static constexpr uint32_t Height = 144;

class LooksTest : public testing::Test
{
protected:
	std::filesystem::path Folder = std::filesystem::temp_directory_path() / "IzEngine.Tests.Looks";
	World::Scene Scene;
	World::EnvironmentComponent* Environment = nullptr;

	void SetUp() override
	{
		std::filesystem::create_directories(Folder);
		PluginManager::Start({ .Folders = { REAL_PLUGINS }, .Cache = Folder / "Cache" });
		ASSERT_TRUE(PluginManager::Load("Looks"));

		const Ref<Assets::Material> stone = Assets::Material::Create();
		stone->Id = "stone";
		stone->Color = vec4(0.8f, 0.5f, 0.3f, 1.0f);
		stone->Roughness = 0.4f;
		Scene.Library.Add(stone);
		Scene.Library.Add(Assets::Shapes::Plane("floor", 20.0f, "stone"));
		Scene.Library.Add(Assets::Shapes::Sphere("ball", 0.8f, 32, "stone"));
		Scene.Create("Floor").Add<World::MeshComponent>()->Mesh = "floor";

		World::Entity& ball = Scene.Create("Ball");
		ball.SetLocal({ .Position = vec3(0.0f, 0.8f, 0.0f) });
		ball.Add<World::MeshComponent>()->Mesh = "ball";
		Environment = Scene.Create("Environment").Add<World::EnvironmentComponent>();
	}

	void TearDown() override
	{
		PluginManager::Stop();
		std::error_code ignored;
		std::filesystem::remove_all(Folder, ignored);
	}

	std::vector<uint8_t> Shoot(Render::SceneRenderer& renderer, const std::string& pipeline)
	{
		Render::ViewSetup setup;
		setup.Width = Width;
		setup.Height = Height;
		setup.Camera.Position = vec3(0.5f, 2.0f, 4.0f);
		setup.Camera.LookAt(vec3(0.0f, 0.6f, 0.0f));

		std::vector<uint8_t> pixels;
		RHI::Format format = RHI::Format::Unknown;
		Environment->Pipeline = pipeline;
		Scene.Changed(*Environment);
		EXPECT_TRUE(renderer.Shoot(Scene, setup, pixels, format)) << pipeline;
		EXPECT_EQ(pixels.size(), size_t(Width) * Height * 4) << pipeline;
		return pixels;
	}

	static size_t Colors(const std::vector<uint8_t>& pixels)
	{
		std::set<uint32_t> colors;
		for (size_t i = 0; i + 3 < pixels.size(); i += 4)
			colors.insert(pixels[i] | pixels[i + 1] << 8 | pixels[i + 2] << 16);
		return colors.size();
	}
};

TEST_F(LooksTest, EveryShaderCompilesForBothModels)
{
	size_t found = 0;
	for (const Registered<ShaderPart>& entry : ShaderParts::All())
	{
		if (entry.Plugin != "Looks")
			continue;

		found++;
		EXPECT_FALSE(entry.Item->Help.empty()) << entry.Item->Name;
		EXPECT_EQ(Render::Look::Fault(*entry.Item, RHI::Api::DX11), "") << entry.Item->Name;
		EXPECT_EQ(Render::Look::Fault(*entry.Item, RHI::Api::DX9), "") << entry.Item->Name;
	}
	EXPECT_EQ(found, 5u);
	EXPECT_TRUE(ShaderParts::Faults().empty());
}

TEST_F(LooksTest, EachLooksLikeNoOther)
{
	const Scope<RHI::Device> device = RHI::Device::Create({ .Api = RHI::Api::DX11, .Software = true, .Debug = true });
	if (!device)
		GTEST_SKIP() << "this machine has no such device";

	Render::SceneRenderer renderer(*device);
	const std::vector<uint8_t> usual = Shoot(renderer, "");
	const std::vector<uint8_t> toon = Shoot(renderer, "Toon");
	const std::vector<uint8_t> retro = Shoot(renderer, "Retro");

	const auto apart = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
	{
		size_t count = 0;
		for (size_t i = 0; i < std::min(a.size(), b.size()); i += 4)
			count += std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) + std::abs(a[i + 2] - b[i + 2]) > 12;
		return count;
	};
	const size_t much = size_t(Width) * Height / 5;
	EXPECT_GT(apart(usual, toon), much);
	EXPECT_GT(apart(usual, retro), much);
	EXPECT_GT(apart(toon, retro), much);

	// Few steps of light, and few colours at all.
	EXPECT_LT(Colors(retro), Colors(usual) / 4);
	EXPECT_EQ(Shoot(renderer, ""), usual);
	EXPECT_TRUE(device->Messages().empty());
}

TEST_F(LooksTest, NothingIsCompiledOnceItIsPrepared)
{
	const Scope<RHI::Device> device = RHI::Device::Create({ .Api = RHI::Api::DX11, .Software = true, .Debug = true });
	if (!device)
		GTEST_SKIP() << "this machine has no such device";

	for (const char* pipeline : { "Toon", "Retro" })
	{
		Render::SceneRenderer renderer(*device);
		RHI::Shaders::SetCache({});
		Environment->Pipeline = pipeline;
		renderer.Prepare(Scene, true);
		const uint32_t before = RHI::Shaders::Translated();
		Shoot(renderer, pipeline);
		EXPECT_EQ(RHI::Shaders::Translated(), before) << pipeline;
	}
}

TEST_F(LooksTest, UnloadedTheSceneLooksAsUsual)
{
	const Scope<RHI::Device> device = RHI::Device::Create({ .Api = RHI::Api::DX11, .Software = true, .Debug = true });
	if (!device)
		GTEST_SKIP() << "this machine has no such device";

	Render::SceneRenderer renderer(*device);
	const std::vector<uint8_t> usual = Shoot(renderer, "");
	EXPECT_NE(Shoot(renderer, "Toon"), usual);

	PluginManager::Unload("Looks");
	EXPECT_FALSE(ShaderParts::Find(PartSlot::Lighting, "Toon"));
	EXPECT_EQ(Shoot(renderer, "Toon"), usual);
}
