#include "Bench.hpp"

#include "Engine/Core/System/System.hpp"
#include "Engine/Plugins/Manager.hpp"

static void Reload(ImGuiTestContext* ctx, const std::string& plugin, int times, json& report)
{
	const auto objects = []
	{
		const RHI::DeviceStats& stats = Work().Renderer().Device().Stats;
		return std::tuple(stats.Textures, stats.Buffers, stats.Programs);
	};
	const RegistryCounts counts = Registry::Count(plugin);
	const size_t entities = Work().Scene().Count();
	const std::string scene = World::SceneFile::Save(Work().Scene());
	const std::string button = std::format("//###Plugins/**/###reload {}", plugin);

	Work().ShowPanel("Plugins");
	ctx->Yield(4);

	auto before = objects();
	uint64_t memory = 0;

	for (int i = 0; i < times; i++)
	{
		ctx->ItemClick(button.c_str());
		ctx->Yield(2);
		IM_CHECK(Settle(ctx, 60.0));

		const PluginRecord* record = PluginManager::Find(plugin);
		IM_CHECK(record && record->State == PluginState::Loaded);
		IM_CHECK(Registry::Count(plugin) == counts);
		IM_CHECK_EQ(Work().Scene().Count(), entities);

		if (i == 2)
		{
			before = objects();
			memory = System::MemoryUsed();
		}
		if (i > 2)
			IM_CHECK(objects() == before);
	}
	IM_CHECK(World::SceneFile::Save(Work().Scene()) == scene);
	const int64_t grown = static_cast<int64_t>(System::MemoryUsed()) - static_cast<int64_t>(memory);
	report["reloads"] = times;
	report["grown"] = grown;
	IM_CHECK_LT(grown, int64_t{ 64 } << 20);
	IM_CHECK(PluginManager::Unload(plugin));
	ctx->Yield(4);
	IM_CHECK(Registry::Count(plugin) == RegistryCounts{});
	IM_CHECK_EQ(Work().Scene().Count(), entities);
	IM_CHECK(PluginManager::Load(plugin));
	ctx->Yield(4);
	IM_CHECK(Settle(ctx, 60.0));
	IM_CHECK(World::SceneFile::Save(Work().Scene()) == scene);
}

void Walk(ImGuiTestContext* ctx)
{
	const Sample& sample = *static_cast<const Sample*>(ctx->Test->UserData);
	const json& spec = sample.Spec;
	const std::filesystem::path saved = Stage.Out / (sample.Name + ".iz");
	json& report = Stage.Report[sample.Name] = json::object();
	const auto step = [&](const char* name) { report["steps"].push_back(name); };

	Fresh(ctx);

	Work().Create("Before");
	Work().ClearPast();

	size_t errors = Errors();
	View().TakeLongest();
	const auto start = std::chrono::steady_clock::now();
	if (spec.contains("importer"))
		Work().OpenImport(spec["importer"], { spec.value("path", ""), spec.value("options", json::object()), "" });
	else
	{
		Stage.Answer = (Stage.Home / spec.at("path").get<std::string>()).string();
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_O);
	}
	ctx->Yield(2);
	if (Work().IsBusy())
		IM_CHECK(Work().Scene().FindByName("Before") != nullptr);

	IM_CHECK(Settle(ctx, spec.value("seconds", 400.0)));
	IM_CHECK(Work().Scene().FindByName("Before") == nullptr);
	report["seconds"] = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	report["longest"] = View().TakeLongest();

	if (Errors() != errors)
		ctx->LogError("%s", LastError().c_str());

	IM_CHECK_EQ(Errors(), errors);
	const size_t count = Work().Scene().Count();
	report["entities"] = count;
	report["triangles"] = Work().Renderer().Stats.Triangles;
	IM_CHECK_GT(count, 1u);
	step("open");
	Picture(ctx, sample.Name + "_1_open");

	ImVec2 at;
	EntityId id = Reachable(at);

	if (!id)
	{
		ctx->KeyPress(ImGuiKey_Home);
		ctx->Yield(6);
		id = Reachable(at);
	}
	IM_CHECK_NE(id, 0u);
	ClickAt(ctx, at);
	IM_CHECK_EQ(Work().Selection().size(), 1u);
	id = Work().Selection().front();
	ctx->KeyPress(ImGuiKey_F);
	ctx->Yield(6);
	step("select");
	Picture(ctx, sample.Name + "_2_select");

	Work().Handles.SnapMove = false;
	ctx->KeyPress(ImGuiKey_W);

	const vec3 before = Work().Scene().Find(id)->World()[3];
	DragHandle(ctx, 1, ImVec2(0.0f, -70.0f));
	const vec3 moved = Work().Scene().Find(id)->World()[3];
	IM_CHECK_GT(moved.y, before.y);
	IM_CHECK_LT(std::abs(moved.x - before.x) + std::abs(moved.z - before.z), 1e-2f + 1e-4f * glm::length(before));
	IM_CHECK(Work().IsChanged());
	step("move");
	Picture(ctx, sample.Name + "_3_move");

	const auto same = [](const vec3& a, const vec3& b)
	{ return glm::distance(a, b) <= 1e-5f * std::max(1.0f, glm::length(a)); };
	ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Z);
	ctx->Yield(2);
	IM_CHECK(same(Work().Scene().Find(id)->World()[3], before));
	IM_CHECK(!Work().IsChanged());
	step("undo");
	ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Y);
	ctx->Yield(2);
	IM_CHECK(same(Work().Scene().Find(id)->World()[3], moved));
	step("redo");

	ctx->ItemClick("//###Details/**/CastShadow/##value");
	ctx->Yield(2);

	const auto shadow = [&]
	{
		const Entity* entity = Work().Scene().Find(id);
		const auto* mesh = entity->Get<World::MeshComponent>();
		return mesh && mesh->CastShadow;
	};
	IM_CHECK(!shadow());
	step("property");

	Stage.Answer = saved;
	ctx->KeyPress(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S);
	ctx->Yield(3);
	IM_CHECK(!Work().IsChanged());

	const std::string first = TextOf(saved);
	IM_CHECK_GT(first.size(), 100u);
	report["bytes"] = first.size();
	step("save");

	ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_N);
	ctx->Yield(3);
	IM_CHECK_EQ(Work().Scene().Count(), 1u);
	Stage.Answer = saved;
	ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_O);
	ctx->Yield(2);
	IM_CHECK(Settle(ctx, spec.value("seconds", 400.0)));
	IM_CHECK_EQ(Errors(), errors);
	IM_CHECK_EQ(Work().Scene().Count(), count);
	IM_CHECK(Work().Scene().Find(id) != nullptr);
	IM_CHECK(same(Work().Scene().Find(id)->World()[3], moved));
	IM_CHECK(!shadow());

	const std::filesystem::path again = Stage.Out / (sample.Name + "_again.iz");
	IM_CHECK(Work().Save(again));
	IM_CHECK(TextOf(again) == first);
	step("reopen");
	Picture(ctx, sample.Name + "_4_reopen");

	if (const json reload = spec.value("reload", json::object()); !reload.empty())
	{
		Reload(ctx, reload.at("plugin"), reload.value("times", 20), report);
		if (ctx->IsError())
			return;

		IM_CHECK_EQ(Errors(), errors);
		step("reload");
		Picture(ctx, sample.Name + "_5_reload");
	}
	for (const json& wanted : spec.value("exports", json::array()))
	{
		const std::filesystem::path target = Stage.Out / wanted.at("path").get<std::string>();
		Work().Export(wanted.at("exporter"), { target, wanted.value("options", json::object()) });
		ctx->Yield(2);
		IM_CHECK(Settle(ctx, spec.value("seconds", 400.0)));

		if (Errors() != errors)
			ctx->LogError("%s", LastError().c_str());

		IM_CHECK_EQ(Errors(), errors);
		std::error_code code;
		IM_CHECK(std::filesystem::exists(target, code));
		step("export");
	}
	report["done"] = true;
}
