#include "Bench.hpp"

#include "Editor/Core/Commands.hpp"
#include "Editor/MCP/Tools.hpp"
#include "Editor/Panels/Panels.hpp"
#include "Engine/Backend/ImGUI/UI/Shortcuts.hpp"

class NothingExporter : public Exporter
{
public:
	explicit NothingExporter(bool endless = false) : Endless(endless)
	{
		Name = Label = endless ? "endless" : "nothing";
		Extension = ".nothing";
	}

	std::function<void(JobContext&)> Begin(const World::Scene&, const ExportRequest&) override
	{
		return [endless = Endless](JobContext& job)
		{
			while (endless && !job.IsCancelled())
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
		};
	}

private:
	bool Endless = false;
};

static void Rest(ImGuiTestContext* ctx)
{
	vec3 before(FLT_MAX);
	for (int i = 0; i < 300 && glm::distance(before, Work().View.Position) > 1e-6f; i++)
	{
		before = Work().View.Position;
		ctx->Yield();
	}
}

// The test engine's wildcards do not see a combo, so the tables on screen are asked for one of that row.
static ImGuiID ComboOf(ImGuiTestContext* ctx, const std::string& row, const Property& property)
{
	const ImGuiWindow* panel = ctx->GetWindowByRef(row.substr(0, row.find("/**")).c_str());
	ImPool<ImGuiTable>& tables = ctx->UiContext->Tables;

	for (int i = 0; i < tables.GetMapSize(); i++)
	{
		const ImGuiTable* table = tables.TryGetMapData(i);
		if (!table)
			continue;

		ImGuiID id = ImHashStr("##value", 0, ImHashStr(property.Name.c_str(), 0, table->ID));
		if (property.Type == PropertyType::Asset)
			id = ImHashStr("##asset", 0, id);
		if (ctx->ItemExists(id) && ctx->ItemInfo(id).Window->RootWindow == panel)
			return id;
	}
	ctx->LogError("%s has no list to choose from", row.c_str());
	return 0;
}

static bool Change(ImGuiTestContext* ctx, const std::string& row, const Property& property, const json& now)
{
	const std::string field = row + "/##value";
	const auto type = [&](const std::string& part, float low, float high, float old)
	{
		const float quarter = glm::mix(low, high, 0.25f);
		const float value = std::abs(quarter - old) > 1e-2f ? quarter : glm::mix(low, high, 0.5f);
		ctx->ItemInputValue((field + part).c_str(), std::format("{:.3f}", value).c_str());
	};
	const auto choose = [&](std::string item)
	{
		ctx->ItemClick(ComboOf(ctx, row, property));
		ctx->Yield(2);

		// A slash would start another level of the reference.
		for (size_t i = item.find('/'); i != std::string::npos; i = item.find('/', i + 2))
			item.insert(i, 1, '\\');
		ctx->ItemClick(("//$FOCUSED/" + item).c_str());
	};
	const bool ranged = property.Max > property.Min;
	const float low = ranged ? property.Min : -4.0f;
	const float high = ranged ? std::min(property.Max, low + 8.0f) : 4.0f;

	switch (property.Type)
	{
	case PropertyType::Bool:
		ctx->ItemClick(field.c_str());
		return true;
	case PropertyType::Int:
		ctx->ItemInputValue(field.c_str(), now.get<int>() == static_cast<int>(low) + 2 ? 3 : static_cast<int>(low) + 2);
		return true;
	case PropertyType::Float:
		type("", low, high, now.get<float>());
		return true;
	case PropertyType::Vec2:
	case PropertyType::Vec3:
	case PropertyType::Vec4:
	case PropertyType::Rotation:
		type("/$$0/##value", low, high, now[0].get<float>());
		return true;
	case PropertyType::Color:
	case PropertyType::Color4:
		type("/##X", 0.0f, 1.0f, now[0].get<float>());
		return true;
	case PropertyType::String:
		if (property.Names)
			choose(property.Names().back());
		else
			ctx->ItemInputValue(field.c_str(), "another");
		return true;
	case PropertyType::Choice:
		choose(property.Options[now.get<size_t>() ? 0 : 1]);
		return true;
	case PropertyType::Pick:
	case PropertyType::Picks:
		if (const std::vector<std::string> names = property.Names(); !names.empty())
		{
			choose(names.back());
			return true;
		}
		return false;
	case PropertyType::Flags:
		choose(property.Options[0]);
		ctx->PopupCloseAll();
		return true;
	case PropertyType::Pairs:
		ctx->ItemClick((row + "/Add a key").c_str());
		return true;
	case PropertyType::Asset:
		for (const std::string& id : Work().Scene().Library.Ids(property.Asset))
		{
			if (id == now.get<std::string>())
				continue;

			const std::string name = Work().Scene().Library.FindAny(id)->Name;
			choose(std::format("{}##{}", name.empty() ? id : name, id));
			return true;
		}
		return false;
	}
	return false;
}

static void TryValue(ImGuiTestContext* ctx, const std::string& search, const std::string& row,
	const Property& property, const std::function<json()>& read)
{
	ctx->ItemInputValue(search.c_str(), Controls::Spaced(property.Name).c_str());
	ctx->Yield(2);

	const json before = read();
	if (!Change(ctx, row, property, before))
		ctx->LogError("there is no other %s to choose for %s", property.Asset.c_str(), property.Name.c_str());

	ctx->Yield(2);
	if (read() == before)
		ctx->LogError("%s stayed %s", row.c_str(), before.dump().c_str());

	IM_CHECK(read() != before);
	IM_CHECK(Work().IsChanged());
	ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Z);
	ctx->Yield(2);

	if (read() != before)
		ctx->LogError("%s was not taken back", row.c_str());
	IM_CHECK(read() == before);
}

static void AddAssets()
{
	Assets::Library& library = Work().Scene().Library;
	const Ref<Assets::Texture> texture = Assets::Texture::Create();

	texture->Id = "test/texture";
	texture->Width = texture->Height = 1;
	texture->Data = { 255, 0, 255, 255 };
	library.Add(texture);

	const Ref<Assets::Sound> sound = Assets::Sound::Create();
	sound->Id = "test/sound";
	library.Add(sound);

	const Ref<Assets::Bake> bake = Assets::Bake::Create();
	bake->Id = "test/bake";
	library.Add(bake);
	Work().NewMaterial();
	Work().ClearPast();
}

static void RegisterViewport(ImGuiTestEngine* engine)
{
	ImGuiTest* t = IM_REGISTER_TEST(engine, "view", "home_arrows_axes");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const ViewFrame& frame = View().Frame();
		const ImVec2 middle(frame.Min.x + frame.Size.x * 0.4f, frame.Min.y + frame.Size.y * 0.6f);
		const glm::quat turned = Work().View.Rotation;

		Work().View.Position = { 1, 4, 900 };
		ctx->MouseMoveToPos(middle);
		ctx->KeyPress(ImGuiKey_Home);
		Rest(ctx);
		IM_CHECK(Work().View.Rotation == turned);
		IM_CHECK_LT(glm::length(Work().View.Position), 150.0f);

		for (const vec3& corner : { vec3(-20, 0, -20), vec3(20, 0, -20), vec3(-20, 0, 20), vec3(20, 0, 20) })
		{
			ImVec2 at;
			IM_CHECK(frame.Project(corner, at));
			IM_CHECK(at.x > frame.Min.x && at.x < frame.Min.x + frame.Size.x);
			IM_CHECK(at.y > frame.Min.y && at.y < frame.Min.y + frame.Size.y);
		}
		const Camera start = Work().View;
		const vec3 up(0, 1, 0);

		ctx->MouseDown(ImGuiMouseButton_Right);
		for (const auto& [key, way] :
			{ std::pair(UI::KeyAt(Key_W), start.Forward()), std::pair(UI::KeyAt(Key_S), -start.Forward()),
				std::pair(UI::KeyAt(Key_D), start.Right()), std::pair(UI::KeyAt(Key_A), -start.Right()),
				std::pair(UI::KeyAt(Key_E), up), std::pair(UI::KeyAt(Key_Q), -up),
				std::pair(ImGuiKey_UpArrow, start.Forward()), std::pair(ImGuiKey_DownArrow, -start.Forward()),
				std::pair(ImGuiKey_RightArrow, start.Right()), std::pair(ImGuiKey_LeftArrow, -start.Right()) })
		{
			const vec3 from = Work().View.Position;
			ctx->KeyDown(key);
			ctx->Yield(15);
			ctx->KeyUp(key);
			Rest(ctx);

			const vec3 flown = Work().View.Position - from;
			IM_CHECK_GT(glm::length(flown), 0.05f);
			IM_CHECK_GT(glm::dot(glm::normalize(flown), way), 0.99f);
		}
		ctx->MouseUp(ImGuiMouseButton_Right);
		Rest(ctx);

		for (int side = 0; side < 6; side++)
		{
			Work().View.Position = { 7, 6, 9 };
			Work().View.LookAt({ 0, 0, 0 });
			ctx->Yield(3);

			const vec3 knob = View().Knob(side);
			ClickAt(ctx, ImVec2(knob.x, knob.y));
			Rest(ctx);

			vec3 axis(0.0f);
			axis[side / 2] = side % 2 ? 1.0f : -1.0f;
			IM_CHECK_GT(glm::dot(Work().View.Forward(), axis), 0.98f);
		}
	};

	t = IM_REGISTER_TEST(engine, "view", "menus");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Entity& start = Work().Create("Start", World::CameraComponent::TypeName);
		start.SetLocal({ .Position = vec3(5, 6, 7) });
		start.Get<World::CameraComponent>()->Start = true;

		const std::string camera = std::format("//###Viewport/{}  Perspective", Theme::Icon("video"));
		const auto look = [&](const char* item)
		{
			ctx->ItemClick(camera.c_str());
			ctx->Yield(2);
			ctx->ItemClick((std::string("//$FOCUSED/") + item).c_str());
			ctx->PopupCloseAll();
			Rest(ctx);
		};
		look("Go to Start");
		IM_CHECK_LT(glm::distance(Work().View.Position, vec3(5, 6, 7)), 1e-3f);

		for (const auto& [item, way] : { std::pair("Top", vec3(0, -1, 0)), std::pair("Bottom", vec3(0, 1, 0)),
				 std::pair("Left", vec3(1, 0, 0)), std::pair("Right", vec3(-1, 0, 0)),
				 std::pair("Front", vec3(0, 0, -1)), std::pair("Back", vec3(0, 0, 1)) })
		{
			look(item);
			IM_CHECK_GT(glm::dot(Work().View.Forward(), way), 0.98f);
		}
		Work().View.Position = { 1, 4, 900 };
		look("Focus Scene");
		IM_CHECK_LT(glm::length(Work().View.Position), 150.0f);

		const EntityId box = Work().Scene().FindByName("Box")->Id;
		Work().Select({ box });
		look("Focus Selected");
		IM_CHECK(Work().Selection() == std::vector{ box });
		IM_CHECK_LT(glm::length(Work().View.Position), 10.0f);

		ctx->ItemClick(std::format("//###Viewport/{}  Show", Theme::Icon("eye")).c_str());
		ctx->Yield(2);
		Picture(ctx, "view_show");

		Render::RenderSettings& shown = Work().Look;
		for (const auto& [item, on] : { std::pair("Fog", &shown.Fog), std::pair("Shadows", &shown.Shadows),
				 std::pair("Water", &shown.Water), std::pair("Map Sky", &shown.SkyMap),
				 std::pair("Decals", &shown.Decals), std::pair("Ambient Occlusion", &shown.Occlusion),
				 std::pair("Bloom", &shown.Bloom), std::pair("Tone Curve", &shown.ToneMap),
				 std::pair("Engine Lighting", &shown.IgnoreBake), std::pair("Grid", &shown.Grid),
				 std::pair("Collision Overlay", &shown.Collision), std::pair("Effect Markers", &shown.Effects),
				 std::pair("Transform Handles", &Work().ShowHandles), std::pair("Statistics", &Work().ShowStatistics) })
		{
			const bool was = *on;
			const std::string ref = std::string("//$FOCUSED/") + item;

			ctx->ItemClick(ref.c_str());
			ctx->Yield(2);
			IM_CHECK_EQ(*on, !was);
			ctx->ItemClick(ref.c_str());
			ctx->Yield(2);
			IM_CHECK_EQ(*on, was);
		}
		for (const auto& [item, value] : { std::pair("Off", Render::AntiAliasing::Off),
				 std::pair("FXAA", Render::AntiAliasing::FXAA), std::pair("TAA", Render::AntiAliasing::TAA) })
		{
			ctx->ItemClick((std::string("//$FOCUSED/") + item).c_str());
			ctx->Yield(2);
			IM_CHECK(shown.Smooth == value);
		}
		ctx->PopupCloseAll();
		ctx->KeyPress(ImGuiKey_W);
		Work().ShowHandles = false;
		DragHandle(ctx, 0, ImVec2(90.0f, 0.0f));
		IM_CHECK_EQ(Work().Scene().Find(box)->Local().Position.x, 0.0f);
	};

	t = IM_REGISTER_TEST(engine, "view", "icons");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		ctx->KeyPress(ImGuiKey_Q);

		float x = -4.0f;
		for (const char* kind : { World::LightComponent::TypeName, World::EffectComponent::TypeName,
				 World::SoundComponent::TypeName, World::CameraComponent::TypeName })
		{
			Entity& entity = Work().Create(kind, kind);
			const EntityId id = entity.Id;

			entity.SetLocal({ .Position = vec3(x, 3.0f, 0.0f) });
			Work().Select({});
			ctx->Yield(3);
			ClickAt(ctx, On({ x, 3.0f, 0.0f }));
			IM_CHECK(Work().Selection() == std::vector{ id });
			Work().Scene().Find(id)->SetLocal({ .Position = vec3(x, 4.2f, 0.0f) });
			Work().Select({});
			ctx->Yield(3);
			ClickAt(ctx, On({ x, 3.0f, 0.0f }));
			IM_CHECK(!Work().IsSelected(id));
			ClickAt(ctx, On({ x, 4.2f, 0.0f }));
			IM_CHECK(Work().Selection() == std::vector{ id });
			x += 1.5f;
		}
		Picture(ctx, "view_icons");
		Work().Select({});
		Work().GameView = true;
		ctx->Yield(3);
		ClickAt(ctx, On({ -4.0f, 4.2f, 0.0f }));
		IM_CHECK(Work().Selection().empty());
	};
}

static void RegisterDetails(ImGuiTestEngine* engine)
{
	ImGuiTest* t = IM_REGISTER_TEST(engine, "panels", "every_property");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		AddAssets();

		int tried = 0;
		for (const World::ComponentType* type : World::ComponentTypes::All())
		{
			if (type->Name == World::EnvironmentComponent::TypeName)
				continue;

			const EntityId id = Work().Create(type->Label, type->Name).Id;
			Work().ClearPast();
			Work().Select({ id });
			Work().ShowPanel("Details");
			ctx->Yield(3);

			for (const Property& property : type->Properties)
			{
				if (property.ReadOnly)
					continue;

				TryValue(ctx, "//###Details/details/##search", "//###Details/**/" + property.Name, property, [&]
					{ return Properties::Read(property, Work().Scene().Find(id)->Find(type->Name)->Object()); });
				if (ctx->IsError())
					return;

				tried++;
			}
		}
		ctx->ItemInputValue("//###Details/details/##search", "");
		Stage.Report["properties"] = tried;
	};

	t = IM_REGISTER_TEST(engine, "panels", "world_settings");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		AddAssets();
		Work().ShowPanel("World Settings");
		ctx->Yield(3);

		const char* search = "//###World Settings/world/##search";
		const World::ComponentType* type = World::ComponentTypes::Find(World::EnvironmentComponent::TypeName);

		for (const Property& property : type->Properties)
		{
			TryValue(ctx, search, "//###World Settings/**/##rows/" + property.Name, property,
				[&] { return Properties::Read(property, Work().Scene().Environment()->Object()); });
			if (ctx->IsError())
				return;
		}
		ctx->ItemInputValue(search, "Exposure");
		ctx->ItemInputValue("//###World Settings/**/##rows/Exposure/##value", "3.000");
		IM_CHECK_EQ(Work().Scene().Environment()->Exposure, 3.0f);
		ctx->ItemClick("//###World Settings/**/##rows/Exposure/Back to the default/###button");
		ctx->Yield(2);
		IM_CHECK_EQ(Work().Scene().Environment()->Exposure, World::EnvironmentComponent().Exposure);

		Work().ClearPast();
		for (const Property& property : Render::RenderSettings::Describe())
		{
			if (property.Name == "Raw")
				continue;

			ctx->ItemInputValue(search, Controls::Spaced(property.Name).c_str());
			ctx->Yield(2);

			const json before = Properties::Read(property, &Work().Look);
			IM_CHECK(Change(ctx, "//###World Settings/**/##quality/" + property.Name, property, before));
			ctx->Yield(2);

			if (Properties::Read(property, &Work().Look) == before)
				ctx->LogError("%s did not change", property.Name.c_str());

			IM_CHECK(Properties::Read(property, &Work().Look) != before);
			Work().Look = {};
		}
		IM_CHECK(!Work().IsChanged());
		ctx->ItemInputValue(search, "");
	};

	t = IM_REGISTER_TEST(engine, "panels", "transform");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		const auto local = [&] { return Work().Scene().Find(box)->Local(); };

		Work().Select({ box });
		Work().ShowPanel("Details");
		ctx->Yield(3);
		ctx->ItemInputValue("//###Details/details/##search", "");
		ctx->Yield(2);

		const auto put = [&](int row, int axis, const char* value)
		{
			ctx->ItemInputValue(std::format("//###Details/**/$${}/##value/$${}/##value", row, axis).c_str(), value);
			ctx->Yield(2);
		};
		put(0, 0, "3.25");
		IM_CHECK(local().Position == vec3(3.25f, 0.5f, 0.0f));
		put(1, 1, "90");
		IM_CHECK_GT(std::abs(glm::dot(local().Rotation, glm::angleAxis(glm::radians(90.0f), vec3(0, 1, 0)))), 0.9999f);
		put(2, 0, "2");
		IM_CHECK(local().Scale == vec3(2, 1, 1));
		ctx->ItemClick("//###Details/**/Scales all three together/###button");
		put(2, 0, "4");
		IM_CHECK(local().Scale == vec3(4, 2, 2));
		ctx->ItemClick("//###Details/**/Scales all three together/###button");
		ctx->ItemClick("//###Details/**/$$0/Back to the default/###button");
		ctx->Yield(2);
		IM_CHECK(local().Position == vec3(0.0f));
		IM_CHECK_EQ(Work().Past().Position(), 5u);

		ctx->ItemInputValue("//###Details/##name", "Crate");
		ctx->Yield(2);
		IM_CHECK_STR_EQ(Work().Scene().Find(box)->Name.c_str(), "Crate");
		ctx->ItemClick("//###Details/Shown or hidden/###button");
		ctx->Yield(2);
		IM_CHECK(!Work().Scene().Find(box)->IsShown());
		UndoAll(ctx);
		IM_CHECK(local() == World::Transform{ .Position = vec3(0.0f, 0.5f, 0.0f) });

		Work().Select({ Work().Create("Lamp", World::LightComponent::TypeName).Id });
		ctx->Yield(3);
		ctx->ItemInputValue("//###Details/**/Range/##value", "-5");
		ctx->Yield(2);
		IM_CHECK_EQ(Work().Active()->Get<World::LightComponent>()->Range, 0.01f);
	};

	t = IM_REGISTER_TEST(engine, "panels", "materials");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const std::string paint = Work().NewMaterial();
		Entity& box = *Work().Scene().FindByName("Box");

		box.Get<World::MeshComponent>()->Material = paint;
		Work().Scene().Changed(*box.Find(World::MeshComponent::TypeName));
		Work().ClearPast();
		Work().Select({ box.Id });
		Work().ShowPanel("Details");
		ctx->Yield(3);

		const char* search = "//###Details/details/##search";
		ctx->ItemInputValue(search, "Roughness");
		ctx->Yield(2);
		ctx->ItemClick(ctx->GetID("$$0/##material", ctx->WindowInfo("//###Details/##details").ID));
		ctx->Yield(2);

		const auto edits = [&] { return Work().Scene().MaterialEdits.at(paint); };
		const json before = edits();

		ctx->ItemInputValue("//###Details/**/Roughness/##value", "0.250");
		ctx->Yield(2);
		IM_CHECK_EQ(edits().value("Roughness", 0.0f), 0.25f);
		IM_CHECK_EQ(Work().Scene().Library.FindMaterial(paint)->Roughness, 0.25f);
		Picture(ctx, "details_material");
		IM_CHECK(!ctx->ItemExists("//###Details/**/Take all back"));
		UndoAll(ctx);
		IM_CHECK(edits() == before);

		const Ref<Assets::Material> brought = Assets::Material::Create();
		brought->Id = "test/paint";
		Work().Scene().Library.Add(brought);
		box.Get<World::MeshComponent>()->Material = brought->Id;
		Work().Scene().Changed(*box.Find(World::MeshComponent::TypeName));
		Work().EditMaterial(brought->Id, "Roughness", 0.125f);
		ctx->Yield(3);
		ctx->ItemClick("//###Details/**/Take all back");
		ctx->Yield(2);
		IM_CHECK(!Work().Scene().MaterialEdits.contains("test/paint"));
		ctx->ItemInputValue(search, "Mesh");
		ctx->ItemClick("//###Details/**/Mesh/##value/Show in the Content Browser/###button");
		ctx->Yield(4);

		Frame* panel = Registry::Find<Frame>("Content Browser");
		IM_CHECK(panel != nullptr);
		IM_CHECK_STR_EQ(dynamic_cast<ContentBrowser&>(*panel).Selected().c_str(), "engine/Cube");
		ctx->ItemInputValue(search, "");
	};
}

static void RegisterSeveral(ImGuiTestEngine* engine)
{
	ImGuiTest* t = IM_REGISTER_TEST(engine, "panels", "parent_and_child");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		const EntityId ball = Work().Scene().FindByName("Ball")->Id;
		const auto local = [](EntityId id) { return Work().Scene().Find(id)->Local(); };

		IM_CHECK(Work().Move({ ball }, box, 0));
		Work().ClearPast();

		const World::Transform below = local(ball);
		Work().Select({ box, ball });
		ctx->KeyPress(ImGuiKey_W);
		DragHandle(ctx, 0, ImVec2(90.0f, 0.0f));
		IM_CHECK_GT(local(box).Position.x, 0.2f);
		IM_CHECK_LT(local(box).Position.x, 3.0f);
		IM_CHECK(local(box).Position.y == 0.5f && local(box).Position.z == 0.0f);
		IM_CHECK(local(ball) == below);
		UndoAll(ctx);
		Work().Select({ ball, box });
		Work().ShowPanel("Details");
		ctx->Yield(3);
		ctx->ItemInputValue("//###Details/**/$$0/##value/$$0/##value", "3");
		ctx->Yield(2);
		IM_CHECK_EQ(local(box).Position.x, 3.0f);
		IM_CHECK(local(ball) == below);
		UndoAll(ctx);

		const EntityId floor = Work().Scene().FindByName("Floor")->Id;
		IM_CHECK(Work().Move({ floor }, box, 0));
		const World::Transform top = local(box);
		Work().Select({ box, floor, ball });
		ctx->Yield(3);
		ctx->ItemInputValue("//###Details/**/$$0/##value/$$0/##value", "4");
		ctx->Yield(2);
		IM_CHECK_EQ(local(ball).Position.x, 4.0f);
		IM_CHECK_EQ(local(floor).Position.x, 4.0f - below.Position.x);
		IM_CHECK(local(box) == top);
		Work().SetLocked({ box }, true);
		Work().Select({ box, ball });
		ctx->KeyPress(ImGuiKey_W);
		DragHandle(ctx, 0, ImVec2(90.0f, 0.0f));
		IM_CHECK_GT(local(ball).Position.x, 4.2f);
		IM_CHECK(local(box) == top);
	};

	t = IM_REGISTER_TEST(engine, "view", "handles_on_a_mirrored_box");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Entity& box = *Work().Scene().FindByName("Box");
		box.SetLocal({ .Position = vec3(0.0f, 0.5f, 0.0f), .Scale = vec3(1.0f, -1.0f, 1.0f) });
		Work().ClearPast();
		Work().Select({ box.Id });
		ctx->KeyPress(ImGuiKey_E);
		DragHandle(ctx, 1, ImVec2(70.0f, 0.0f));
		IM_CHECK(box.Local().Scale == vec3(1.0f, -1.0f, 1.0f));
		IM_CHECK(box.Local().Rotation != glm::quat(1, 0, 0, 0));
		IM_CHECK_GT((box.Local().Rotation * vec3(0.0f, 1.0f, 0.0f)).y, 0.999f);
		ctx->KeyPress(ImGuiKey_R);
		DragHandle(ctx, 1, ImVec2(0.0f, 60.0f));
		IM_CHECK_LT(box.Local().Scale.y, -1.0f);
		IM_CHECK(box.Local().Scale.x == 1.0f && box.Local().Scale.z == 1.0f);
	};

	t = IM_REGISTER_TEST(engine, "view", "focus_shows_a_group");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Entity& box = *Work().Scene().FindByName("Box");
		Entity& ball = *Work().Scene().FindByName("Ball");

		box.SetLocal({ .Position = vec3(-50.0f, 0.5f, 0.0f) });
		ball.SetLocal({ .Position = vec3(50.0f, 0.5f, 0.0f) });
		Work().Select({ box.Id, ball.Id });
		Work().GroupSelected();
		ctx->MouseMoveToPos(On({ 1, 0.5f, 0 }));
		ctx->KeyPress(ImGuiKey_F);
		Rest(ctx);

		const ViewFrame& frame = View().Frame();
		for (const Entity* entity : { &box, &ball })
		{
			const ImVec2 at = On(vec3(entity->World()[3]));
			IM_CHECK(at.x > frame.Min.x && at.x < frame.Min.x + frame.Size.x);
			IM_CHECK(at.y > frame.Min.y && at.y < frame.Min.y + frame.Size.y);
		}
		IM_CHECK_GT(glm::distance(Work().View.Position, vec3(0.0f)), 50.0f);
	};

	t = IM_REGISTER_TEST(engine, "panels", "keys_of_several");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		std::vector<EntityId> made;
		for (const char* name : { "one", "two" })
		{
			Entity& entity = Work().Create(name, World::DataComponent::TypeName);
			entity.Get<World::DataComponent>()->Values = { { "count", "1" }, { "targetname", name } };
			made.push_back(entity.Id);
		}
		const auto keys = [&](size_t i) { return Work().Scene().Find(made[i])->Get<World::DataComponent>()->Values; };
		Work().Scene().Find(made[0])->Get<World::DataComponent>()->Values["only"] = "here";
		Work().ClearPast();
		Work().Select(made);
		Work().ShowPanel("Details");
		ctx->Yield(3);
		ctx->ItemInputValue("//###Details/**/Values/count/##value", "5");
		ctx->Yield(2);
		IM_CHECK((keys(0) == Pairs{ { "count", "5" }, { "only", "here" }, { "targetname", "one" } }));
		IM_CHECK((keys(1) == Pairs{ { "count", "5" }, { "targetname", "two" } }));
		ctx->ItemInput("//###Details/**/Values/count/##key");
		ctx->KeyCharsReplace("amount");
		ctx->KeyPress(ImGuiKey_Tab);
		ctx->Yield(4);
		IM_CHECK((keys(0) == Pairs{ { "amount", "5" }, { "only", "here" }, { "targetname", "one" } }));
		IM_CHECK((keys(1) == Pairs{ { "amount", "5" }, { "targetname", "two" } }));
		ctx->KeyCharsReplaceEnter("7");
		ctx->Yield(4);
		IM_CHECK_STR_EQ(keys(0).at("amount").c_str(), "7");
		IM_CHECK_STR_EQ(keys(1).at("amount").c_str(), "7");
		IM_CHECK(!Work().Past().IsOpen());
		ctx->ItemInput("//###Details/**/Values/targetname/##key");
		ctx->KeyCharsReplace("wanted");
		ctx->ItemClick("//###Details/**/Values/amount/##value");
		ctx->KeyCharsReplaceEnter("9");
		ctx->Yield(4);

		const Pairs typed = { { "amount", "9" }, { "only", "here" }, { "wanted", "one" } };
		IM_CHECK(keys(0) == typed);
		IM_CHECK(!Work().Past().IsOpen());
		Work().Undo();
		Work().Redo();
		IM_CHECK(keys(0) == typed);
		Work().Select({ made[0] });
		ctx->Yield(3);
		ctx->ItemInput("//###Details/**/Values/only/##key");
		ctx->KeyCharsReplace("other");
		ctx->ItemClick("//###Details/**/Values/only/Remove/###button");
		ctx->Yield(4);
		IM_CHECK((keys(0) == Pairs{ { "amount", "9" }, { "wanted", "one" } }));
		UndoAll(ctx);
		IM_CHECK((keys(1) == Pairs{ { "count", "1" }, { "targetname", "two" } }));
	};
}

static void RegisterLists(ImGuiTestEngine* engine)
{
	ImGuiTest* t = IM_REGISTER_TEST(engine, "panels", "outliner_menu");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		ctx->ItemClick(Row(box).c_str(), ImGuiMouseButton_Right);
		ctx->Yield(2);
		ctx->ItemClick("//$FOCUSED/Delete");
		ctx->Yield(2);
		IM_CHECK(!Work().Scene().Find(box));
		IM_CHECK(!ctx->ItemExists(Row(box).c_str()));
		UndoAll(ctx);
		IM_CHECK(Work().Scene().Find(box) != nullptr);
		ctx->ItemInputValue("//###Outliner/outliner/##search", "Box");
		ctx->Yield(3);
		IM_CHECK(ctx->ItemExists(Row(box).c_str()));
		Work().Rename(box, "Crate");
		ctx->Yield(3);
		IM_CHECK(!ctx->ItemExists(Row(box).c_str()));
		ctx->ItemInputValue("//###Outliner/outliner/##search", "");
	};

	t = IM_REGISTER_TEST(engine, "panels", "content_browser_follows");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		AddAssets();
		Work().ShowPanel("Content Browser");
		Work().RunCommand("Editor.ShowAsset", { "test/texture" });
		ctx->Yield(4);
		IM_CHECK(ctx->ItemExists(Tile("test/texture")));
		Work().NewEmptyScene();
		ctx->Yield(4);
		IM_CHECK(ctx->ItemExists(Tile("engine")));
	};

	t = IM_REGISTER_TEST(engine, "edit", "shortcuts_by_panel");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		Work().Select({ box });
		Work().ShowPanel("Preferences");
		ctx->Yield(3);
		ctx->ItemClick("//###Preferences/**/Shortcuts");
		ctx->Yield(2);
		ctx->ItemInputValue("//###Preferences/**/shortcuts/##search", "Edit.Delete");
		ctx->Yield(2);
		ctx->ItemClick("//###Preferences/**/Edit.Delete/Delete");
		ctx->KeyPress(ImGuiKey_X);
		ctx->Yield(3);
		IM_CHECK_STR_EQ(Registry::Find<Command>("Edit.Delete")->Shortcut.c_str(), "X");
		IM_CHECK(Work().Scene().Find(box) != nullptr);
		ctx->ItemInputValue("//###Preferences/**/shortcuts/##search", "");
		ctx->MouseMoveToPos(On({ 0, 3, 0 }));
		ctx->KeyPress(ImGuiKey_X);
		ctx->Yield(2);
		IM_CHECK(!Work().Scene().Find(box));
		Shortcuts::Reset(Work().Settings("Shortcuts"), "Edit.Delete");
	};

	t = IM_REGISTER_TEST(engine, "panels", "outliner_rows");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		const auto shown = [](EntityId id) { return Work().Scene().Find(id)->IsShown(); };
		const auto press = [&](ImGuiKeyChord keys)
		{
			ctx->MouseMoveToPos(On({ 0, 3, 0 }));
			ctx->KeyPress(keys);
			ctx->Yield(2);
		};
		Work().Select({ box });
		press(ImGuiMod_Ctrl | ImGuiKey_D);

		const EntityId copy = Work().Selection().front();
		IM_CHECK_NE(copy, box);
		press(ImGuiMod_Shift | ImGuiKey_E);
		IM_CHECK_EQ(Work().Selection().size(), 2u);
		press(ImGuiKey_H);
		IM_CHECK(!shown(box) && !shown(copy));
		press(ImGuiMod_Ctrl | ImGuiKey_H);
		IM_CHECK(shown(box) && shown(copy));
		Work().Select({ box, copy });
		press(ImGuiMod_Ctrl | ImGuiKey_G);
		IM_CHECK(Work().Scene().Find(box)->Parent() != nullptr);

		const EntityId group = Work().Scene().Find(box)->Parent()->Id;

		const std::string eye = std::format("//###Outliner/**/$${}/Shown or hidden/###button", group);
		ctx->ItemClick(eye.c_str());
		ctx->Yield(2);
		IM_CHECK(!shown(box) && !shown(copy) && Work().Scene().Find(box)->Visible);
		ctx->ItemClick(eye.c_str());
		ctx->Yield(2);
		IM_CHECK(shown(box) && shown(copy));

		Work().View.Position = { 1, 4, 300 };
		ctx->ItemDoubleClick(Row(box).c_str());
		Rest(ctx);
		IM_CHECK(Work().Selection() == std::vector{ box });
		IM_CHECK_LT(glm::length(Work().View.Position), 20.0f);

		Work().Select({});
		ctx->ItemClick(std::format("//###Outliner/**/$${}/##fold", group).c_str());
		ctx->Yield(3);
		IM_CHECK(!ctx->ItemExists(Row(box).c_str()));
		Work().Select({ box });
		ctx->Yield(4);
		IM_CHECK(ctx->ItemExists(Row(box).c_str()));

		EntityId last = 0;
		for (int i = 0; i < 150; i++)
			last = Work().Create(std::format("Filler {}", i)).Id;

		Work().Select({ box });
		ctx->Yield(4);
		IM_CHECK(!ctx->ItemExists(Row(last).c_str()));
		Work().Select({ last });
		ctx->Yield(4);
		Picture(ctx, "outliner_scrolled");
		IM_CHECK(ctx->ItemExists(Row(last).c_str()));
		IM_CHECK(!ctx->ItemExists(Row(box).c_str()));
	};

	t = IM_REGISTER_TEST(engine, "panels", "output_log_scrolls");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Fresh(ctx);
		Work().ShowPanel("Output Log");
		OutputLog::Clear();

		int written = 0;
		const auto write = [&](int count)
		{
			for (int i = 0; i < count; i++)
				OutputLog::Hear(std::format("line {}", written++));
			ctx->Yield(4);
		};
		write(8100);
		IM_CHECK_EQ(OutputLog::Last(20000).size(), OutputLog::MaxLines);
		IM_CHECK_STR_EQ(OutputLog::Last(1).front().Text.c_str(), "line 8099");

		const ImGuiWindow* lines = ctx->WindowInfo("//###Output Log/##lines").Window;
		IM_CHECK(lines != nullptr);
		IM_CHECK_EQ(lines->Scroll.y, lines->ScrollMax.y);
		ctx->MouseMoveToPos(lines->Rect().GetCenter());
		ctx->MouseWheelY(3.0f);
		ctx->Yield(4);

		const float before = lines->Scroll.y;
		const float height = lines->ContentSize.y / static_cast<float>(OutputLog::MaxLines);

		IM_CHECK_LT(before, lines->ScrollMax.y);
		write(20);
		IM_CHECK_LT(std::abs(before - lines->Scroll.y - height * 20.0f), height * 0.5f);
		ctx->ItemClick("//###Output Log/Follow");
		write(1);
		IM_CHECK_EQ(lines->Scroll.y, lines->ScrollMax.y);

		ctx->ItemClick("//###Output Log/Clear");
		OutputLog::Hear(std::string(2000, 'x') + " " + std::string(2000, 'y'));
		ctx->Yield(4);
		IM_CHECK_GT(lines->ScrollMax.x, 0.0f);
		ctx->ItemClick("//###Output Log/Wrap");
		ctx->Yield(4);
		IM_CHECK_EQ(lines->ScrollMax.x, 0.0f);
		ctx->ItemClick("//###Output Log/Wrap");
		OutputLog::Clear();
	};
}

void RegisterControls(ImGuiTestEngine* engine)
{
	RegisterViewport(engine);
	RegisterDetails(engine);
	RegisterSeveral(engine);
	RegisterLists(engine);

	ImGuiTest* t = IM_REGISTER_TEST(engine, "file", "work_while_reading");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const std::filesystem::path file = Stage.Out / "reading.iz";
		IM_CHECK(Work().Save(file));
		const auto there = [](const char* name) { return Work().Scene().FindByName(name) != nullptr; };
		Fresh(ctx);
		Work().Open(file);
		Work().NewEmptyScene();
		Work().Create("Precious");
		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK(there("Precious") && !there("Box"));

		for (const bool keep : { true, false })
		{
			Fresh(ctx);
			Work().Open(file);
			Work().Create("Precious");
			IM_CHECK(Settle(ctx, 60.0));
			ctx->Yield(3);
			IM_CHECK(there("Precious"));
			ctx->ItemClick(keep ? "//$FOCUSED/Cancel" : "//$FOCUSED/Don't save");
			ctx->Yield(3);
			IM_CHECK_EQ(there("Precious"), keep);
			IM_CHECK_EQ(there("Box"), !keep);
		}
	};

	t = IM_REGISTER_TEST(engine, "file", "asked_while_reading");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const std::filesystem::path file = Stage.Out / "asked.iz";
		IM_CHECK(Work().Save(file));
		const auto there = [](const char* name) { return Work().Scene().FindByName(name) != nullptr; };
		const auto answer = [ctx](const char* button)
		{
			ctx->Yield(3);
			ctx->ItemClick(std::format("//$FOCUSED/{}", button).c_str());
			ctx->Yield(3);
		};
		Fresh(ctx);
		Work().Open(file);
		Work().Open(file);
		Work().Create("Precious");
		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK(there("Precious") && Work().IsAsking());

		const size_t errors = Errors();
		Window::OnDrop({ file });
		IM_CHECK_EQ(Errors(), errors + 1);
		answer("Don't save");
		IM_CHECK(there("Box") && !there("Precious") && !Work().IsAsking());

		Work().Reload();
		Work().Create("Precious");
		IM_CHECK(Settle(ctx, 60.0));
		answer("Save");
		IM_CHECK(there("Precious") && !Work().IsChanged());
		Work().Reload();
		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK(there("Precious"));

		Work().Open(file);
		Work().Create("Second");
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_N);
		IM_CHECK(Settle(ctx, 60.0));
		answer("Don't save");
		IM_CHECK(!there("Box") && !there("Second") && !Work().IsAsking());

		Tools tools(Work(), MCP::Access({ Stage.Out }), Stage.Program.get());
		MCP::Server server("");

		tools.Register(server);
		server.Wait = [ctx]
		{
			if (!Work().Scene().FindByName("Meanwhile"))
				Work().Create("Meanwhile");
			ctx->Yield();
		};
		const json call = { { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "tools/call" },
			{ "params", { { "name", "open_file" }, { "arguments", { { "path", file.string() } } } } } };
		const std::string told = server.Handle(call.dump());

		IM_CHECK(told.contains("until they answer"));
		answer("Cancel");
		Registry::Add<Exporter>("Tests", CreateScope<NothingExporter>());
		Work().AskUnsaved([] { }, {});

		json written = { { "jsonrpc", "2.0" }, { "id", 2 }, { "method", "tools/call" },
			{ "params", { { "name", "export" }, { "arguments", { { "exporter", "nothing" }, { "path", "" } } } } } };
		written["params"]["arguments"]["path"] = (Stage.Out / "asked.nothing").string();
		const std::string exported = server.Handle(written.dump());
		IM_CHECK_STR_EQ(exported.contains("\"isError\":false") ? "" : exported.c_str(), "");
		answer("Cancel");
		Registry::Add<Exporter>("Tests", CreateScope<NothingExporter>(true));
		written["params"]["arguments"]["exporter"] = "endless";
		server.Wait = [ctx]
		{
			for (const Ref<Job>& job : Jobs::List())
				job->Cancel();
			ctx->Yield();
		};
		const std::string stopped = server.Handle(written.dump());
		IM_CHECK_STR_EQ(stopped.contains("it was cancelled") ? "" : stopped.c_str(), "");
		Registry::RemovePlugin("Tests");
		IM_CHECK(there("Meanwhile") && !there("Box"));
		Fresh(ctx);
		server.Wait = [ctx] { ctx->Yield(); };
		Work().Open(file);

		const std::string opened = server.Handle(call.dump());
		IM_CHECK_STR_EQ(opened.contains("\"isError\":false") ? "" : opened.c_str(), "");
		IM_CHECK(there("Box"));
	};

	t = IM_REGISTER_TEST(engine, "play", "starts_and_leaves_no_trace");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const size_t entities = Work().Scene().Count();
		ctx->KeyPress(ImGuiMod_Alt | ImGuiKey_P);
		ctx->Yield(10);
		IM_CHECK(Work().Game() != nullptr);
		IM_CHECK(Work().Game()->Time() > 0.0f);
		IM_CHECK(Mouse::IsTaken());
		IM_CHECK(Commands::Run(Work(), "Play.Pause"));
		ctx->Yield(2);

		const float paused = Work().Game()->Time();
		ctx->Yield(5);
		IM_CHECK_EQ(Work().Game()->Time(), paused);
		IM_CHECK(!Mouse::IsTaken());
		IM_CHECK(Commands::Run(Work(), "Play.Stop"));
		ctx->Yield(2);
		IM_CHECK(Work().Game() == nullptr);
		IM_CHECK_EQ(Work().Scene().Count(), entities);
	};

	t = IM_REGISTER_TEST(engine, "file", "dropped_on_changes");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		std::vector<std::filesystem::path> files;
		for (const char* name : { "First", "Second", "Third" })
		{
			Shapes(ctx);
			Work().Create(name);
			files.push_back(Stage.Out / std::format("{}.iz", name));
			IM_CHECK(Work().Save(files.back()));
		}
		const auto there = [](const char* name) { return Work().Scene().FindByName(name) != nullptr; };
		Fresh(ctx);
		Work().Create("Lamp", World::LightComponent::TypeName);
		Window::OnDrop(files);
		ctx->Yield(3);
		IM_CHECK(Work().IsAsking() && there("Lamp"));
		ctx->ItemClick("//$FOCUSED/Don't save");
		ctx->Yield(3);
		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK(!Work().IsAsking() && !there("Lamp"));
		IM_CHECK(there("First") && there("Second") && there("Third"));

		Fresh(ctx);
		Work().Create("Lamp", World::LightComponent::TypeName);
		IM_CHECK(Work().Save(Stage.Out / "lamp.iz"));
		ctx->Yield(2);
		ctx->ItemInput("//###Details/##name");
		ctx->KeyCharsReplace("Torch");
		Window::OnDrop({ files.front() });
		ctx->Yield(4);
		IM_CHECK(Work().IsAsking() && there("Torch"));
		ctx->ItemClick("//$FOCUSED/Cancel");
		ctx->Yield(3);
		IM_CHECK(there("Torch") && !there("First"));
	};

	t = IM_REGISTER_TEST(engine, "file", "closing_while_typing");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const EntityId box = Work().Scene().FindByName("Box")->Id;
		IM_CHECK(Work().Save(Stage.Out / "typed.iz"));
		Work().Select({ box });
		ctx->Yield(2);
		ctx->ItemInput("//###Details/##name");
		ctx->KeyCharsReplace("Crate");
		IM_CHECK_STR_EQ(Work().Scene().Find(box)->Name.c_str(), "Box");
		Window::Close();
		ctx->Yield(4);
		IM_CHECK_STR_EQ(Work().Scene().Find(box)->Name.c_str(), "Crate");
		IM_CHECK(Window::Open && Work().IsAsking());
		Window::Close();
		ctx->Yield(2);
		ctx->ItemClick("//$FOCUSED/Cancel");
		ctx->Yield(3);
		IM_CHECK(Window::Open && !Work().IsAsking());

		ctx->ItemInput("//###Details/##name");
		ctx->KeyCharsReplace("Chest");

		const ImRect rows = ctx->ItemInfo(Row(Work().Scene().Roots().back()->Id).c_str()).RectFull;
		ClickAt(ctx, ImVec2(rows.GetCenter().x, rows.Max.y + rows.GetHeight() * 2.0f));
		IM_CHECK(Work().Selection().empty());
		IM_CHECK_STR_EQ(Work().Scene().Find(box)->Name.c_str(), "Chest");

		const EntityId other = Work().Scene().Roots().back()->Id;
		const std::string own = Work().Scene().Find(other)->Name;

		for (const bool menu : { true, false })
		{
			const std::string name = menu ? "Barrel" : "Basket";
			Work().Select({ box });
			ctx->Yield(2);
			ctx->ItemInput("//###Details/##name");
			ctx->KeyCharsReplace(name.c_str());

			if (menu)
				ctx->ItemClick(Row(other).c_str(), ImGuiMouseButton_Right);
			else
				Work().Select({ other });

			ctx->Yield(3);
			IM_CHECK(Work().Selection() == std::vector{ other });
			menu ? ctx->PopupCloseAll() : ctx->KeyPress(ImGuiKey_Enter);
			ctx->Yield(2);
			IM_CHECK_STR_EQ(Work().Scene().Find(box)->Name.c_str(), name.c_str());
			IM_CHECK_STR_EQ(Work().Scene().Find(other)->Name.c_str(), own.c_str());
		}
		Work().Select({ box });
		ctx->MouseMoveToPos(On({ 0, 3, 0 }));
		ctx->KeyPress(ImGuiMod_Shift | ImGuiKey_G);
		ctx->Yield(2);
		IM_CHECK(View().IsBusy());
		Window::Close();
		ctx->Yield(3);
		IM_CHECK(Window::Open && !Work().IsAsking());
		Window::Close();
		ctx->Yield(3);
		IM_CHECK(Window::Open && Work().IsAsking());
		IM_CHECK(!View().IsBusy());
		ctx->ItemClick("//$FOCUSED/Cancel");
		ctx->Yield(3);
	};

	t = IM_REGISTER_TEST(engine, "file", "settings_by_hand");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Fresh(ctx);
		Interface& look = Stage.Program->Look();
		look.SaveSettings();
		const json before = Work().Config;
		Work().Settings("Viewport") = { { "Speed", "fast" }, { "FieldOfView", 0 }, { "MoveStep", 0 },
			{ "RotateStep", -5 }, { "Local", 3 }, { "Statistics", "yes" } };
		Work().Settings("Interface")["Scale"] = "large";
		Work().Settings("Graphics")["VSync"] = 1;
		Work().Settings("Saving")["AutosaveMinutes"] = json::array();
		look.LoadSettings();
		IM_CHECK_EQ(Work().View.FieldOfView, 10.0f);
		IM_CHECK_EQ(Work().Handles.MoveStep, 0.001f);
		IM_CHECK_EQ(Work().Handles.RotateStep, 0.1f);
		IM_CHECK(!Work().Handles.Local && !Work().ShowStatistics);
		Work().ShowPanel("Preferences");
		ctx->Yield(4);
		Work().Config = before;
		look.LoadSettings();
		ctx->Yield(4);
		IM_CHECK_GT(Work().View.FieldOfView, 10.0f);
	};

	t = IM_REGISTER_TEST(engine, "file", "notices_beside_an_old_one");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Fresh(ctx);
		Notifications::Clear();
		Work().Notify("still to be read", true);
		Work().Notify("clicked away");
		Notifications::List.back().Duration = 0.0f;

		const uint64_t kept = Notifications::List.front().ID;
		ctx->Yield(3);
		IM_CHECK_EQ(Notifications::List.size(), 1u);

		const ImGuiWindow* window = ImGui::FindWindowByName(std::format("##notification{}", kept).c_str());
		IM_CHECK(window && window->Active);
		Notifications::Clear();
	};

	t = IM_REGISTER_TEST(engine, "file", "a_group_drops_to_the_floor");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Entity& box = *Work().Scene().FindByName("Box");
		const float stood = Work().Scene().BoundsOf(box).Min.y;

		Work().Select({ box.Id });
		Work().GroupSelected();

		Entity& group = *Work().Active();
		IM_CHECK(&group != &box);
		mat4 world = group.World();
		world[3].y += 5.0f;
		group.SetWorld(world);
		Work().DropToFloor();
		ctx->Yield();
		IM_CHECK_LT(std::abs(Work().Scene().BoundsOf(box).Min.y - stood), 0.01f);
	};

	t = IM_REGISTER_TEST(engine, "file", "undone_import");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		const std::filesystem::path kit = Stage.Out / "kit.gltf";
		std::ofstream(kit, std::ios::binary)
			<< R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":36,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA"}],"bufferViews":[{"buffer":0,"byteLength":36}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}],"meshes":[{"name":"Piece","primitives":[{"attributes":{"POSITION":0}}]}],"nodes":[{"name":"Piece","mesh":0}],"scenes":[{"nodes":[0]}],"scene":0})";
		Work().Open(kit, true);
		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK_EQ(Work().Scene().Sources.size(), 1u);
		Work().Select({ Work().Scene().FindByName("Piece")->Id });
		Work().CopySelected();
		Work().Undo();
		IM_CHECK(Work().Scene().Sources.empty());
		Work().Paste();
		IM_CHECK_EQ(Work().Scene().Sources.size(), 1u);
		Work().Undo();
		IM_CHECK(Work().Scene().Sources.empty());
		Work().Redo();

		const std::filesystem::path file = Stage.Out / "pasted.iz";
		IM_CHECK(Work().Save(file));
		Fresh(ctx);
		Work().Open(file);
		IM_CHECK(Settle(ctx, 60.0));

		const Entity* piece = Work().Scene().FindByName("Piece");
		IM_CHECK(piece != nullptr);
		IM_CHECK(Work().Scene().Library.Contains(piece->Get<World::MeshComponent>()->Mesh));

		const char* again = "//###gltf/**/Import again";
		Work().ShowPanel("gltf");
		ctx->Yield(4);
		ctx->ItemClick(again);
		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK(Work().File == file);
		IM_CHECK(Work().Scene().FindByName("Box") != nullptr && Work().Scene().FindByName("Piece") != nullptr);
		Fresh(ctx);
		Work().Create("Box");
		Work().Open(kit, true);
		IM_CHECK(Settle(ctx, 60.0));
		Work().ShowPanel("gltf");
		ctx->Yield(4);
		IM_CHECK(ctx->ItemExists(again));
		Work().Undo();
		ctx->Yield(2);
		IM_CHECK(!ctx->ItemExists(again));
	};

	t = IM_REGISTER_TEST(engine, "file", "plugin_goes_while_reading");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		const std::vector<const World::ComponentType*> types = World::ComponentTypes::All();
		const auto brought =
			std::ranges::find_if(types, [](const World::ComponentType* type) { return !type->Plugin.empty(); });

		if (brought == types.end())
			return;

		const std::string type = (*brought)->Name;
		const std::string plugin = (*brought)->Plugin;

		Shapes(ctx);
		const std::filesystem::path plain = Stage.Out / "plain.iz";
		IM_CHECK(Work().Save(plain));
		Work().Create("Foreign", type);

		const std::filesystem::path file = Stage.Out / "foreign.iz";
		IM_CHECK(Work().Save(file));
		Fresh(ctx);
		Work().Open(plain);
		Work().Open(file, true);
		IM_CHECK(PluginManager::Unload(plugin));
		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK(Work().Scene().FindByName("Foreign") != nullptr);
		IM_CHECK(Work().Save(file));

		const size_t noticed = Work().Noticed;
		Work().Open(file);
		IM_CHECK(Settle(ctx, 60.0));
		IM_CHECK_STR_EQ(Work().ErrorSince(noticed).c_str(), "");
		IM_CHECK(Work().Scene().FindByName("Foreign") != nullptr);
		IM_CHECK(PluginManager::Load(plugin));
		ctx->Yield(3);

		const std::vector<World::Component*>& back = Work().Scene().Of(type);
		IM_CHECK_EQ(back.size(), 1u);
		IM_CHECK(back.front()->Object() != nullptr);
	};

	t = IM_REGISTER_TEST(engine, "file", "exit_asks");
	t->TestFunc = [](ImGuiTestContext* ctx)
	{
		Shapes(ctx);
		Work().Create("Precious");

		// Exit has no icon, and its name stands below those that have one.
		ctx->MenuClick("//##MainMenuBar/File/      Exit");
		ctx->Yield(4);
		ctx->ItemClick("//$FOCUSED/Cancel");
		ctx->Yield(3);
		IM_CHECK(Window::Open);
		IM_CHECK(Work().Scene().FindByName("Precious") != nullptr);
		ctx->KeyPress(ImGuiMod_Alt | ImGuiKey_F4);
		ctx->Yield(4);
		ctx->ItemClick("//$FOCUSED/Cancel");
		ctx->Yield(3);
		IM_CHECK(Window::Open);
	};
}
