#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/Images.hpp"
#include "Engine/Plugins/Manager.hpp"
#include "Engine/Plugins/Scene.hpp"

using namespace IzEngine;

struct MediaTest : testing::Test
{
	const std::filesystem::path Home = std::filesystem::temp_directory_path() / "IzEngine.Media";

	void SetUp() override
	{
		std::filesystem::remove_all(Home);
		std::filesystem::create_directories(Home);
		PluginManager::Start({ .Folders = { std::string(REAL_PLUGINS) + "/Media" }, .Cache = Home / "Cache" });
		PluginManager::LoadAll();
	}

	void TearDown() override
	{
		PluginManager::Stop();
		std::filesystem::remove_all(Home);
	}

	Ref<World::Scene> Open(const std::string& name) const
	{
		Importer* importer = Importer::For(Home / name);
		if (!importer)
			throw std::runtime_error("nobody opens it");

		const Ref<World::Scene> scene = CreateRef<World::Scene>();
		JobContext job;
		importer->Import({ .Path = (Home / name).string(), .Prefix = "s1" }, *scene, job);
		return scene;
	}
};

TEST_F(MediaTest, APictureHangsAsWideAsItIs)
{
	std::string error;
	const std::vector<uint8_t> pixels(size_t(8) * 4 * 4, 200);
	ASSERT_TRUE(Assets::Images::SavePng(Home / "Sign.png", pixels, 8, 4, error)) << error;

	const Ref<World::Scene> scene = Open("Sign.png");
	ASSERT_EQ(scene->Count(), 1u);
	const Assets::Bounds box = scene->Bounds();
	EXPECT_NEAR(box.Max.x - box.Min.x, 2.0f, 1e-4f);
	EXPECT_NEAR(box.Max.y - box.Min.y, 1.0f, 1e-4f);
	EXPECT_NEAR(box.Min.y, 0.0f, 1e-4f);
	EXPECT_TRUE(scene->Library.FindMaterial("s1/material/Sign"));
	EXPECT_EQ(scene->Library.FindTexture("s1/texture/Sign")->Width, 8u);
}

TEST_F(MediaTest, ASkyBringsItsSunAlong)
{
	constexpr uint32_t height = 256;
	std::ofstream file(Home / "Noon.hdr", std::ios::binary);
	file << "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 256 +X 512\n";
	for (uint32_t y = 0; y < height; y++)
	{
		// A half with one more in the exponent, and a sun of 128 times 256 straight ahead.
		for (uint32_t x = 0; x < height * 2; x++)
		{
			const bool sun = std::hypot(static_cast<float>(x) - 256.0f, static_cast<float>(y) - 80.0f) < 1.5f;
			const char pixel[] = { '\x80', '\x80', '\x80', sun ? '\x90' : '\x80' };
			file.write(pixel, 4);
		}
	}
	file.close();

	const Ref<World::Scene> scene = Open("Noon.hdr");
	const World::EnvironmentComponent& sky = *scene->Environment();
	EXPECT_EQ(sky.Sky, static_cast<int>(World::SkyKind::Cube));
	ASSERT_TRUE(scene->Library.FindTexture(sky.SkyMap));
	EXPECT_EQ(scene->Library.FindTexture(sky.SkyMap)->Shape, RHI::TextureKind::Cube);
	EXPECT_GT(sky.SunIntensity, 1.0f);
	EXPECT_NEAR(glm::normalize(sky.SunDirection).x, 0.0f, 0.01f);
	EXPECT_LT(sky.SunDirection.z, -0.5f);
	EXPECT_GT(sky.SunDirection.y, 0.4f);

	std::ofstream(Home / "Broken.hdr") << "nothing";
	EXPECT_THROW((void)Open("Broken.hdr"), std::runtime_error);
}

#ifdef TEST_AUDIO
TEST_F(MediaTest, ASoundIsHeardFromItsEntity)
{
	constexpr uint32_t rate = 8000;
	const uint32_t header[] = { 0x46464952, 36 + rate, 0x45564157, 0x20746D66, 16, 0x00010001, rate, rate * 2,
		0x00100002, 0x61746164, rate };
	std::ofstream file(Home / "Bell.WAV", std::ios::binary);
	file.write(reinterpret_cast<const char*>(header), sizeof(header)) << std::string(rate, '\1');
	file.close();

	const Ref<World::Scene> scene = Open("Bell.WAV");
	const auto* sound = scene->FindByName("Bell")->Get<World::SoundComponent>();
	EXPECT_EQ(sound->Sound, "s1/sound/Bell");
	EXPECT_EQ(scene->Library.FindSound(sound->Sound)->Format, "wav");
}

TEST_F(MediaTest, WhatIsNoSoundIsRefused)
{
	std::ofstream(Home / "Text.mp3") << std::string(4000, 'x');
	EXPECT_THROW(Open("Text.mp3"), std::runtime_error);
	EXPECT_THROW(Open("Missing.ogg"), std::runtime_error);
}
#endif
