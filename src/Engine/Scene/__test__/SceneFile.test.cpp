#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Scene/Scene.hpp"

#include <random>

using namespace IzEngine::World;
using nlohmann::json;

static void Fill(Scene& scene)
{
	scene.Name = "Sample";
	scene.Sources.push_back({ "s1", "gltf", "models/a.glb", { { "Scene", 1 } } });
	scene.MaterialEdits["s1/material/Stone"] = { { "Roughness", 0.4 }, { "Color", { 0.1, 0.2, 0.3, 1.0 } } };

	Entity& root = scene.Create("Root");
	root.SetLocal({ vec3(0.1f, -1e-7f, 3e8f), glm::normalize(glm::quat(0.3f, 0.1f, -0.7f, 0.2f)),
		vec3(1.0f, -2.0f, 1.0f / 3.0f) });
	Entity& child = scene.Create("Child \xC3\xA9 \"quoted\"\n", &root);
	child.Visible = false;
	child.Locked = true;

	auto* light = child.Add<LightComponent>();
	light->Kind = 1;
	light->Color = vec3(0.1f, 0.7f, 1.0f);
	light->Range = 1.0f / 3.0f;
	scene.Create("Second child", &root).Add<DataComponent>()->Values = { { "classname", "info_player" },
		{ "angle", "90" } };

	Entity& sky = scene.Create("Sky");
	sky.Add<EnvironmentComponent>()->SunDirection = vec3(0.123456789f, 0.7f, -0.2f);
	sky.Components()[0]->Enabled = false;
}

static bool Open(Scene& scene, const std::string& text, std::string* why = nullptr,
	std::vector<std::string>* faults = nullptr)
{
	std::string error;
	std::vector<std::string> problems;
	const bool good = SceneFile::Load(scene, text, error, problems);

	EXPECT_EQ(good, error.empty());
	if (why)
		*why = error;
	if (faults)
		*faults = problems;
	return good;
}

TEST(SceneFile, SavingWhatWasLoadedGivesTheSameFile)
{
	Scene scene;
	Fill(scene);
	const std::string first = SceneFile::Save(scene);
	Scene again;
	std::vector<std::string> problems;

	ASSERT_TRUE(Open(again, first, nullptr, &problems));
	EXPECT_TRUE(problems.empty()) << problems.front();
	EXPECT_EQ(SceneFile::Save(again), first);
	EXPECT_EQ(again.Count(), scene.Count());
	EXPECT_EQ(again.FindByName("Second child")->Parent()->Name, "Root");
	EXPECT_TRUE(again.FindByName("Root")->Local() == scene.FindByName("Root")->Local());
	EXPECT_EQ(again.Sources, scene.Sources);
}

TEST(SceneFile, FilesOnDiskAreTheSameToo)
{
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / "IzEngine.Tests";
	std::filesystem::create_directories(folder);
	Scene scene;
	Fill(scene);
	std::string error;
	std::vector<std::string> problems;

	ASSERT_TRUE(SceneFile::SaveTo(scene, folder / "a.iz", error)) << error;
	Scene again;
	ASSERT_TRUE(SceneFile::LoadFrom(again, folder / "a.iz", error, problems)) << error;
	ASSERT_TRUE(SceneFile::SaveTo(again, folder / "b.iz", error)) << error;

	const auto read = [&](const char* name)
	{
		std::ifstream file(folder / name, std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), {});
	};
	EXPECT_FALSE(read("a.iz").empty());
	EXPECT_EQ(read("a.iz"), read("b.iz"));
	EXPECT_TRUE(SceneFile::IsScene(folder / "a.iz"));
	std::ofstream(folder / "map.iz", std::ios::binary) << "\x28\xB5\x2F\xFD a packed map {";
	EXPECT_FALSE(SceneFile::IsScene(folder / "map.iz"));
	EXPECT_FALSE(SceneFile::IsScene(folder / "missing.iz"));
	EXPECT_FALSE(SceneFile::LoadFrom(again, folder / "missing.iz", error, problems));
	EXPECT_FALSE(SceneFile::SaveTo(again, folder / "no" / "folder" / "c.iz", error));
	std::filesystem::remove_all(folder);
}

TEST(SceneFile, RefusedFilesLeaveTheOpenSceneAlone)
{
	const std::string deep = R"({"IzScene":1,"Entities":)" + std::string(100000, '[') + std::string(100000, ']') + "}";
	const std::vector<std::pair<std::string, std::string>> files = {
		{ "", "not a scene" },
		{ "{", "not a scene" },
		{ "[]", "not a scene" },
		{ "null", "not a scene" },
		{ std::string("\0\0\0\0", 4), "not a scene" },
		{ "MZ\x90 a program", "not a scene" },
		{ R"({"Entities":[]})", "not a scene" },
		{ R"({"IzScene":"1","Entities":[]})", "not a scene" },
		{ R"({"IzScene":2,"Entities":[]})", "version 2" },
		{ R"({"IzScene":-1,"Entities":[]})", "version -1" },
		{ R"({"IzScene":1})", "no entities" },
		{ R"({"IzScene":1,"Entities":{}})", "no entities" },
		{ deep, "nested too deeply" },
	};
	Scene scene;

	Fill(scene);
	const std::string before = SceneFile::Save(scene);
	for (const auto& [text, reason] : files)
	{
		std::string error;
		EXPECT_FALSE(Open(scene, text, &error)) << text.substr(0, 60);
		EXPECT_NE(error.find(reason), std::string::npos) << error;
		EXPECT_EQ(SceneFile::Save(scene), before);
	}
}

TEST(SceneFile, DamagedPartsAreNamedAndSkipped)
{
	const std::string text = R"({"IzScene":1,"Name":5,"Sources":[3,{"Id":"x"}],"Materials":[],"Entities":[
		7,
		{"Id":1,"Name":"A","Parent":99},
		{"Id":1,"Name":"Twin"},
		{"Id":3,"Name":"Self","Parent":3},
		{"Id":4,"Name":"Place","Position":[1,2],"Rotation":[0,0,0,0],"Scale":["a",1,1]},
		{"Id":5,"Name":"Parts","Components":[1,{},{"Type":"Light","Values":{"Range":"far","Nothing":1,"Intensity":7}},{"Type":"Light"},
			{"Type":"Alien","Values":{"Arms":3}}]},
		{"Id":18446744073709551615,"Name":"Last"},
		{"Id":-4,"Name":"Negative"}
	]})";
	Scene scene;
	std::vector<std::string> problems;

	ASSERT_TRUE(Open(scene, text, nullptr, &problems));
	EXPECT_EQ(scene.Count(), 7u);
	EXPECT_GE(problems.size(), 9u);
	EXPECT_FLOAT_EQ(scene.FindByName("Parts")->Get<LightComponent>()->Intensity, 7.0f);
	EXPECT_TRUE(scene.FindByName("Place")->Local() == Transform());

	const std::string saved = SceneFile::Save(scene);
	EXPECT_NE(saved.find("\"Arms\": 3"), std::string::npos);
	Scene again;
	ASSERT_TRUE(Open(again, saved));
	EXPECT_EQ(SceneFile::Save(again), saved);
}

TEST(SceneFile, RandomDamageNeverCrashes)
{
	Scene scene;
	Fill(scene);
	const std::string good = SceneFile::Save(scene);
	std::mt19937 random(1);
	const auto pick = [&](size_t count) { return std::uniform_int_distribution<size_t>(0, count - 1)(random); };
	size_t read = 0;

	for (int i = 0; i < 4000; i++)
	{
		std::string text = good;
		const size_t times = 1 + pick(4);

		for (size_t k = 0; k < times; k++)
		{
			switch (pick(4))
			{
			case 0:
				text[pick(text.size())] = static_cast<char>(pick(256));
				break;
			case 1:
				text.erase(pick(text.size()), 1 + pick(40));
				break;
			case 2:
				text.insert(pick(text.size()), text.substr(pick(text.size()), 1 + pick(200)));
				break;
			default:
				text[pick(text.size())] = "0123456789-e.[]{},\""[pick(19)];
				break;
			}
		}
		Scene opened;
		if (!Open(opened, text))
			continue;

		read++;
		const std::string saved = SceneFile::Save(opened);
		Scene again;

		ASSERT_TRUE(Open(again, saved));
		EXPECT_EQ(SceneFile::Save(again), saved);
	}
	EXPECT_GT(read, 50u);
}

TEST(SceneFile, PastingGivesNewIds)
{
	Scene scene;
	Fill(scene);
	Entity* const root = scene.FindByName("Root");

	const json copied = SceneFile::SaveEntities({ &root, 1 }, true);
	std::vector<std::string> problems;
	const std::vector<Entity*> pasted = SceneFile::LoadEntities(scene, copied, nullptr, false, problems);

	ASSERT_EQ(pasted.size(), 1u);
	EXPECT_NE(pasted[0]->Id, root->Id);
	EXPECT_EQ(pasted[0]->Children().size(), 2u);
	EXPECT_EQ(scene.Count(), 7u);
	EXPECT_TRUE(problems.empty());
}

// A folder with a scene and what it uses can be moved.
TEST(SceneFile, WhatLiesBesideItIsFoundAfterAMove)
{
	const std::filesystem::path home = std::filesystem::temp_directory_path() / "IzEngine.MovedScene";
	std::filesystem::remove_all(home);
	std::filesystem::create_directories(home / "first/models");
	std::ofstream(home / "first/models/a.glb") << "a";
	std::ofstream(home / "outside.glb") << "b";

	Scene scene;
	scene.Sources = { { "s1", "gltf", (home / "first/models/a.glb").string() },
		{ "s2", "gltf", (home / "outside.glb").string() }, { "s3", "game", "mp_backlot" } };
	std::string error;
	std::vector<std::string> problems;
	ASSERT_TRUE(SceneFile::SaveTo(scene, home / "first/level.iz", error)) << error;
	std::filesystem::rename(home / "first", home / "second");

	Scene moved;
	ASSERT_TRUE(SceneFile::LoadFrom(moved, home / "second/level.iz", error, problems)) << error;
	EXPECT_EQ(std::filesystem::path(moved.Sources[0].Path), home / "second/models/a.glb");
	EXPECT_EQ(moved.Sources[1].Path, scene.Sources[1].Path);
	EXPECT_EQ(moved.Sources[2].Path, "mp_backlot");
	std::filesystem::remove_all(home);
}
