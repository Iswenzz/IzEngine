#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Plugins/Common.hpp"
#include "Engine/Plugins/Manager.hpp"
#include "Engine/Renderer/Scene/DrawScene.hpp"

#include <random>

using namespace IzEngine;
using nlohmann::json;

constexpr float Half = 0.70710678f;

class Maker
{
public:
	json File = { { "asset", { { "version", "2.0" } } }, { "accessors", json::array() },
		{ "bufferViews", json::array() } };
	std::string Bytes;

	template <typename T>
	int Add(const std::vector<T>& values, const char* type, int component, size_t each)
	{
		while (Bytes.size() % 4)
			Bytes.push_back(0);

		const size_t bytes = values.size() * sizeof(T);
		File["bufferViews"].push_back({ { "buffer", 0 }, { "byteOffset", Bytes.size() }, { "byteLength", bytes } });
		File["accessors"].push_back({ { "bufferView", File["bufferViews"].size() - 1 }, { "componentType", component },
			{ "count", values.size() / each }, { "type", type } });
		Bytes.append(reinterpret_cast<const char*>(values.data()), bytes);
		return static_cast<int>(File["accessors"].size()) - 1;
	}

	int Floats(const std::vector<float>& values, const char* type, size_t each)
	{
		return Add(values, type, 5126, each);
	}

	std::string Glb() const
	{
		json file = File;
		file["buffers"] = json::array({ { { "byteLength", Bytes.size() } } });
		std::string text = file.dump();
		text.resize((text.size() + 3) / 4 * 4, ' ');
		std::string data = Bytes;
		data.resize((data.size() + 3) / 4 * 4, '\0');
		std::string out;
		const auto word = [&](uint32_t value) { out.append(reinterpret_cast<const char*>(&value), 4); };

		word(0x46546C67);
		word(2);
		word(static_cast<uint32_t>(12 + 8 + text.size() + 8 + data.size()));
		word(static_cast<uint32_t>(text.size()));
		word(0x4E4F534A);
		out += text;
		word(static_cast<uint32_t>(data.size()));
		word(0x004E4942);
		return out + data;
	}
};

static std::string Base64(const std::string& bytes)
{
	static constexpr char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string out;

	for (size_t i = 0; i < bytes.size(); i += 3)
	{
		uint32_t value = 0;
		for (size_t k = 0; k < 3; k++)
			value = value << 8 | (i + k < bytes.size() ? static_cast<uint8_t>(bytes[i + k]) : 0);

		for (size_t k = 0; k < 4; k++)
			out.push_back(k <= bytes.size() - i ? letters[value >> (18 - k * 6) & 63] : '=');
	}
	return out;
}

static Maker Bending()
{
	Maker maker;
	const int positions = maker.Floats({ 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0, 0, 2, 0, 1, 2, 0 }, "VEC3", 3);
	const int coordinates = maker.Floats({ 0, 0, 1, 0, 0, .5f, 1, .5f, 0, 1, 1, 1 }, "VEC2", 2);
	const int indices = maker.Add<uint16_t>({ 0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5 }, "SCALAR", 5123, 1);
	const int joints =
		maker.Add<uint8_t>({ 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 }, "VEC4", 5121, 4);
	std::vector<float> weights;

	for (int i = 0; i < 6; i++)
		weights.insert(weights.end(), { 1, 0, 0, 0 });

	const int weight = maker.Floats(weights, "VEC4", 4);
	const int binds = maker.Floats(
		{ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1 }, "MAT4",
		16);
	const int times = maker.Floats({ 0, 1 }, "SCALAR", 1);
	const int turns = maker.Floats({ 0, 0, 0, 1, 0, 0, Half, Half }, "VEC4", 4);

	maker.File["meshes"] = json::parse("[{\"name\":\"Strip\",\"primitives\":[{}]}]");
	maker.File["meshes"][0]["primitives"][0] = { { "indices", indices },
		{ "attributes",
			{ { "POSITION", positions }, { "TEXCOORD_0", coordinates }, { "JOINTS_0", joints },
				{ "WEIGHTS_0", weight } } } };
	maker.File["skins"] = json::array({ { { "joints", { 1, 2 } }, { "inverseBindMatrices", binds } } });
	maker.File["nodes"] = json::array({ { { "name", "Body" }, { "mesh", 0 }, { "skin", 0 } },
		{ { "name", "Hip" }, { "children", { 2 } } }, { { "name", "Knee" }, { "translation", { 0, 1, 0 } } } });
	maker.File["scenes"] = json::array({ { { "nodes", { 0, 1 } } } });
	maker.File["scene"] = 0;

	json sampler = { { "input", times }, { "output", turns } };
	json channel = { { "sampler", 0 }, { "target", { { "node", 2 }, { "path", "rotation" } } } };

	maker.File["animations"] = json::array(
		{ { { "name", "Bend" }, { "samplers", json::array({ sampler }) }, { "channels", json::array({ channel }) } } });
	return maker;
}

class GLTFTest : public testing::Test
{
protected:
	std::filesystem::path Folder = std::filesystem::temp_directory_path() / "IzEngine.Tests.GLTF";

	void SetUp() override
	{
		std::filesystem::create_directories(Folder);
		PluginManager::Start({ .Folders = { REAL_PLUGINS }, .Cache = Folder / "Cache" });
		ASSERT_TRUE(PluginManager::Load("GLTF"));
	}

	void TearDown() override
	{
		PluginManager::Stop();
		std::error_code ignored;
		std::filesystem::remove_all(Folder, ignored);
	}

	std::string Write(const std::string& name, const std::string& bytes) const
	{
		const std::filesystem::path path = Folder / name;
		std::ofstream(path, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
		return path.string();
	}

	static std::string Import(const std::string& path, World::Scene& scene, json options = json::object())
	{
		const ImportRequest request = { .Path = path, .Options = std::move(options), .Prefix = "s1" };
		const Ref<Job> job = Jobs::Start({ .Name = "Import",
			.Plugins = { "GLTF" },
			.Work = [&](JobContext& context) { Registry::Find<Importer>("gltf")->Import(request, scene, context); } });

		Jobs::Wait(job);
		return job->Error();
	}
};

TEST_F(GLTFTest, ASkinBendsAsItsJointsDo)
{
	World::Scene scene;
	ASSERT_EQ(Import(Write("bend.glb", Bending().Glb()), scene), "");
	const std::vector<std::string> meshes = scene.Library.Ids("Mesh");
	ASSERT_EQ(meshes.size(), 1u);
	const Ref<Assets::Mesh> mesh = scene.Library.FindMesh(meshes[0]);
	std::string error;

	ASSERT_TRUE(mesh->Validate(error)) << error;
	ASSERT_EQ(mesh->Animations.size(), 1u);
	EXPECT_EQ(mesh->Animations[0].Name, "Bend");
	EXPECT_FLOAT_EQ(mesh->Animations[0].Duration, 1.0f);

	std::vector<mat4> pose;
	std::vector<Assets::Vertex> vertices;
	const auto highest = [&](float time)
	{
		Render::Animator::Pose(*mesh, 0, time, pose);
		Render::Animator::Bend(*mesh, pose, vertices);

		Assets::Bounds box;
		for (const Assets::Vertex& vertex : vertices)
			Assets::BoundsMath::Add(box, vertex.Position);
		return box;
	};
	const Assets::Bounds rest = highest(0.0f);

	EXPECT_NEAR(rest.Max.y, 2.0f, 1e-4f);
	EXPECT_NEAR(rest.Min.x, 0.0f, 1e-4f);

	const Assets::Bounds half = highest(0.5f);
	EXPECT_NEAR(half.Max.y, 1.0f + std::sqrt(2.0f), 1e-3f);
	EXPECT_NEAR(half.Min.x, -Half, 1e-3f);

	const Assets::Bounds end = highest(0.9999f);
	EXPECT_NEAR(end.Min.x, -1.0f, 1e-3f);
	EXPECT_NEAR(end.Max.y, 2.0f, 1e-3f);
}

TEST_F(GLTFTest, ASkinWithoutAnimationsIsPosed)
{
	Maker maker = Bending();
	maker.File.erase("animations");
	maker.File["nodes"][2]["rotation"] = { 0, 0, Half, Half };

	World::Scene scene;
	ASSERT_EQ(Import(Write("posed.glb", maker.Glb()), scene), "");
	const std::vector<std::string> meshes = scene.Library.Ids("Mesh");
	ASSERT_EQ(meshes.size(), 1u);
	const Ref<Assets::Mesh> mesh = scene.Library.FindMesh(meshes[0]);
	EXPECT_NEAR(mesh->Box.Min.x, -1.0f, 1e-4f);
	EXPECT_NEAR(mesh->Box.Max.y, 2.0f, 1e-4f);

	Assets::Bounds box;
	for (const Assets::Vertex& vertex : mesh->Vertices)
	{
		Assets::BoundsMath::Add(box, vertex.Position);
		EXPECT_NEAR(glm::length(vertex.Normal), 1.0f, 1e-4f);
	}
	EXPECT_EQ(box.Min, mesh->Box.Min);
	EXPECT_TRUE(mesh->Skin.empty());
}

TEST_F(GLTFTest, WhatHangsOnAPosedJointGoesWithIt)
{
	Maker maker = Bending();
	maker.File.erase("animations");
	maker.File["nodes"][2]["rotation"] = { 0, 0, Half, Half };

	json helmet = maker.File["meshes"][0];
	helmet["primitives"][0]["attributes"].erase("JOINTS_0");
	helmet["primitives"][0]["attributes"].erase("WEIGHTS_0");
	maker.File["meshes"].push_back(helmet);
	maker.File["nodes"][2]["mesh"] = 1;

	World::Scene scene;
	ASSERT_EQ(Import(Write("helmet.glb", maker.Glb()), scene), "");
	const std::vector<std::string> meshes = scene.Library.Ids("Mesh");
	ASSERT_EQ(meshes.size(), 1u);
	const Ref<Assets::Mesh> mesh = scene.Library.FindMesh(meshes[0]);
	EXPECT_NEAR(mesh->Box.Min.x, -2.0f, 1e-4f);
	EXPECT_NEAR(mesh->Box.Max.y, 2.0f, 1e-4f);
}

TEST_F(GLTFTest, BuffersComeFromAnywhereAllowed)
{
	const Maker maker = Bending();
	json file = maker.File;

	file["buffers"] = json::array({ { { "byteLength", maker.Bytes.size() },
		{ "uri", "data:application/octet-stream;base64," + Base64(maker.Bytes) } } });
	World::Scene inside;
	EXPECT_EQ(Import(Write("inside.gltf", file.dump()), inside), "");
	EXPECT_EQ(inside.Library.Ids("Mesh").size(), 1u);
	Write("some data.bin", maker.Bytes);
	file["buffers"][0]["uri"] = "some%20data.bin";

	World::Scene beside;
	EXPECT_EQ(Import(Write("beside.gltf", file.dump()), beside), "");
	EXPECT_EQ(beside.Library.Ids("Mesh").size(), 1u);

	for (const char* uri : { "missing.bin", "https://example.com/a.bin", "//server/share/a.bin", "C:/Windows/win.ini",
			 "file:///C:/Windows/win.ini" })
	{
		file["buffers"][0]["uri"] = uri;
		World::Scene scene;
		EXPECT_NE(Import(Write("outside.gltf", file.dump()), scene), "") << uri;
	}
}

TEST_F(GLTFTest, MaterialsLampsAndCamerasArrive)
{
	Maker maker = Bending();
	maker.File["extensionsUsed"] = { "KHR_lights_punctual", "KHR_texture_transform" };
	maker.File["materials"] = json::parse(R"([{"name":"Brass","doubleSided":true,"alphaMode":"MASK","alphaCutoff":0.25,
		"emissiveFactor":[0.5,0,0],"pbrMetallicRoughness":{"baseColorFactor":[0.2140,1,0,1],"metallicFactor":0.75,"roughnessFactor":0.4}}])");
	maker.File["meshes"][0]["primitives"][0]["material"] = 0;
	maker.File["extensions"] = json::parse(R"({"KHR_lights_punctual":{"lights":[
		{"type":"spot","color":[1,1,1],"intensity":31.4159265,"range":7,"spot":{"innerConeAngle":0.2,"outerConeAngle":0.5}}]}})");
	maker.File["nodes"].push_back(
		json::parse(R"({"name":"Spot","translation":[1,2,3],"extensions":{"KHR_lights_punctual":{"light":0}}})"));
	maker.File["cameras"] =
		json::parse(R"([{"type":"perspective","perspective":{"yfov":0.7853982,"znear":0.5,"zfar":90}}])");
	maker.File["nodes"].push_back(json::parse(R"({"name":"Eye","camera":0})"));
	maker.File["scenes"][0]["nodes"] = { 0, 1, 3, 4 };

	World::Scene scene;
	ASSERT_EQ(Import(Write("things.glb", maker.Glb()), scene), "");
	const std::vector<std::string> materials = scene.Library.Ids("Material");
	ASSERT_EQ(materials.size(), 1u);
	const Ref<Assets::Material> brass = scene.Library.FindMaterial(materials[0]);
	EXPECT_EQ(brass->Name, "Brass");
	EXPECT_TRUE(brass->TwoSided);
	EXPECT_FLOAT_EQ(brass->AlphaCutoff, 0.25f);
	EXPECT_FLOAT_EQ(brass->Metallic, 0.75f);
	EXPECT_FLOAT_EQ(brass->Roughness, 0.4f);
	EXPECT_NEAR(brass->Color.x, 0.496f, 1e-3f);

	const World::Entity* spot = scene.FindByName("Spot");
	ASSERT_TRUE(spot);
	const auto* light = spot->Get<World::LightComponent>();
	ASSERT_TRUE(light);
	EXPECT_NEAR(light->Intensity, 10.0f, 1e-3f);
	EXPECT_FLOAT_EQ(light->Range, 7.0f);
	EXPECT_NEAR(spot->World()[3].z, 3.0f, 1e-5f);
	ASSERT_TRUE(scene.FindByName("Eye"));

	const auto* camera = scene.FindByName("Eye")->Get<World::CameraComponent>();
	ASSERT_TRUE(camera);
	EXPECT_NEAR(camera->FieldOfView, 45.0f, 1e-3f);
}

TEST_F(GLTFTest, ThePicturesOfAMaterialFollowItsColour)
{
	Maker maker = Bending();
	maker.File["extensionsUsed"] = { "KHR_materials_specular" };
	maker.File["images"] = json::parse(
		R"([{"uri":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg=="}])");
	maker.File["samplers"] = json::parse(R"([{"wrapS":33071,"wrapT":33648,"magFilter":9728},{"wrapS":10497}])");
	maker.File["textures"] = json::parse(R"([{"source":0,"sampler":0},{"source":0,"sampler":1}])");
	maker.File["materials"] = json::parse(R"([{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}},
		"normalTexture":{"index":1},"occlusionTexture":{"index":0,"texCoord":1},
		"extensions":{"KHR_materials_specular":{"specularColorFactor":[1,0,0]}}},
		{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}},"occlusionTexture":{"index":0}}])");

	json second = maker.File["meshes"][0]["primitives"][0];
	maker.File["meshes"][0]["primitives"][0]["material"] = 0;
	second["material"] = 1;
	maker.File["meshes"][0]["primitives"].push_back(second);

	World::Scene scene;
	ASSERT_EQ(Import(Write("pictures.glb", maker.Glb()), scene), "");
	const Ref<Assets::Material> apart = scene.Library.FindMaterial("s1/material/Material 0");
	const Ref<Assets::Material> alike = scene.Library.FindMaterial("s1/material/Material 1");

	ASSERT_TRUE(apart && alike);
	EXPECT_FALSE(apart->NormalMap.empty());
	EXPECT_EQ(apart->WrapU, static_cast<int>(Assets::Wrap::Clamp));
	EXPECT_EQ(apart->WrapV, static_cast<int>(Assets::Wrap::Mirror));
	EXPECT_TRUE(apart->PointSampled);
	EXPECT_EQ(apart->OcclusionStrength, 0.0f);
	EXPECT_EQ(alike->OcclusionStrength, 1.0f);
	EXPECT_FALSE(alike->SurfaceMap.empty());

	const std::vector<std::string> reports = scene.Library.Ids("Attachment");
	ASSERT_EQ(reports.size(), 1u);
	const std::string warnings = scene.Library.FindAttachment(reports[0])->Info["Warnings"].dump();
	for (const char* said : { "repeat like the first", "does not lie on the model like its colour", "reflections" })
		EXPECT_NE(warnings.find(said), std::string::npos) << said << " in " << warnings;
}

TEST_F(GLTFTest, SparseRowsAreFoundWhateverTheirValuesMean)
{
	Maker maker = Bending();
	json& attributes = maker.File["meshes"][0]["primitives"][0]["attributes"];
	const size_t count = maker.File["accessors"][attributes["POSITION"].get<size_t>()]["count"];
	const int spots = maker.Add(std::vector<uint8_t>(count * 2, 0), "VEC2", 5121, 2);
	const int rows = maker.Add(std::vector<uint8_t>{ 2 }, "SCALAR", 5121, 1);
	const int news = maker.Add(std::vector<uint8_t>{ 255, 51 }, "VEC2", 5121, 2);
	json& accessors = maker.File["accessors"];
	const json indices = { { "bufferView", accessors[rows]["bufferView"] }, { "componentType", 5121 } };
	const json values = { { "bufferView", accessors[news]["bufferView"] } };

	accessors[spots]["normalized"] = true;
	accessors[spots]["sparse"] = { { "count", 1 }, { "indices", indices }, { "values", values } };
	attributes["TEXCOORD_0"] = spots;

	World::Scene scene;
	ASSERT_EQ(Import(Write("sparse.glb", maker.Glb()), scene), "");
	const Ref<Assets::Mesh> mesh = scene.Library.FindMesh(scene.Library.Ids("Mesh").at(0));
	ASSERT_EQ(mesh->Vertices.size(), 12u);
	EXPECT_EQ(mesh->Vertices[0].UV, vec2(0.0f));
	EXPECT_NEAR(mesh->Vertices[2].UV.x, 1.0f, 1e-5f);
	EXPECT_NEAR(mesh->Vertices[2].UV.y, 0.2f, 1e-5f);
}

TEST_F(GLTFTest, FilesThatLieAreRefused)
{
	const std::vector<std::pair<const char*, std::function<void(json&)>>> lies = {
		{ "count past the buffer", [](json& file) { file["accessors"][0]["count"] = 100000; } },
		{ "count that overflows", [](json& file) { file["accessors"][0]["count"] = 0x7FFFFFFFFFFFFFFFll; } },
		{ "negative count", [](json& file) { file["accessors"][0]["count"] = -1; } },
		{ "view past the buffer", [](json& file) { file["bufferViews"][0]["byteOffset"] = 1 << 30; } },
		{ "negative offset", [](json& file) { file["accessors"][0]["byteOffset"] = -4; } },
		{ "missing accessor", [](json& file) { file["meshes"][0]["primitives"][0]["indices"] = 99; } },
		{ "odd component", [](json& file) { file["accessors"][0]["componentType"] = 1; } },
		{ "odd type", [](json& file) { file["accessors"][0]["type"] = "VEC9"; } },
		{ "node that is its own child", [](json& file) { file["nodes"][2]["children"] = { 1 }; } },
		{ "joint that does not exist", [](json& file) { file["skins"][0]["joints"][1] = 50; } },
		{ "words for numbers", [](json& file) { file["accessors"][0]["count"] = "many"; } },
		{ "list for an object", [](json& file) { file["nodes"][0] = json::array(); } },
		{ "newer version",
			[](json& file)
			{
				file["asset"]["version"] = "3.0";
				file["asset"]["minVersion"] = "3.0";
			} },
		{ "unknown demand", [](json& file) { file["extensionsRequired"] = { "KHR_draco_mesh_compression" }; } },
	};
	for (const auto& [name, lie] : lies)
	{
		Maker maker = Bending();
		lie(maker.File);
		World::Scene scene;
		EXPECT_NE(Import(Write("lie.glb", maker.Glb()), scene), "") << name;
	}
	World::Scene scene;
	EXPECT_NE(Import((Folder / "nowhere.glb").string(), scene), "");
	EXPECT_NE(Import(Write("empty.glb", ""), scene), "");
}

TEST_F(GLTFTest, DamagedFilesNeverGiveABrokenMesh)
{
	const std::string good = Bending().Glb();
	std::mt19937 random(17);
	int refused = 0;

	for (int i = 0; i < 400; i++)
	{
		std::string bytes = good;
		if (i % 4 == 0)
			bytes.resize(random() % bytes.size());

		for (int k = 0; k < 3 && !bytes.empty(); k++)
			bytes[random() % bytes.size()] = static_cast<char>(random());

		World::Scene scene;
		refused += !Import(Write("damaged.glb", bytes), scene).empty();
		for (const std::string& id : scene.Library.Ids("Mesh"))
		{
			std::string error;
			EXPECT_TRUE(scene.Library.FindMesh(id)->Validate(error)) << error;
		}
	}
	EXPECT_GT(refused, 100);
	EXPECT_LT(refused, 400);
}

TEST_F(GLTFTest, TheSamplesOpen)
{
	int count = 0;
	for (const auto& entry : std::filesystem::directory_iterator(TEST_SCENES))
	{
		if (entry.path().extension() != ".glb")
			continue;

		World::Scene scene;
		EXPECT_EQ(Import(entry.path().string(), scene), "") << entry.path();
		EXPECT_GT(scene.Count(), 1u) << entry.path();
		EXPECT_TRUE(Assets::BoundsMath::Valid(scene.Bounds())) << entry.path();
		count++;
	}
	EXPECT_GE(count, 6);
}
