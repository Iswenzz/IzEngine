// EditorTests spec.json [filter, or all] [output folder]: see tests/editor.json for a spec.
#include "Bench.hpp"

#include "Engine/Backend/ImGUI/UI/Shortcuts.hpp"
#include "Editor/Panels/Panels.hpp"

#include "Engine/Backend/ImGUI/UI/Theme.hpp"
#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/System/System.hpp"

#include <iostream>

static void Register(ImGuiTestEngine* engine)
{
	ImGuiTest* t = nullptr;

	t = IM_REGISTER_TEST(engine, "view", "click_selects");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		const EntityId ball = Work().Scene().FindByName("Ball")->Id;

		ClickAt(ctx, On({ 0, 0.5f, 0 }));
		IM_CHECK(Work().Selection() == std::vector{ box });
		ClickAt(ctx, On({ 2.5f, 1, 0 }), ImGuiMod_Shift);
		IM_CHECK((Work().Selection() == std::vector{ box, ball }));
		ClickAt(ctx, On({ 1.85f, 1.3f, 0.5f }), ImGuiMod_Ctrl);
		IM_CHECK(Work().Selection() == std::vector{ box });
		ctx->KeyPress(ImGuiKey_Escape);
		ctx->Yield(2);
		IM_CHECK(Work().Selection().empty());
	};

	t = IM_REGISTER_TEST(engine, "view", "rectangle_selects");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Work().SetLocked({ Work().Scene().FindByName("Floor")->Id }, true);

		const ImVec2 from = On({ -1.5f, 2.5f, 0 });
		const ImVec2 to = On({ 4.5f, 0.02f, 2 });

		ctx->MouseMoveToPos(from);
		ctx->MouseDown();
		ctx->MouseMoveToPos(to);
		Picture(ctx, "view_rectangle");
		ctx->MouseUp();
		ctx->Yield(2);
		IM_CHECK_EQ(Work().Selection().size(), 2u);
	};

	t = IM_REGISTER_TEST(engine, "view", "camera");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const ImVec2 middle(View().Frame().Min.x + View().Frame().Size.x * 0.4f,
			View().Frame().Min.y + View().Frame().Size.y * 0.6f);
		Camera before = Work().View;

		ctx->MouseMoveToPos(middle);
		ctx->MouseDown(ImGuiMouseButton_Right);
		ctx->MouseMoveToPos(ImVec2(middle.x + 120.0f, middle.y));
		IM_CHECK_GT(glm::dot(Work().View.Forward(), before.Right()), 0.05f);
		IM_CHECK(Work().View.Position == before.Position);
		before = Work().View;
		ctx->KeyDown(UI::KeyAt(Key_W));
		Wait(ctx, 0.2);
		ctx->KeyUp(UI::KeyAt(Key_W));
		IM_CHECK_GT(glm::dot(Work().View.Position - before.Position, before.Forward()), 0.01f);
		IM_CHECK(Work().Handles.Tool == GizmoTool::Move);

		const float speed = Work().Speed;
		ctx->MouseWheelY(2.0f);
		IM_CHECK_GT(Work().Speed, speed);
		Work().Speed = speed;

		const auto fly = [&]
		{
			ctx->KeyDown(UI::KeyAt(Key_W));
			Wait(ctx, 0.5);

			const vec3 from = Work().View.Position;
			const auto start = std::chrono::steady_clock::now();

			Wait(ctx, 0.2);
			const float seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
			const float way = glm::distance(Work().View.Position, from);

			ctx->KeyUp(UI::KeyAt(Key_W));
			Wait(ctx, 0.5);
			return way / seconds;
		};
		const float slow = fly();

		ctx->KeyDown(ImGuiMod_Shift);
		const float fast = fly();
		ctx->KeyUp(ImGuiMod_Shift);
		IM_CHECK_GT(fast, slow * 2.5f);
		IM_CHECK_LT(fast, slow * 6.0f);
		ctx->MouseUp(ImGuiMouseButton_Right);
		Wait(ctx, 0.5);
		Work().View = before;

		before = Work().View;
		ctx->MouseMoveToPos(middle);
		ctx->MouseWheelY(1.0f);
		IM_CHECK_GT(glm::dot(Work().View.Position - before.Position, before.Forward()), 0.0f);
		before = Work().View;
		ctx->MouseDown(ImGuiMouseButton_Middle);
		ctx->MouseMoveToPos(ImVec2(middle.x + 80.0f, middle.y));
		ctx->MouseUp(ImGuiMouseButton_Middle);
		IM_CHECK_LT(glm::dot(Work().View.Position - before.Position, before.Right()), -0.01f);

		Work().Select({ Work().Scene().FindByName("Ball")->Id });
		ctx->MouseMoveToPos(middle);
		ctx->MouseDown(ImGuiMouseButton_Right);
		ctx->KeyDown(UI::KeyAt(Key_W));
		ctx->Yield(10);
		ctx->KeyUp(UI::KeyAt(Key_W));
		ctx->MouseUp(ImGuiMouseButton_Right);
		ctx->KeyDown(ImGuiMod_Alt);
		ctx->MouseDown(ImGuiMouseButton_Left);
		before = Work().View;

		const float away = glm::distance(before.Position, vec3(2.5f, 1, 0));
		ctx->MouseMoveToPos(ImVec2(middle.x + 120.0f, middle.y + 20.0f));
		ctx->MouseUp(ImGuiMouseButton_Left);
		ctx->KeyUp(ImGuiMod_Alt);
		IM_CHECK_GT(glm::distance(Work().View.Position, before.Position), 0.5f);
		IM_CHECK_LT(std::abs(glm::distance(Work().View.Position, vec3(2.5f, 1, 0)) - away), 0.001f);

		ctx->KeyPress(ImGuiKey_F);
		ctx->Yield(2);

		const vec3 toBall = glm::normalize(vec3(2.5f, 1, 0) - Work().View.Position);
		IM_CHECK_GT(glm::dot(toBall, Work().View.Forward()), 0.99f);
		ctx->KeyPress(ImGuiMod_Alt | ImGuiKey_J);
		ctx->Yield(2);
		IM_CHECK_LT(Work().View.Forward().y, -0.98f);
	};

	t = IM_REGISTER_TEST(engine, "view", "handles");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		const auto local = [&] { return Work().Scene().Find(box)->Local(); };

		Work().Select({ box });
		ctx->KeyPress(ImGuiKey_W);
		DragHandle(ctx, 0, ImVec2(90.0f, 0.0f));

		const float x = local().Position.x;
		IM_CHECK_GT(x, 0.2f);
		IM_CHECK_LT(std::abs(x / 0.25f - std::round(x / 0.25f)), 1e-3f);
		IM_CHECK_EQ(local().Position.z, 0.0f);

		const size_t steps = Work().Past().Position();
		ctx->MouseMoveToPos(View().Grip(1));
		ctx->MouseDown();
		ctx->MouseMoveToPos(ImVec2(View().Grip(1).x, View().Grip(1).y - 60.0f));
		IM_CHECK_GT(local().Position.y, 0.6f);
		Picture(ctx, "view_drag");
		ctx->KeyPress(ImGuiKey_Escape);
		ctx->MouseUp();
		ctx->Yield(2);
		IM_CHECK_EQ(local().Position.y, 0.5f);
		IM_CHECK_EQ(Work().Past().Position(), steps);
		IM_CHECK(Work().Selection() == std::vector{ box });

		ctx->KeyPress(ImGuiKey_E);
		ctx->Yield(2);
		Picture(ctx, "view_rotate");
		DragHandle(ctx, 1, ImVec2(70.0f, 0.0f));
		IM_CHECK(local().Rotation != glm::quat(1, 0, 0, 0));
		ctx->KeyPress(ImGuiKey_R);
		ctx->Yield(2);
		DragHandle(ctx, 1, ImVec2(0.0f, -60.0f));
		IM_CHECK_GT(local().Scale.y, 1.0f);
		IM_CHECK_EQ(local().Scale.x, 1.0f);
		Picture(ctx, "view_scale");
		UndoAll(ctx);
		IM_CHECK(local().Position == vec3(0, 0.5f, 0));
		IM_CHECK(local().Scale == vec3(1.0f));

		const EntityId ball = Work().Scene().FindByName("Ball")->Id;
		const auto at = [](EntityId id) { return vec3(Work().Scene().Find(id)->World()[3]); };
		const vec3 middle = at(ball);
		const float away = glm::distance(at(box), middle);

		Work().Select({ box, ball });
		ctx->KeyPress(ImGuiKey_E);
		ctx->Yield(2);
		DragHandle(ctx, 1, ImVec2(70.0f, 0.0f));
		IM_CHECK_GT(glm::distance(at(box), vec3(0, 0.5f, 0)), 0.1f);
		IM_CHECK_LT(glm::distance(at(ball), middle), 1e-4f);
		IM_CHECK_LT(std::abs(glm::distance(at(box), middle) - away), 1e-3f);
		IM_CHECK_LT(std::abs(at(box).y - 0.5f), 1e-4f);
	};

	t = IM_REGISTER_TEST(engine, "view", "keyboard_transforms");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		const auto local = [box] { return Work().Scene().Find(box)->Local(); };

		Work().Select({ box });
		const size_t steps = Work().Past().Position();
		const ImVec2 start = On({ 0, 0.5f, 0 });

		ctx->MouseMoveToPos(start);
		ctx->KeyPress(ImGuiMod_Shift | ImGuiKey_G);
		ctx->KeyPress(ImGuiKey_X);
		ctx->MouseMoveToPos(ImVec2(start.x + 120.0f, start.y - 50.0f));
		IM_CHECK(View().IsBusy());
		Picture(ctx, "view_carry");
		ctx->KeyPress(ImGuiKey_Enter);
		ctx->Yield(2);
		IM_CHECK(!View().IsBusy());
		IM_CHECK_GT(local().Position.x, 0.4f);
		IM_CHECK_EQ(local().Position.y, 0.5f);
		IM_CHECK_EQ(local().Position.z, 0.0f);
		IM_CHECK_EQ(Work().Past().Position(), steps + 1);
		IM_CHECK(Work().Selection() == std::vector{ box });
		ctx->MouseMoveToPos(ImVec2(start.x + 200.0f, start.y));
		ctx->KeyPress(ImGuiMod_Shift | ImGuiKey_R);
		ctx->KeyPress(ImGuiKey_Y);
		ctx->MouseMoveToPos(ImVec2(start.x + 100.0f, start.y - 150.0f));
		ctx->MouseClick();
		ctx->Yield(2);

		const glm::quat turned = local().Rotation;
		IM_CHECK_GT(std::abs(turned.y), 0.1f);
		IM_CHECK_LT(std::abs(turned.x) + std::abs(turned.z), 1e-3f);
		IM_CHECK(Work().Selection() == std::vector{ box });

		const glm::quat camera = Work().View.Rotation;
		ctx->KeyPress(ImGuiMod_Shift | ImGuiKey_S);
		ctx->MouseMoveToPos(ImVec2(start.x + 400.0f, start.y - 200.0f));
		IM_CHECK_GT(local().Scale.x, 1.2f);
		ctx->MouseClick(ImGuiMouseButton_Right);
		ctx->Yield(2);
		IM_CHECK(local().Scale == vec3(1.0f));
		IM_CHECK(Work().View.Rotation == camera);
		IM_CHECK_EQ(Work().Past().Position(), steps + 2);
	};

	t = IM_REGISTER_TEST(engine, "view", "keys_and_menus");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		ctx->MouseMoveToPos(On({ 0, 3, 0 }));

		for (const auto& [key, shown] : { std::pair(ImGuiKey_F1, &Work().Look.Fog),
				 std::pair(ImGuiKey_F2, &Work().Look.Shadows), std::pair(ImGuiKey_F3, &Work().Look.Water),
				 std::pair(ImGuiKey_F4, &Work().Look.IgnoreBake), std::pair(ImGuiKey_F5, &Work().Look.Collision) })
		{
			const bool was = *shown;
			ctx->KeyPress(key);
			ctx->Yield(2);
			IM_CHECK_EQ(*shown, !was);
			ctx->KeyPress(key);
			ctx->Yield(2);
			IM_CHECK_EQ(*shown, was);
		}
		ctx->ItemClick("//###Viewport/###mode");
		ctx->Yield(2);
		Picture(ctx, "view_modes");
		ctx->ItemClick("//$FOCUSED/Wireframe");
		ctx->Yield(2);
		IM_CHECK(Work().Look.Mode == Render::ViewMode::Wireframe);
		Picture(ctx, "view_wire");
		ctx->KeyPress(ImGuiMod_Alt | ImGuiKey_4);
		ctx->Yield(2);
		IM_CHECK(Work().Look.Mode == Render::ViewMode::Lit);
		ctx->KeyPress(ImGuiKey_G);
		ctx->Yield(2);
		IM_CHECK(Work().GameView);
		ctx->KeyPress(ImGuiKey_G);
		ctx->KeyPress(ImGuiKey_F11);
		Picture(ctx, "view_only");
		ctx->KeyPress(ImGuiKey_F11);
		ctx->Yield(3);
		IM_CHECK_GT(ImGui::GetMainViewport()->Size.x, View().Frame().Size.x + 100.0f);
	};

	t = IM_REGISTER_TEST(engine, "view", "a_drag_ends_with_its_scene");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Work().Select({ Work().Scene().FindByName("Box")->Id });
		ctx->KeyPress(ImGuiKey_W);
		ctx->Yield(2);
		ctx->MouseMoveToPos(View().Grip(1));
		ctx->MouseDown();
		ctx->MouseMoveToPos(ImVec2(View().Grip(1).x, View().Grip(1).y - 60.0f));
		IM_CHECK(View().IsBusy());
		Work().NewEmptyScene();

		std::vector<std::pair<EntityId, World::Transform>> made;
		for (int i = 0; i < 6; i++)
		{
			const World::Entity& entity = Work().Create("Other");
			made.emplace_back(entity.Id, entity.Local());
		}
		Work().ClearPast();
		ctx->Yield(2);
		ctx->MouseUp();
		ctx->KeyPress(ImGuiKey_Escape);
		ctx->Yield(2);
		IM_CHECK(!View().IsBusy());
		IM_CHECK(!Work().IsChanged());

		for (const auto& [id, place] : made)
			IM_CHECK(Work().Scene().Find(id)->Local() == place);
	};

	t = IM_REGISTER_TEST(engine, "edit", "a_dragged_value_that_goes");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		Work().Select({ box });
		ctx->Yield(2);
		ctx->MouseMove("//###Details/**/##value/$$0/##value");
		ctx->MouseDown();
		ctx->MouseMoveToPos(ImVec2(ImGui::GetMousePos().x + 60.0f, ImGui::GetMousePos().y));
		IM_CHECK(Work().Past().IsOpen());
		IM_CHECK_GT(Work().Scene().Find(box)->Local().Position.x, 0.0f);
		Work().Select({});
		ctx->Yield(3);
		ctx->MouseUp();
		ctx->Yield(3);
		IM_CHECK(!Work().Past().IsOpen());
		IM_CHECK(Work().IsChanged());
		ctx->MouseMoveToPos(On({ 0, 3, 0 }));
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Z);
		ctx->Yield(2);
		IM_CHECK_EQ(Work().Scene().Find(box)->Local().Position.x, 0.0f);
		IM_CHECK(!Work().IsChanged());
	};

	t = IM_REGISTER_TEST(engine, "edit", "copy_delete_group");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const size_t count = Work().Scene().Count();
		Work().Select({ Work().Scene().FindByName("Box")->Id });
		ctx->MouseMoveToPos(On({ 0, 3, 0 }));
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_D);
		ctx->Yield();
		IM_CHECK_EQ(Work().Scene().Count(), count + 1);
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_C);
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_V);
		ctx->Yield();
		IM_CHECK_EQ(Work().Scene().Count(), count + 2);
		ctx->KeyPress(ImGuiKey_Delete);
		ctx->Yield();
		IM_CHECK_EQ(Work().Scene().Count(), count + 1);
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_G);
		ctx->Yield();
		IM_CHECK_EQ(Work().Scene().Roots().size(), 1u);
		UndoAll(ctx);
		IM_CHECK_EQ(Work().Scene().Count(), count);
		IM_CHECK(!Work().IsChanged());
	};

	t = IM_REGISTER_TEST(engine, "panels", "outliner");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		ctx->ItemInputValue("//###Outliner/outliner/##search", "ball");
		ctx->Yield(2);
		ctx->ItemClick("//###Outliner/**/##row");
		ctx->Yield(2);
		IM_CHECK_EQ(Work().Selection().size(), 1u);
		IM_CHECK_STR_EQ(Work().Active()->Name.c_str(), "Ball");

		const bool shadows = Work().Look.Shadows;
		ctx->KeyPress(ImGuiKey_F2);
		ctx->Yield(3);
		ctx->KeyCharsReplaceEnter("Globe");
		ctx->Yield(2);
		IM_CHECK_EQ(Work().Look.Shadows, shadows);
		IM_CHECK(Work().Scene().FindByName("Globe") != nullptr);
		ctx->ItemInputValue("//###Outliner/outliner/##search", "");
		ctx->Yield(2);
		ctx->ItemClick("//###Outliner/**/Shown or hidden/###button");
		ctx->Yield(2);
		IM_CHECK(std::ranges::any_of(Work().Scene().Roots(), [](const Entity* entity) { return !entity->Visible; }));
		Picture(ctx, "outliner");
	};

	t = IM_REGISTER_TEST(engine, "panels", "outliner_kinds");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const std::string box = Row(Work().Scene().FindByName("Box")->Id);
		const std::string lamp = Row(Work().Create("Lamp", World::LightComponent::TypeName).Id);
		const std::string wall = Row(Work().Create("Wall", World::CollisionComponent::TypeName).Id);

		ctx->Yield(2);
		const auto pick = [&](const std::string& item)
		{
			ctx->ItemClick("//###Outliner/**/Show only some kinds/###button");
			ctx->Yield(2);
			ctx->ItemClick(("//$FOCUSED/" + item).c_str());
			ctx->PopupCloseAll();
			ctx->Yield(2);
		};
		const auto kind = [](const char* name)
		{
			const World::ComponentType* type = World::ComponentTypes::Find(name);
			return std::format("{}  {}", Theme::Icon(type->Icon), type->Label);
		};
		pick(kind(World::LightComponent::TypeName));
		Picture(ctx, "outliner_kinds");
		IM_CHECK(ctx->ItemExists(lamp.c_str()));
		IM_CHECK(!ctx->ItemExists(box.c_str()));
		IM_CHECK(!ctx->ItemExists(wall.c_str()));
		pick("Show everything");
		IM_CHECK(ctx->ItemExists(box.c_str()));
		pick(kind(World::CollisionComponent::TypeName));
		IM_CHECK(ctx->ItemExists(wall.c_str()));
		IM_CHECK(!ctx->ItemExists(lamp.c_str()));
		pick("Show everything");
	};

	t = IM_REGISTER_TEST(engine, "panels", "output_log");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Fresh(ctx);
		Log::WriteLine(IzEngine::Channel::Info, "one marble");
		Log::WriteLine(IzEngine::Channel::Warning, "two marbles");
		Log::WriteLine("three stones");
		Work().ShowPanel("Output Log");
		ctx->Yield(4);

		const auto copied = [&]
		{
			ctx->ItemClick("//###Output Log/Copy all");
			ctx->Yield(2);
			return std::string(ImGui::GetClipboardText());
		};
		ctx->ItemInputValue("//###Output Log/log/##search", "marble");
		ctx->Yield(2);
		IM_CHECK_STR_EQ(copied().c_str(), "one marble\ntwo marbles\n");
		ctx->ItemClick("//###Output Log/Warnings/###button");
		Picture(ctx, "output_log");
		IM_CHECK_STR_EQ(copied().c_str(), "one marble\n");
		ctx->ItemClick("//###Output Log/Warnings/###button");
		IM_CHECK_STR_EQ(copied().c_str(), "one marble\ntwo marbles\n");
		ctx->ItemInputValue("//###Output Log/log/##search", "");
		ctx->ItemClick("//###Output Log/Clear");
		ctx->Yield(2);
		IM_CHECK(OutputLog::Last(10).empty());
	};

	t = IM_REGISTER_TEST(engine, "panels", "outliner_drag");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		const EntityId ball = Work().Scene().FindByName("Ball")->Id;
		const vec3 before = Work().Scene().Find(box)->World()[3];

		ctx->ItemDragAndDrop(Row(box).c_str(), Row(ball).c_str());
		ctx->Yield(2);
		IM_CHECK(Work().Scene().Find(box)->Parent() == Work().Scene().Find(ball));
		IM_CHECK_LT(glm::distance(vec3(Work().Scene().Find(box)->World()[3]), before), 1e-4f);

		const size_t errors = Errors();
		ctx->ItemDragAndDrop(Row(ball).c_str(), Row(box).c_str());
		ctx->Yield(2);
		IM_CHECK_EQ(Errors(), errors + 1);
		IM_CHECK(!Work().Scene().Find(ball)->Parent());
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Z);
		ctx->Yield(2);
		IM_CHECK(!Work().Scene().Find(box)->Parent());
		IM_CHECK(!Work().IsChanged());
	};

	t = IM_REGISTER_TEST(engine, "panels", "content_browser");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Frame* panel = Registry::Find<Frame>("Content Browser");
		IM_CHECK(panel != nullptr);
		auto& browser = dynamic_cast<ContentBrowser&>(*panel);
		const std::string material = Work().NewMaterial();
		const size_t count = Work().Scene().Count();

		ctx->ItemInputValue("//###Content Browser/assets/##search", "cube");
		ctx->Yield(20);
		Picture(ctx, "content_search");
		IM_CHECK(ctx->ItemExists(Tile("engine/Cube")));
		IM_CHECK(!ctx->ItemExists(Tile("engine/Sphere")));
		IM_CHECK_GT(browser.Thumbnails.Count(), 0u);
		ctx->ItemClick(Tile("engine/Cube"));
		IM_CHECK_STR_EQ(browser.Selected().c_str(), "engine/Cube");

		const vec3 spot = vec3(-2.0f, 0.0f, 1.0f);
		Drop(ctx, Tile("engine/Cube"), On(spot));
		IM_CHECK_EQ(Work().Scene().Count(), count + 1);

		const vec3 at = Work().Active()->World()[3];
		IM_CHECK_LT(glm::distance(vec2(at.x, at.z), vec2(spot.x, spot.z)), 0.3f);
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Z);
		IM_CHECK_EQ(Work().Scene().Count(), count);

		const auto kind = [&]
		{
			ctx->ItemClick("//###Content Browser/**/Show only some kinds/###button");
			ctx->Yield(2);
			ctx->ItemClick(std::format("//$FOCUSED/{}  Material", Theme::Icon("palette")).c_str());
			ctx->PopupCloseAll();
			ctx->Yield(2);
		};
		ctx->ItemInputValue("//###Content Browser/assets/##search", "");
		kind();
		IM_CHECK(!ctx->ItemExists(Tile("engine/Cube")));
		Picture(ctx, "content_browser");
		Drop(ctx, Tile(material), On({ 2.5f, 1.0f, 0.0f }));
		IM_CHECK_STR_EQ(Work().Scene().FindByName("Ball")->Get<World::MeshComponent>()->Material.c_str(),
			material.c_str());
		kind();
	};

	t = IM_REGISTER_TEST(engine, "panels", "layouts");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const auto docked = [&] { return ctx->GetWindowByRef("//###Outliner")->DockId != 0; };
		IM_CHECK(docked());
		Work().RunCommand("Editor.SaveLayout", { "Test" });
		ctx->Yield(2);

		for (const auto& [command, arguments] :
			{ std::pair<const char*, std::vector<std::string>>("Editor.LoadLayout", { "Test" }),
				{ "Editor.ResetLayout", {} } })
		{
			ctx->DockClear("//###Outliner", nullptr);
			ctx->Yield(3);
			IM_CHECK(!docked());
			Work().RunCommand(command, arguments);
			ctx->Yield(4);
			IM_CHECK(docked());
		}
		const auto open = [](const char* name)
		{
			for (const Registered<Frame>& panel : Registry::All<Frame>())
			{
				if (panel.Item->Name == name)
					return panel.Item->Open;
			}
			return false;
		};
		Work().ShowPanel("Plugins");
		Work().RunCommand("Editor.ClosePanel", { "Outliner" });
		ctx->Yield(3);
		IM_CHECK(open("Plugins") && !open("Outliner"));
		Work().ShowPanel("gltf");
		Work().Settings("Panels") = { { "Plugins", false }, { "Outliner", true }, { "gltf", false } };
		IM_CHECK(PluginManager::Reload("GLTF"));
		ctx->Yield(3);
		IM_CHECK(open("Plugins") && !open("Outliner") && open("gltf"));
		Work().RunCommand("Editor.ResetLayout");
		ctx->Yield(3);
		IM_CHECK(!open("Plugins") && open("Outliner") && !open("gltf"));

		const auto place = [&] { return ctx->GetWindowByRef("//###Outliner")->DockNode->Rect(); };
		const ImRect before = place();

		ctx->MouseMoveToPos(ImVec2(before.Min.x - 1.0f, before.GetCenter().y));
		ctx->MouseDragWithDelta(ImVec2(-80.0f, 0.0f));
		ctx->Yield(3);
		IM_CHECK_LT(std::abs(place().GetWidth() - before.GetWidth() - 80.0f), 4.0f);
		ctx->MouseMoveToPos(ImVec2(before.GetCenter().x, before.Max.y + 1.0f));
		ctx->MouseDragWithDelta(ImVec2(0.0f, 60.0f));
		ctx->Yield(3);
		IM_CHECK_LT(std::abs(place().GetHeight() - before.GetHeight() - 60.0f), 4.0f);
		Work().RunCommand("Editor.ResetLayout");
		ctx->Yield(3);
	};

	t = IM_REGISTER_TEST(engine, "panels", "collapse");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Docking::Reset({ "Viewport", "Content Browser", "Details" });
		ctx->Yield(6);
		const float height = View().RenderSize.y;
		const float width = View().RenderSize.x;
		const auto collapse = [&](const char* panel)
		{
			const ImGuiID node = ctx->GetWindowByRef((std::string("//###") + panel).c_str())->DockNode->ID;
			ctx->ItemClick(ImHashStr("###collapse", 0, node));
			ctx->Yield(4);
			IM_CHECK(Docking::IsCollapsed(panel));
		};
		collapse("Output Log");
		IM_CHECK(Docking::IsCollapsed("Content Browser"));
		IM_CHECK_GT(View().RenderSize.y, height + 100.0f);
		collapse("Outliner");
		collapse("Details");
		IM_CHECK_GT(View().RenderSize.x, width + 100.0f);
		Picture(ctx, "collapsed");

		const float clean = View().RenderSize.x;
		ctx->ItemClick("//##strip3/Details");
		ctx->Yield(4);
		IM_CHECK(Docking::IsPeeked("Details"));
		IM_CHECK_EQ(View().RenderSize.x, clean);
		Picture(ctx, "peeked");

		// A menu of its own does not put it away.
		Work().Select({ Work().Scene().FindByName("Box")->Id });
		ctx->Yield(2);
		ctx->ItemClick("//##peekDetails/**/+ Add");
		ctx->Yield(4);
		IM_CHECK(Docking::IsPeeked("Details"));
		ctx->PopupCloseAll();
		ctx->Yield(2);
		IM_CHECK(Docking::IsPeeked("Details"));

		// The same name puts it away, and so does a click beside it.
		ctx->ItemClick("//##strip3/Details");
		ctx->Yield(4);
		IM_CHECK(!Docking::IsPeeked("Details"));
		Work().ShowPanel("Content Browser");
		ctx->Yield(4);
		IM_CHECK(Docking::IsPeeked("Content Browser"));
		ClickAt(ctx, ImVec2(View().Frame().Min.x + 200.0f, View().Frame().Min.y + 100.0f));
		ctx->Yield(4);
		IM_CHECK(!Docking::IsPeeked("Content Browser"));

		ctx->ItemClick("//##strip3/Details");
		ctx->Yield(4);
		ctx->ItemClick("//##peekDetails/Dock it again/###button");
		ctx->Yield(6);
		IM_CHECK(!Docking::IsCollapsed("Details"));
		IM_CHECK(!Docking::IsCollapsed("World Settings"));
		IM_CHECK(Docking::IsCollapsed("Outliner"));
		Work().RunCommand("Editor.ResetLayout");
		ctx->Yield(6);
		IM_CHECK_EQ(View().RenderSize.x, width);
		IM_CHECK_GT(View().RenderSize.y, height + 100.0f);
		IM_CHECK(Docking::IsCollapsed("Content Browser"));
		IM_CHECK(!Docking::IsCollapsed("Outliner"));
		Docking::Reset({ "Viewport", "Content Browser", "Details" });
		ctx->Yield(6);
		IM_CHECK_EQ(View().RenderSize.y, height);
	};

	t = IM_REGISTER_TEST(engine, "edit", "shortcuts_change");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const size_t count = Work().Scene().Count();
		const auto press = [&](ImGuiKeyChord keys)
		{
			Work().Select({ Work().Scene().FindByName("Box")->Id });
			ctx->MouseMoveToPos(On({ 0, 3, 0 }));
			ctx->KeyPress(keys);
			ctx->Yield(2);
			return Work().Scene().Count() - count;
		};
		for (const Registered<Command>& command : Registry::All<Command>())
			IM_CHECK_STR_EQ(Shortcuts::Conflict(command.Item->Name, command.Item->Shortcut).c_str(), "");

		IM_CHECK_STR_EQ(Shortcuts::Conflict("Edit.Duplicate", "Ctrl+A").c_str(), "Edit.SelectAll");
		Shortcuts::Set(Work().Settings("Shortcuts"), "Edit.Duplicate", "Ctrl+Shift+U");
		IM_CHECK_EQ(press(ImGuiMod_Ctrl | ImGuiKey_D), 0u);
		IM_CHECK_EQ(press(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_U), 1u);
		Shortcuts::Reset(Work().Settings("Shortcuts"), "Edit.Duplicate");
		IM_CHECK_EQ(press(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_U), 1u);
		IM_CHECK_EQ(press(ImGuiMod_Ctrl | ImGuiKey_D), 2u);
	};

	t = IM_REGISTER_TEST(engine, "panels", "details");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		Work().Select({ box, Work().Scene().FindByName("Ball")->Id });
		ctx->Yield(2);
		ctx->ItemClick("//###Details/**/CastShadow/##value");
		ctx->Yield(2);
		IM_CHECK(!Work().Scene().Find(box)->Get<World::MeshComponent>()->CastShadow);
		IM_CHECK(!Work().Scene().FindByName("Ball")->Get<World::MeshComponent>()->CastShadow);
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Z);
		IM_CHECK(Work().Scene().Find(box)->Get<World::MeshComponent>()->CastShadow);
		Work().Select({ box });
		ctx->Yield(2);
		ctx->ItemClick("//###Details/###+ Add", 0, ImGuiTestOpFlags_NoError);
		ctx->Yield(2);
		Picture(ctx, "details");
		ctx->PopupCloseAll();
	};

	t = IM_REGISTER_TEST(engine, "panels", "command_search");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const size_t count = Work().Scene().Count();
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_P);
		ctx->Yield(4);
		ctx->KeyChars("point light");
		ctx->Yield(3);
		Picture(ctx, "search");
		ctx->KeyPress(ImGuiKey_Enter);
		ctx->Yield(3);
		IM_CHECK_EQ(Work().Scene().Count(), count + 1);
		IM_CHECK(Work().Active()->Get<World::LightComponent>() != nullptr);
	};

	t = IM_REGISTER_TEST(engine, "panels", "every_panel");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Work().Select({ Work().Scene().FindByName("Ball")->Id });

		const size_t errors = Errors();
		std::vector<std::string> names;

		for (const Registered<Frame>& panel : Registry::All<Frame>())
			names.push_back(panel.Item->Name);

		for (const std::string& name : names)
		{
			Work().ShowPanel(name);
			ctx->Yield(4);

			std::string file = "panel_" + name;
			std::ranges::replace(file, ' ', '_');
			Picture(ctx, file);

			Frame* panel = Registry::Find<Frame>(name);
			IM_CHECK(panel && panel->Open);
			if (panel->Side == DockSide::Floating)
				panel->Open = false;
		}
		IM_CHECK_EQ(Errors(), errors);
	};

	t = IM_REGISTER_TEST(engine, "file", "several_at_once");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		const std::filesystem::path folder = Stage.Out / u8"D\u00e9frag \u65e5\u672c";
		std::error_code code;

		std::filesystem::create_directories(folder, code);
		std::vector<std::filesystem::path> files;
		size_t whole = 0;

		for (const vec3& color : { vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1) })
		{
			Shapes(ctx);
			whole = Work().Scene().Count();

			const std::string paint = Work().NewMaterial();
			Work().EditMaterial(paint, "Color", json::array({ color.x, color.y, color.z, 1.0f }));
			Work().Scene().FindByName("Box")->Get<World::MeshComponent>()->Material = paint;
			files.push_back(folder / std::format("{}.iz", files.size()));
			IM_CHECK(Work().Save(files.back()));
		}
		Fresh(ctx);
		const size_t errors = Errors();
		Window::OnDrop(files);
		ctx->Yield(2);
		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK_EQ(Errors(), errors);
		IM_CHECK_EQ(Work().Scene().Of(World::MeshComponent::TypeName).size(), 9u);
		IM_CHECK_EQ(Work().Scene().Of(World::EnvironmentComponent::TypeName).size(), 1u);
		IM_CHECK_GE(Work().Scene().Count(), whole * 3 - 2);

		std::set<std::string> paints;
		for (const World::Component* component : Work().Scene().Of(World::MeshComponent::TypeName))
		{
			if (component->Owner->Name == "Box")
				paints.insert(component->Owner->Get<World::MeshComponent>()->Material);
		}
		IM_CHECK_EQ(paints.size(), 3u);
		std::set<std::string> colors;
		for (const std::string& paint : paints)
			colors.insert(Work().Scene().MaterialEdits.at(paint).dump());

		IM_CHECK_EQ(colors.size(), 3u);
		IM_CHECK(Work().File == files.front());
		IM_CHECK_EQ(Work().Past().Position(), 2u);
		ctx->MouseMoveToPos(On({ 0, 3, 0 }));
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Z);
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Z);
		ctx->Yield(2);
		IM_CHECK(!Work().IsChanged());

		const std::filesystem::path again = folder / "again.iz";
		const std::string first = TextOf(files.front());

		IM_CHECK(Work().Save(again));
		IM_CHECK(TextOf(again) == first);
	};

	t = IM_REGISTER_TEST(engine, "file", "a_copy_stays_until_it_is_back");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Work().Create("Precious");

		std::error_code code;
		const std::filesystem::path folder = Work().AutosaveFile().parent_path();

		std::filesystem::remove_all(folder, code);
		Work().Autosave();

		const LeftWork left{ .Copy = folder / "Left.1.iz" };
		std::filesystem::copy_file(Work().AutosaveFile(), left.Copy, code);
		IM_CHECK(!code);

		const auto noted = [&] { return std::ranges::contains(Work().FindLeftWork(), left.Copy, &LeftWork::Copy); };
		std::ofstream(folder / "Left.1.json", std::ios::binary) << json{ { "process", System::ProcessId() } };
		IM_CHECK(!noted());
		std::filesystem::last_write_time(left.Copy,
			std::filesystem::file_time_type::clock::now() - std::chrono::years(1));
		IM_CHECK(noted());
		std::ofstream(folder / "Left.1.json", std::ios::binary) << R"({"process":"one","file":2})";
		IM_CHECK(noted());
		std::filesystem::remove(folder / "Left.1.json", code);
		Fresh(ctx);
		Work().Recover(left);

		for (const Ref<Job>& job : Jobs::List())
			job->Cancel();

		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK(!Work().Scene().FindByName("Precious"));
		IM_CHECK(Work().Save(Stage.Out / "something_else.iz"));
		IM_CHECK(std::filesystem::exists(left.Copy));
		Work().Recover(left);
		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK(Work().Scene().FindByName("Precious") != nullptr);
		IM_CHECK(Work().IsChanged());
		IM_CHECK(std::filesystem::exists(left.Copy));
		Work().Create("More");
		Work().Autosave();
		IM_CHECK(Work().Save(Stage.Out / "recovered.iz"));
		IM_CHECK(!std::filesystem::exists(left.Copy));
		IM_CHECK(std::filesystem::is_empty(folder));
	};

	t = IM_REGISTER_TEST(engine, "file", "left_work_is_offered");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		const vec3 at(1.0f, 2.0f, 3.0f);
		const auto leave = [&]
		{
			Fresh(ctx);
			Work().Create("Precious").SetLocal({ .Position = at });

			std::error_code code;
			const std::filesystem::path folder = Work().AutosaveFile().parent_path();

			std::filesystem::remove_all(folder, code);
			Work().Autosave();

			std::filesystem::path copy = folder / "Left.1.iz";
			std::filesystem::rename(Work().AutosaveFile(), copy, code);
			IM_CHECK_RETV(!code, copy);
			std::filesystem::remove(Work().AutosaveFile().replace_extension(".json"), code);
			std::ofstream(folder / "Left.1.json", std::ios::binary) << json{ { "process", 0 }, { "file", "" } };
			Fresh(ctx);
			Stage.Program->Begin();
			ctx->Yield(3);
			IM_CHECK_RETV(Work().IsAsking(), copy);
			return copy;
		};
		const auto answer = [ctx](const char* button)
		{
			ctx->ItemClick(std::format("//$FOCUSED/{}", button).c_str());
			ctx->Yield(3);
			IM_CHECK(Settle(ctx, 60.0));
			IM_CHECK(!Work().IsAsking());
		};
		std::filesystem::path copy = leave();

		Picture(ctx, "left_work");
		answer("Ask next time");
		IM_CHECK(!Work().Scene().FindByName("Precious"));
		IM_CHECK(std::filesystem::exists(copy));
		copy = leave();
		answer("Restore it");

		const World::Entity* back = Work().Scene().FindByName("Precious");
		IM_CHECK(back != nullptr);
		IM_CHECK(glm::distance(vec3(back->World()[3]), at) < 1e-5f);
		IM_CHECK(Work().IsChanged());
		copy = leave();
		answer("Throw it away");
		IM_CHECK(!Work().Scene().FindByName("Precious"));
		IM_CHECK(std::filesystem::is_empty(copy.parent_path()));
		Stage.Program->Begin();
		ctx->Yield(3);
		IM_CHECK(!Work().IsAsking());
	};

	t = IM_REGISTER_TEST(engine, "file", "settings_are_kept");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Fresh(ctx);
		Work().Look.Fog = false;
		Work().Speed = 2.5f;
		Work().Handles.MoveStep = 0.5f;
		Work().ShowHandles = false;
		Stage.Program->Look().SaveSettings();

		const json kept = json::parse(TextOf(Work().Project / "Editor.json"), nullptr, false);
		IM_CHECK(kept.is_object());
		IM_CHECK_EQ(kept["Viewport"]["Speed"].get<float>(), 2.5f);
		IM_CHECK_EQ(kept["Viewport"]["MoveStep"].get<float>(), 0.5f);
		IM_CHECK(!kept["Viewport"]["Picture"]["Fog"].get<bool>());
		IM_CHECK(!kept["Viewport"]["Handles"].get<bool>());
		IM_CHECK(kept["Panels"].contains("Outliner"));
		Work().Speed = 1.0f;
	};

	t = IM_REGISTER_TEST(engine, "file", "unsaved_question");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Work().Select({ Work().Scene().FindByName("Box")->Id });
		ctx->MouseMoveToPos(On({ 0, 3, 0 }));
		ctx->KeyPress(ImGuiKey_Delete);
		ctx->Yield(2);
		IM_CHECK(Work().IsChanged());
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_N);
		ctx->Yield(4);
		Picture(ctx, "question");
		ctx->ItemClick("//$FOCUSED/Cancel");
		ctx->Yield(3);
		IM_CHECK(Work().Scene().FindByName("Ball") != nullptr);
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_N);
		ctx->Yield(4);
		ctx->ItemClick("//$FOCUSED/Don't save");
		ctx->Yield(3);
		IM_CHECK_EQ(Work().Scene().Count(), 1u);
	};
}

static bool IsWanted(const std::string& test, std::string_view filter)
{
	return std::ranges::any_of(std::views::split(filter, ','),
		[&](const auto& part)
		{
			const std::string name(part.begin(), part.end());
			return name == "all" || test == name || test.starts_with(name + "/");
		});
}

int main(int argc, char** argv)
{
	if (argc < 2)
		return 2;

	const std::filesystem::path path = std::filesystem::absolute(argv[1]);
	std::ifstream file(path, std::ios::binary);
	const json spec = json::parse(file, nullptr, false, true);

	if (!spec.is_object())
	{
		std::cerr << path.string() << " is not a spec\n";
		return 2;
	}
	const auto resolve = [&](const std::string& name)
	{ return std::filesystem::path(name).is_absolute() ? std::filesystem::path(name) : path.parent_path() / name; };
	Stage.Home = path.parent_path();
	Stage.Out = argc > 3 ? std::filesystem::absolute(argv[3]) : resolve(spec.value("out", "editor-tests"));

	AppOptions options;
	options.Project = Stage.Out / "project";
	std::error_code code;

	// Panels and settings of the run before would decide what this one sees.
	for (const char* name : { "Editor.json", "Layout.ini" })
		std::filesystem::remove(options.Project / name, code);

	std::filesystem::create_directories(options.Project, code);
	for (const json& folder : spec.value("plugins", json::array()))
		options.Plugins.push_back(resolve(folder.get<std::string>()));

	options.Window.Hidden = true;
	options.Window.Width = spec.value("width", 1920u);
	options.Window.Height = spec.value("height", 1080u);
	options.Device.Api = spec.value("api", "dx11") == "dx9" ? RHI::Api::DX9 : RHI::Api::DX11;
	options.Device.Debug = spec.value("debug", false);

	ImGuiTestEngine* engine = nullptr;
	std::vector<Scope<Sample>> samples;
	int failed = 0;

	try
	{
		Stage.Program = CreateScope<App>(options);
		Work().AskFile = [](const std::string&, const std::function<void(const std::filesystem::path&)>& action)
		{
			if (!Stage.Answer.empty())
				action(std::exchange(Stage.Answer, {}));
		};
		engine = ImGuiTestEngine_CreateContext();

		ImGuiTestEngineIO& io = ImGuiTestEngine_GetIO(engine);
		io.ConfigSavedSettings = false;
		io.ConfigVerboseLevel = ImGuiTestVerboseLevel_Error;
		io.ConfigVerboseLevelOnError = ImGuiTestVerboseLevel_Info;
		io.ConfigLogToTTY = true;
		io.ConfigMouseDrawCursor = false;
		io.ConfigRunSpeed = ImGuiTestRunSpeed_Fast;

		// Tests wait for a number of frames, however fast the machine draws them.
		io.ConfigFixedDeltaTime = 1.0f / 60.0f;

		// The largest maps need minutes; a test that takes longer hangs.
		io.ConfigWatchdogWarning = io.ConfigWatchdogKillApp = FLT_MAX;
		io.ConfigWatchdogKillTest = spec.value("minutes", 20.0f) * 60.0f;
		Register(engine);
		RegisterControls(engine);

		const auto add = [&](const char* group, const char* list, void (*run)(ImGuiTestContext* ctx))
		{
			for (const json& sample : spec.value(list, json::array()))
			{
				samples.push_back(CreateScope<Sample>(Sample{ sample.at("name"), sample }));
				ImGuiTest* test =
					ImGuiTestEngine_RegisterTest(engine, group, samples.back()->Name.c_str(), __FILE__, __LINE__);
				test->SetOwnedName(samples.back()->Name.c_str());
				test->UserData = samples.back().get();
				test->TestFunc = run;
			}
		};
		add("scene", "scenes", &Walk);
		add("steps", "panels", &::Play);
		ImGuiTestEngine_Start(engine, ImGui::GetCurrentContext());

		ImVector<ImGuiTest*> tests;
		ImGuiTestEngine_GetTestList(engine, &tests);
		for (ImGuiTest* test : tests)
		{
			if (IsWanted(std::format("{}/{}", test->Category, test->Name), argc > 2 ? argv[2] : "all"))
				ImGuiTestEngine_QueueTest(engine, test, ImGuiTestRunFlags_RunFromCommandLine);
		}
		while (!ImGuiTestEngine_IsTestQueueEmpty(engine))
		{
			if (!Stage.Program->Frame())
				break;

			TakePicture();
			ImGuiTestEngine_PostSwap(engine);
		}
		json results = json::array();
		for (const ImGuiTest* test : tests)
		{
			if (test->Output.Status == ImGuiTestStatus_Unknown)
				continue;

			const bool good = test->Output.Status == ImGuiTestStatus_Success;
			failed += good ? 0 : 1;
			results.push_back({ { "test", std::format("{}/{}", test->Category, test->Name) }, { "ok", good } });
			std::cout << (good ? "ok    " : "FAIL  ") << test->Category << "/" << test->Name << std::endl;
		}
		if (results.empty())
		{
			std::cerr << "no test is called that" << std::endl;
			failed++;
		}
		const std::vector<std::string> messages = Work().Renderer().Device().Messages();
		for (const std::string& message : messages)
			std::cout << "device: " << message << std::endl;

		failed += messages.empty() ? 0 : 1;
		Stage.Report["results"] = results;
		Stage.Report["validated"] = Work().Renderer().Device().Caps.Validated;
		Stage.Report["messages"] = messages;
		std::ofstream(Stage.Out / "report.json", std::ios::binary | std::ios::trunc)
			<< Stage.Report.dump(1, '\t') << '\n';
		ImGuiTestEngine_Stop(engine);
	}
	catch (const std::exception& e)
	{
		std::cerr << "EditorTests: " << e.what() << std::endl;
		failed++;
	}
	Stage.Program.reset();
	if (engine)
		ImGuiTestEngine_DestroyContext(engine);
	return failed;
}
