#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Scene/History.hpp"

#include <random>

using namespace IzEngine;
using IzEngine::Editor::History;
using World::Entity;
using World::EntityId;

static std::string Text(const World::Scene& scene)
{
	return World::SceneFile::Save(scene);
}

static std::vector<EntityId> Everything(const World::Scene& scene)
{
	std::vector<EntityId> ids;
	scene.Each([&](Entity& entity) { ids.push_back(entity.Id); });
	return ids;
}

TEST(History, EveryStepGoesBackAndForthExactly)
{
	World::Scene scene;
	History history;
	std::mt19937 random(5);
	std::vector<std::string> texts = { Text(scene) };
	const auto any = [&]() -> Entity*
	{
		const std::vector<EntityId> ids = Everything(scene);
		return ids.empty() || random() % 8 == 0 ? nullptr : scene.Find(ids[random() % ids.size()]);
	};
	for (int step = 0; step < 300; step++)
	{
		const std::vector<EntityId> all = Everything(scene);
		history.Begin(scene, std::format("Step {}", step), all, {}, {});
		for (uint32_t k = random() % 3 + 1; k > 0; k--)
		{
			Entity* entity = any();
			switch (random() % 6)
			{
			case 0:
			case 1:
				scene.Create(std::format("Entity {}.{}", step, k), entity);
				break;
			case 2:
				if (entity && scene.Count() > 20)
					scene.Destroy(entity->Id);
				break;
			case 3:
				if (entity)
				{
					Entity* parent = any();
					Entity* before = parent && !parent->Children().empty()
						? parent->Children()[random() % parent->Children().size()]
						: nullptr;
					scene.Reparent(*entity, parent, before == entity ? nullptr : before);
				}
				break;
			case 4:
				if (entity)
					entity->SetLocal({ .Position = vec3(random() % 100, random() % 100, random() % 100) / 7.0f });
				break;
			default:
				if (entity && !entity->Get<World::LightComponent>())
					entity->Add<World::LightComponent>()->Intensity = static_cast<float>(random() % 50);
				else if (entity)
					entity->Get<World::LightComponent>()->Range = static_cast<float>(random() % 50);
			}
		}
		if (history.End(scene, {}))
			texts.push_back(Text(scene));
		else
			EXPECT_EQ(Text(scene), texts.back()) << "step " << step;
	}
	ASSERT_GT(texts.size(), 200u);
	ASSERT_EQ(history.Position(), texts.size() - 1);

	const uint64_t end = history.Mark();
	for (size_t i = texts.size() - 1; i-- > 0;)
	{
		history.Undo(scene);
		ASSERT_EQ(Text(scene), texts[i]) << history.Steps()[i].Label << " did not go back";
	}
	EXPECT_FALSE(history.CanUndo());
	for (size_t i = 1; i < texts.size(); i++)
	{
		history.Redo(scene);
		ASSERT_EQ(Text(scene), texts[i]) << history.Steps()[i - 1].Label << " did not come again";
	}
	EXPECT_FALSE(history.CanRedo());
	EXPECT_EQ(history.Mark(), end);
}

TEST(History, SelectionAndLabelsAreKept)
{
	World::Scene scene;
	History history;
	const EntityId first = scene.Create("first").Id;
	const EntityId chosen[] = { first };

	history.Begin(scene, "Make", {}, {}, chosen);
	const EntityId second = scene.Create("second").Id;
	const EntityId after[] = { second };

	ASSERT_TRUE(history.End(scene, after));
	EXPECT_EQ(history.Steps().back().Label, "Make");
	EXPECT_EQ(history.Undo(scene), std::vector{ first });
	EXPECT_FALSE(scene.Find(second));
	EXPECT_EQ(history.Redo(scene), std::vector{ second });
	EXPECT_TRUE(scene.Find(second));
}

TEST(History, NothingDoneIsNoStepAndANewStepDropsTheUndone)
{
	World::Scene scene;
	History history;
	Entity& entity = scene.Create("entity");
	const EntityId ids[] = { entity.Id };
	const auto move = [&](float x)
	{
		history.Begin(scene, "Move", ids, {}, {});
		scene.Find(ids[0])->SetLocal({ .Position = vec3(x, 0.0f, 0.0f) });
		return history.End(scene, {});
	};
	const uint64_t saved = history.Mark();

	EXPECT_FALSE(move(0.0f));
	EXPECT_TRUE(move(1.0f));
	EXPECT_TRUE(move(2.0f));
	EXPECT_NE(history.Mark(), saved);
	history.Undo(scene);
	history.Undo(scene);
	EXPECT_EQ(history.Mark(), saved);
	EXPECT_TRUE(move(3.0f));
	EXPECT_FALSE(history.CanRedo());
	EXPECT_EQ(history.Steps().size(), 1u);
	history.Undo(scene);
	EXPECT_EQ(scene.Find(ids[0])->Local().Position.x, 0.0f);
}

TEST(History, StepsWithinAStepAreOne)
{
	World::Scene scene;
	History history;

	history.Begin(scene, "Outer", {}, {}, {});
	history.Begin(scene, "Inner", {}, {}, {});
	scene.Create("one");
	EXPECT_FALSE(history.End(scene, {}));
	EXPECT_TRUE(history.IsOpen());
	EXPECT_FALSE(history.CanUndo());
	scene.Create("two");
	EXPECT_TRUE(history.End(scene, {}));
	history.Undo(scene);
	EXPECT_EQ(scene.Count(), 0u);
}

TEST(History, MaterialsAreUndoneToo)
{
	World::Scene scene;
	const auto material = Assets::Material::Create();

	material->Id = "paint";
	material->Roughness = 0.25f;
	scene.Library.Add(material);

	History history;
	const std::string ids[] = { "paint" };

	history.Begin(scene, "Edit paint", {}, ids, {});
	scene.EditMaterial("paint", { { "Roughness", 0.75f } });
	ASSERT_TRUE(history.End(scene, {}));
	EXPECT_FLOAT_EQ(scene.Library.FindMaterial("paint")->Roughness, 0.75f);
	history.Undo(scene);
	EXPECT_FLOAT_EQ(scene.Library.FindMaterial("paint")->Roughness, 0.25f);
	EXPECT_TRUE(scene.MaterialEdits.empty());
	history.Redo(scene);
	EXPECT_FLOAT_EQ(scene.Library.FindMaterial("paint")->Roughness, 0.75f);
}

TEST(History, AMaterialOfTheScenesOwnGoesWithItsUndo)
{
	World::Scene scene;
	History history;
	const std::string ids[] = { std::string(World::Scene::OwnPrefix) + "paint" };

	history.Begin(scene, "New material", {}, ids, {});
	scene.EditMaterial(ids[0], { { "Roughness", 0.75f } });
	ASSERT_TRUE(history.End(scene, {}));
	history.Undo(scene);
	EXPECT_FALSE(scene.Library.Contains(ids[0]));
	history.Redo(scene);
	ASSERT_TRUE(scene.Library.FindMaterial(ids[0]));
	EXPECT_FLOAT_EQ(scene.Library.FindMaterial(ids[0])->Roughness, 0.75f);
}

TEST(History, AnEditWithinAnotherIsUndoneWithIt)
{
	World::Scene scene;
	const auto material = Assets::Material::Create();

	material->Id = "paint";
	material->Roughness = 0.25f;
	scene.Library.Add(material);

	World::Entity& old = scene.Create("old");
	History history;

	history.Begin(scene, "Outer", {}, {}, {});
	const std::string ids[] = { "paint" };
	const World::EntityId touched[] = { old.Id, scene.Create("fresh").Id };

	history.Begin(scene, "Inner", touched, ids, {});
	scene.EditMaterial("paint", { { "Roughness", 0.75f } });
	old.Name = "new";
	history.End(scene, {});
	history.Begin(scene, "Again", touched, ids, {});
	scene.EditMaterial("paint", { { "Roughness", 1.0f } });
	old.Name = "newer";
	history.End(scene, {});
	ASSERT_TRUE(history.End(scene, {}));
	history.Undo(scene);
	EXPECT_EQ(scene.Count(), 1u);
	EXPECT_TRUE(scene.FindByName("old"));
	EXPECT_FLOAT_EQ(scene.Library.FindMaterial("paint")->Roughness, 0.25f);
	history.Redo(scene);
	EXPECT_EQ(scene.Count(), 2u);
	EXPECT_TRUE(scene.FindByName("newer"));
	EXPECT_FLOAT_EQ(scene.Library.FindMaterial("paint")->Roughness, 1.0f);
}

TEST(History, SourcesAreUndoneToo)
{
	World::Scene scene;
	History history;
	const std::vector<World::SceneSource> before = { { "first", "GLTF", "a.glb" } };

	scene.Sources = before;
	history.Begin(scene, "Import", {}, {}, {});
	scene.Sources.push_back({ "second", "GLTF", "b.glb" });
	scene.Create("Fresh");
	ASSERT_TRUE(history.End(scene, {}));
	history.Undo(scene);
	EXPECT_EQ(scene.Sources, before);
	history.Redo(scene);
	EXPECT_EQ(scene.Sources.size(), 2u);
	history.Begin(scene, "Import", {}, {}, {});
	scene.Sources.clear();
	history.Cancel(scene);
	EXPECT_EQ(scene.Sources.size(), 2u);
}

TEST(History, OldStepsFallOffTheEnd)
{
	World::Scene scene;
	History history;

	for (size_t i = 0; i < History::MaxSteps + 10; i++)
	{
		history.Begin(scene, "Add", {}, {}, {});
		scene.Create("entity");
		history.End(scene, {});
	}
	EXPECT_EQ(history.Steps().size(), History::MaxSteps);
	while (history.CanUndo())
		history.Undo(scene);
	EXPECT_EQ(scene.Count(), 10u);
}

TEST(History, ThousandsSideBySideComeBackInTime)
{
	World::Scene scene;
	History history;
	Entity& group = scene.Create("group");

	for (int i = 0; i < 10000; i++)
	{
		scene.Create(std::format("above {}", i));
		scene.Create(std::format("below {}", i), &group);
	}
	const std::string whole = Text(scene);
	std::vector<EntityId> all = Everything(scene);

	for (int order = 0; order < 3; order++)
	{
		if (order == 1)
			std::ranges::reverse(all);
		else if (order == 2)
			std::ranges::shuffle(all, std::mt19937(5));

		history.Begin(scene, "Delete", all, {}, {});
		for (const EntityId id : all)
		{
			if (scene.Find(id))
				scene.Destroy(id);
		}
		history.End(scene, {});
		ASSERT_EQ(scene.Count(), 0u);

		const auto start = std::chrono::steady_clock::now();
		history.Undo(scene);
		EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(1)) << "order " << order;
		ASSERT_EQ(Text(scene), whole) << "order " << order;
	}
}

TEST(History, EditsThatCrossedLoseNoOneElse)
{
	World::Scene scene;
	History history;
	Entity& first = scene.Create("first");
	Entity& second = scene.Create("second");
	Entity& group = scene.Create("group");
	std::vector<Entity*> members;

	for (int i = 0; i < 4; i++)
		members.push_back(&scene.Create(std::format("member {}", i), &group));

	std::vector<EntityId> ids = { first.Id };
	for (const Entity* member : members)
		ids.push_back(member->Id);

	history.Begin(scene, "Move", ids, {}, {});
	scene.Reparent(first, nullptr, &group);

	for (Entity* member : members)
		scene.Reparent(*member, nullptr);

	const EntityId later = second.Id;
	history.Begin(scene, "Move too", { &later, 1 }, {}, {});
	scene.Reparent(second, &first);
	history.End(scene, {});
	history.End(scene, {});
	history.Undo(scene);
	EXPECT_EQ(scene.Count(), 7u);
	EXPECT_EQ(scene.Roots().size(), 3u);
	EXPECT_EQ(group.Children(), members);
	EXPECT_TRUE(first.Children().empty());
}

TEST(History, CancelledEditLeavesNoTrace)
{
	World::Scene scene;
	History history;
	Entity& kept = scene.Create("Kept");
	const EntityId id = kept.Id;
	const std::string first = Text(scene);

	history.Begin(scene, "Rename", { &id, 1 }, {}, {});
	kept.Name = "Renamed";
	history.End(scene, {});

	const std::string second = Text(scene);
	history.Undo(scene);
	const uint64_t mark = history.Mark();

	history.Begin(scene, "Refused", { &id, 1 }, {}, {});
	scene.Create("Half made", scene.Find(id));
	scene.Find(id)->Name = "Half changed";
	history.Cancel(scene);
	EXPECT_EQ(Text(scene), first);
	EXPECT_EQ(history.Mark(), mark);
	EXPECT_FALSE(history.IsOpen());
	EXPECT_FALSE(history.CanUndo());

	ASSERT_TRUE(history.CanRedo());
	history.Redo(scene);
	EXPECT_EQ(Text(scene), second);
}
