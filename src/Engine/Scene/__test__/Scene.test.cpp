#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Plugins/Registry.hpp"
#include "Engine/Scene/Scene.hpp"

using namespace IzEngine::World;

TEST(Scene, PlacesFollowTheirParents)
{
	Scene scene;
	Entity& a = scene.Create("a");
	Entity& b = scene.Create("b", &a);
	Entity& c = scene.Create("c", &b);

	a.SetLocal({ vec3(1.0f, 0.0f, 0.0f), glm::angleAxis(glm::radians(90.0f), vec3(0.0f, 1.0f, 0.0f)), vec3(2.0f) });
	b.SetLocal({ .Position = vec3(0.0f, 1.0f, 0.0f) });
	c.SetLocal({ .Position = vec3(1.0f, 0.0f, 0.0f) });

	const vec3 at = vec3(c.World()[3]);
	EXPECT_NEAR(at.x, 1.0f, 1e-5f);
	EXPECT_NEAR(at.y, 2.0f, 1e-5f);
	EXPECT_NEAR(at.z, -2.0f, 1e-5f);

	a.SetLocal({ .Position = vec3(5.0f, 0.0f, 0.0f) });
	EXPECT_NEAR(c.World()[3].x, 6.0f, 1e-5f);
	c.SetWorld(glm::translate(mat4(1.0f), vec3(9.0f, 9.0f, 9.0f)));
	EXPECT_NEAR(c.World()[3].x, 9.0f, 1e-5f);
	EXPECT_NEAR(c.Local().Position.x, 4.0f, 1e-5f);
}

TEST(Scene, BoundsHoldEverythingUntilItIsCleared)
{
	Scene scene;
	EXPECT_FALSE(IzEngine::Assets::BoundsMath::Valid(scene.Bounds()));
	scene.Library.Add(IzEngine::Assets::Shapes::Cube("cube", 1.0f, ""));

	for (const float x : { -3.0f, 5.0f })
	{
		Entity& entity = scene.Create("cube");
		entity.SetLocal({ .Position = vec3(x, 0.0f, 0.0f), .Scale = vec3(2.0f) });
		entity.Add<MeshComponent>()->Mesh = "cube";
	}
	const IzEngine::Assets::Bounds box = scene.Bounds();
	EXPECT_LT(glm::distance(box.Min, vec3(-4.0f, -1.0f, -1.0f)), 1e-5f);
	EXPECT_LT(glm::distance(box.Max, vec3(6.0f, 1.0f, 1.0f)), 1e-5f);
	scene.Clear();
	EXPECT_EQ(scene.Count(), 0u);
	EXPECT_FALSE(IzEngine::Assets::BoundsMath::Valid(scene.Bounds()));
}

TEST(Scene, HidingAParentHidesItsChildren)
{
	Scene scene;
	Entity& a = scene.Create("a");
	Entity& b = scene.Create("b", &a);

	EXPECT_TRUE(b.IsShown());
	a.Visible = false;
	EXPECT_FALSE(b.IsShown());
}

TEST(Scene, NothingBecomesItsOwnAncestor)
{
	Scene scene;
	Entity& a = scene.Create("a");
	Entity& b = scene.Create("b", &a);
	Entity& c = scene.Create("c", &b);

	EXPECT_FALSE(scene.Reparent(a, &c));
	EXPECT_FALSE(scene.Reparent(a, &a));
	EXPECT_TRUE(scene.Reparent(c, nullptr, &a));
	ASSERT_EQ(scene.Roots().size(), 2u);
	EXPECT_EQ(scene.Roots()[0], &c);
	EXPECT_TRUE(b.Children().empty());
}

TEST(Scene, DestroyingTakesTheWholeTreeAndItsComponents)
{
	Scene scene;
	Entity& a = scene.Create("a");
	Entity& b = scene.Create("b", &a);

	b.Add<LightComponent>();
	scene.Create("other").Add<LightComponent>();
	EXPECT_EQ(scene.Of(LightComponent::TypeName).size(), 2u);

	const EntityId gone = b.Id;
	const uint32_t structure = scene.Structure();

	scene.Destroy(a.Id);
	EXPECT_EQ(scene.Find(gone), nullptr);
	EXPECT_EQ(scene.Count(), 1u);
	EXPECT_EQ(scene.Of(LightComponent::TypeName).size(), 1u);
	EXPECT_NE(scene.Structure(), structure);
}

TEST(Scene, IdsAreNeverTakenTwice)
{
	Scene scene;
	const EntityId wanted = scene.Create("a", nullptr, 77).Id;

	EXPECT_EQ(wanted, 77u);
	std::set<EntityId> ids = { wanted };
	for (int i = 0; i < 200; i++)
		EXPECT_TRUE(ids.insert(scene.Create("x").Id).second);
}

TEST(Scene, AbsorbKeepsBothSides)
{
	Scene scene;
	scene.Create("mine").Add<LightComponent>();
	Scene other;
	Entity& theirs = other.Create("theirs");

	other.Create("child", &theirs).Add<LightComponent>();
	other.Library.Add(IzEngine::Assets::Shapes::Cube("other/cube"));
	other.Sources.push_back({ .Id = "other", .Importer = "x" });
	scene.Absorb(other);
	EXPECT_EQ(other.Count(), 0u);
	EXPECT_EQ(scene.Count(), 3u);
	EXPECT_EQ(scene.Of(LightComponent::TypeName).size(), 2u);
	EXPECT_TRUE(scene.Library.FindMesh("other/cube"));
	EXPECT_EQ(scene.Sources.size(), 1u);

	Entity* child = scene.FindByName("child");
	ASSERT_TRUE(child);
	EXPECT_EQ(child->Scene(), &scene);
	EXPECT_EQ(scene.Find(child->Id), child);
	EXPECT_EQ(child->Parent()->Name, "theirs");
}

TEST(Scene, ASourceIsRenamedWithAllItsAssets)
{
	World::Scene scene;
	scene.Sources.push_back({ "plant", "GLTF", "a/plant.glb" });
	scene.Sources.push_back({ "plants", "GLTF", "b/plants.glb" });

	auto* mesh = scene.Create("Bush").Add<World::MeshComponent>();
	mesh->Mesh = "plant/mesh/bush";
	mesh->Material = "scene/Green";

	auto* unknown = new World::UnknownComponent();
	unknown->Name = "Wind";
	unknown->Values = { { "Mesh", "plant/mesh/bush" }, { "Force", 2 }, { "Other", "plants/mesh/bush" },
		{ "Source", "plant" }, { "Second", "plants" } };
	scene.Create("Air").Add(
		World::ComponentPtr(unknown, World::ComponentDeleter{ [](World::Component* component) { delete component; } }));
	scene.MaterialEdits["plant/material/leaf"] = { { "ColorMap", "plant/texture/leaf" }, { "Metalness", 1.0f } };
	scene.MaterialEdits["scene/Green"] = { { "ColorMap", "plants/texture/leaf" },
		{ "Shader", { { "Name", "Sway" }, { "Values", { { "Pattern", "plant/texture/noise" }, { "Speed", 2 } } } } } };
	auto* environment = scene.Create("Sky").Add<World::EnvironmentComponent>();
	environment->Effects = { { "Paper" }, { "Paper", { { "Grain", "plant/texture/grain" } } } };

	EXPECT_TRUE(scene.Uses("plant/"));
	scene.Rename("plant/", "plant-2/");
	EXPECT_FALSE(scene.Uses("plant/"));
	EXPECT_TRUE(scene.Uses("plant-2/mesh/"));
	EXPECT_TRUE(scene.Uses("plants/mesh/")) << "in a component nobody knows";
	EXPECT_TRUE(scene.Uses("plants/texture/")) << "in a changed material";
	scene.Rename("scene/Green", "scene/Green 2");
	EXPECT_EQ(scene.Sources[0].Id, "plant-2");
	EXPECT_EQ(scene.Sources[1].Id, "plants");
	EXPECT_EQ(mesh->Mesh, "plant-2/mesh/bush");
	EXPECT_EQ(mesh->Material, "scene/Green 2");
	EXPECT_EQ(unknown->Values["Mesh"], "plant-2/mesh/bush");
	EXPECT_EQ(unknown->Values["Other"], "plants/mesh/bush");
	EXPECT_EQ(unknown->Values["Source"], "plant-2");
	EXPECT_EQ(unknown->Values["Second"], "plants");
	ASSERT_EQ(scene.MaterialEdits.size(), 2u);
	EXPECT_EQ(scene.MaterialEdits["plant-2/material/leaf"]["ColorMap"], "plant-2/texture/leaf");
	EXPECT_EQ(scene.MaterialEdits["scene/Green 2"]["ColorMap"], "plants/texture/leaf");
	EXPECT_EQ(scene.MaterialEdits["scene/Green 2"]["Shader"]["Values"]["Pattern"], "plant-2/texture/noise");
	EXPECT_EQ(environment->Effects[1].Values["Grain"], "plant-2/texture/grain");
}

TEST(Scene, APictureOnlyAShaderShowsIsUsed)
{
	World::Scene scene;
	auto* environment = scene.Create("Sky").Add<World::EnvironmentComponent>();
	environment->Effects = { { "Paper" }, { "Paper", { { "Grain", "plant/texture/grain" } } } };
	EXPECT_TRUE(scene.Uses("plant/"));
	environment->Effects.pop_back();
	EXPECT_FALSE(scene.Uses("plant/"));
}

TEST(Scene, WhatOnlyNamesItsSourceUsesIt)
{
	Scene scene;
	Entity& smoke = scene.Create("smoke");
	auto* unknown = new UnknownComponent();

	unknown->Name = "Smoke Machine";
	unknown->Values = { { "Source", "plant" }, { "Effect", "smoke" } };
	smoke.Add(ComponentPtr(unknown, ComponentDeleter{ [](Component* component) { delete component; } }));
	EXPECT_TRUE(scene.Uses("plant/"));
	EXPECT_FALSE(scene.Uses("plants/"));
	EXPECT_FALSE(scene.Uses("plan/"));
}

TEST(Scene, WhatAPluginBringsInSavesAndLoadsAsItIs)
{
	Scene other;
	other.Create("lamp").Add<LightComponent>()->Range = 0.0f;
	Scene scene;
	scene.Absorb(other);
	Scene again;
	std::string error;
	std::vector<std::string> problems;

	ASSERT_TRUE(SceneFile::Load(again, SceneFile::Save(scene), error, problems)) << error;
	EXPECT_EQ(SceneFile::Save(again), SceneFile::Save(scene));
	EXPECT_EQ(again.FindByName("lamp")->Get<LightComponent>()->Range,
		scene.FindByName("lamp")->Get<LightComponent>()->Range);
}

TEST(Scene, MaterialEditsCanBeTakenBack)
{
	Scene scene;
	const Ref<IzEngine::Assets::Material> material = IzEngine::Assets::Material::Create();

	material->Id = "m";
	material->Roughness = 0.3f;
	scene.Library.Add(material);
	scene.EditMaterial("m", { { "Roughness", 0.75 } });
	EXPECT_FLOAT_EQ(scene.Library.FindMaterial("m")->Roughness, 0.75f);
	EXPECT_EQ(scene.MaterialEdits.size(), 1u);
	scene.EditMaterial("m", nullptr);
	EXPECT_FLOAT_EQ(scene.Library.FindMaterial("m")->Roughness, 0.3f);
	EXPECT_TRUE(scene.MaterialEdits.empty());
}

struct PluginComponent : ComponentOf<PluginComponent>
{
	static constexpr const char* TypeName = "Test.Plugin";
	float Speed = 1.0f;

	static std::vector<Property> Describe()
	{
		return { { .Name = "Speed", .Access = AccessMember<&PluginComponent::Speed> } };
	}
};

TEST(Scene, ComponentsOutliveTheirPlugin)
{
	ASSERT_TRUE(ComponentTypes::Add<PluginComponent>("Test", "", "", "TestPlugin"));
	Scene scene;
	Entity& entity = scene.Create("a");

	entity.Add<PluginComponent>()->Speed = 4.5f;
	scene.Shelve("TestPlugin");
	Registry::RemovePlugin("TestPlugin");
	EXPECT_FALSE(ComponentTypes::Find(PluginComponent::TypeName));
	ASSERT_EQ(entity.Components().size(), 1u);
	EXPECT_TRUE(dynamic_cast<UnknownComponent*>(entity.Components()[0].get()));

	ASSERT_TRUE(ComponentTypes::Add<PluginComponent>("Test", "", "", "TestPlugin"));
	scene.Unshelve();
	ASSERT_TRUE(entity.Get<PluginComponent>());
	EXPECT_FLOAT_EQ(entity.Get<PluginComponent>()->Speed, 4.5f);
	scene.Clear();
	Registry::RemovePlugin("TestPlugin");
}
