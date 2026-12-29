#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Core/IO/Zip.hpp"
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

TEST(ShaderPart, TellsWhatItIsAndWhatItTakes)
{
	ShaderPart part;
	std::string error;
	ASSERT_TRUE(ShaderParts::Parse("Stripes", Stripes, part, error)) << error;
	EXPECT_EQ(part.Slot, PartSlot::Surface);
	EXPECT_EQ(part.Help, "Stripes from top to bottom. Two colours take turns.");
	EXPECT_EQ(part.Functions, std::vector<std::string>{ "Read" });
	EXPECT_FALSE(part.Moving);
	ASSERT_EQ(part.Parameters.size(), 5u);

	const Parameter& width = part.Parameters[0];
	EXPECT_EQ(width.About.Name, "Width");
	EXPECT_EQ(width.About.Type, PropertyType::Float);
	EXPECT_FLOAT_EQ(width.About.Min, 0.01f);
	EXPECT_FLOAT_EQ(width.About.Max, 4.0f);
	EXPECT_EQ(width.About.Help, "How wide one is, in metres");
	EXPECT_FLOAT_EQ(width.Default.get<float>(), 0.25f);

	EXPECT_EQ(part.Parameters[1].About.Type, PropertyType::Color);
	EXPECT_EQ(part.Parameters[1].Default, json({ 1.0f, 0.0f, 0.5f }));
	EXPECT_EQ(part.Parameters[2].Default, json(false));
	EXPECT_EQ(part.Parameters[3].Default, json(2));
	EXPECT_EQ(part.Parameters[4].About.Asset, "Texture");
}

TEST(ShaderPart, WhatTheEngineCannotUseIsRefusedWithAReason)
{
	const auto refused = [](const std::string& name, const std::string& text)
	{
		ShaderPart part;
		std::string error;
		EXPECT_FALSE(ShaderParts::Parse(name, text, part, error)) << text;
		return error;
	};
	const std::string tone = "float3 Curve(float3 color) { return color; }\n";
	EXPECT_NE(refused("two words", tone).find("cannot name"), std::string::npos);
	EXPECT_NE(refused("2nd", tone).find("cannot name"), std::string::npos);
	EXPECT_NE(refused("Empty", "float Helper(float x) { return x; }\n").find("none of the functions"),
		std::string::npos);
	EXPECT_NE(refused("Both", tone + "float3 Apply(float3 color, float2 uv) { return color; }\n").find("one file"),
		std::string::npos);
	EXPECT_NE(refused("Type", "uniform matrix Turn;\n" + tone).find("matrix"), std::string::npos);
	EXPECT_NE(refused("Line", "uniform float A, B;\n" + tone).find("no uniform"), std::string::npos);
}

TEST(ShaderPart, KnowsWhetherItMovesByItself)
{
	const auto moves = [](const std::string& body)
	{
		ShaderPart part;
		std::string error;
		EXPECT_TRUE(ShaderParts::Parse("Move",
			"void Move(inout float3 world, inout float3 normal, VertexInput input, float time)\n{\n" + body + "}\n",
			part, error))
			<< error;
		return part.Moving;
	};
	EXPECT_TRUE(moves("\tworld.y += sin(time);\n"));
	EXPECT_FALSE(moves("\tworld.y += 1.0;\n"));
}

TEST(ShaderPart, AFolderIsReadAgainWhenItChanges)
{
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / "IzEngine.Tests.Parts";
	std::filesystem::remove_all(folder);
	std::filesystem::create_directories(folder);

	auto time = std::filesystem::file_time_type::clock::now();
	const auto write = [&](const char* name, const std::string& text)
	{
		std::ofstream(folder / name, std::ios::binary) << text;
		std::filesystem::last_write_time(folder / name, time += std::chrono::seconds(2));
	};
	write("Night.hlsli", "// Dark.\r\nfloat3 Curve(float3 color) { return color * 0.1; }\r\n");
	write("Shared.hlsli", "float Half(float x) { return x * 0.5; }\n");
	write("Readme.txt", "float3 Curve(float3 color) { return color; }\n");
	EXPECT_EQ(ShaderParts::Load("Test", folder), 2);

	const ShaderPart* night = ShaderParts::Find(PartSlot::Tone, "Night");
	ASSERT_TRUE(night);
	EXPECT_EQ(night->Help, "Dark.");
	EXPECT_FALSE(ShaderParts::Find(PartSlot::Effect, "Night"));
	EXPECT_TRUE(std::ranges::contains(ShaderParts::Names(PartSlot::Tone), "Night"));
	EXPECT_TRUE(std::ranges::contains(ShaderParts::Names(PartSlot::Tone), "Filmic"));
	EXPECT_NE(RHI::Shaders::Source("Shared.hlsli").find("Half"), std::string::npos);

	const uint32_t version = Registry::Version();
	EXPECT_FALSE(ShaderParts::Refresh());
	EXPECT_EQ(Registry::Version(), version);

	write("Night.hlsli",
		"float3 Curve(float3 color) { return color.nonsense(; }\nfloat3 Apply(float3 c, float2 uv) { }\n");
	EXPECT_TRUE(ShaderParts::Refresh());
	EXPECT_FALSE(ShaderParts::Find(PartSlot::Tone, "Night"));
	EXPECT_TRUE(ShaderParts::Faults().contains("Night.hlsli"));

	write("Night.hlsli", "float3 Apply(float3 color, float2 uv) { return color; }\n");
	EXPECT_TRUE(ShaderParts::Refresh());
	EXPECT_TRUE(ShaderParts::Find(PartSlot::Effect, "Night"));
	EXPECT_FALSE(ShaderParts::Faults().contains("Night.hlsli"));

	std::filesystem::remove(folder / "Night.hlsli");
	EXPECT_TRUE(ShaderParts::Refresh());
	EXPECT_FALSE(ShaderParts::Find(PartSlot::Effect, "Night"));

	ShaderParts::Unload("Test");
	EXPECT_TRUE(RHI::Shaders::Source("Shared.hlsli").empty());
	std::filesystem::remove_all(folder);
}

TEST(ShaderPart, AnArchiveStandsInForItsFolder)
{
	const std::filesystem::path home = std::filesystem::temp_directory_path() / "IzEngine.Tests.Packed";
	std::filesystem::remove_all(home);
	std::filesystem::create_directories(home);

	auto time = std::filesystem::file_time_type::clock::now();
	const auto pack = [&](std::initializer_list<std::pair<const char*, std::string>> shaders)
	{
		std::vector<File> files;
		for (const auto& [name, text] : shaders)
			files.push_back({ .Path = name, .Data = { text.begin(), text.end() } });
		ASSERT_TRUE(Zip::Write(home / "shaders.zip", files));
		std::filesystem::last_write_time(home / "shaders.zip", time += std::chrono::seconds(2));
	};
	pack({ { "Shaders/Night.hlsli", "// Dark.\nfloat3 Curve(float3 color) { return color * 0.1; }\n" },
		{ "Shaders/Shared.hlsli", "float Half(float x) { return x * 0.5; }\n" }, { "Shaders/Readme.txt", "None" } });
	EXPECT_EQ(ShaderParts::Load("Test", home / "Shaders"), 2);
	ASSERT_TRUE(ShaderParts::Find(PartSlot::Tone, "Night"));
	EXPECT_EQ(ShaderParts::Find(PartSlot::Tone, "Night")->Help, "Dark.");
	EXPECT_NE(RHI::Shaders::Source("Shared.hlsli").find("Half"), std::string::npos);
	EXPECT_FALSE(ShaderParts::Refresh());

	std::filesystem::create_directories(home / "Shaders");
	std::ofstream(home / "Shaders" / "Night.hlsli") << "// Loose.\nfloat3 Curve(float3 color) { return color; }\n";
	EXPECT_TRUE(ShaderParts::Refresh());
	EXPECT_EQ(ShaderParts::Find(PartSlot::Tone, "Night")->Help, "Loose.");

	std::filesystem::remove_all(home / "Shaders");
	EXPECT_TRUE(ShaderParts::Refresh());
	EXPECT_EQ(ShaderParts::Find(PartSlot::Tone, "Night")->Help, "Dark.");

	pack({ { "Shaders/Shared.hlsli", "float Third(float x) { return x / 3.0; }\n" } });
	EXPECT_TRUE(ShaderParts::Refresh());
	EXPECT_FALSE(ShaderParts::Find(PartSlot::Tone, "Night"));
	EXPECT_NE(RHI::Shaders::Source("Shared.hlsli").find("Third"), std::string::npos);

	std::filesystem::remove(home / "shaders.zip");
	EXPECT_TRUE(ShaderParts::Refresh());
	EXPECT_TRUE(RHI::Shaders::Source("Shared.hlsli").empty());

	ShaderParts::Unload("Test");
	std::filesystem::remove_all(home);
}

TEST(ShaderPart, APluginsStandsInForTheEngines)
{
	const std::string own = ShaderParts::Find(PartSlot::Tone, "Linear")->Text;
	std::string error;
	ASSERT_TRUE(ShaderParts::Add("Test", "Linear", "float3 Curve(float3 color) { return 0.0; }\n", error)) << error;
	EXPECT_NE(ShaderParts::Find(PartSlot::Tone, "Linear")->Text, own);
	EXPECT_EQ(std::ranges::count(ShaderParts::Names(PartSlot::Tone), "Linear"), 1);

	Registry::RemovePlugin("Test");
	EXPECT_EQ(ShaderParts::Find(PartSlot::Tone, "Linear")->Text, own);
}
