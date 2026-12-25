#include "Bench.hpp"

#include "Editor/Panels/Panels.hpp"

static int64_t Said(const std::string& text, uint64_t since)
{
	return std::ranges::count_if(OutputLog::Last(static_cast<size_t>(OutputLog::Count() - since)),
		[&](const LogLine& line) { return line.Text.contains(text); });
}

static void Take(ImGuiTestContext* ctx, const Sample& sample, const json& step, uint64_t since)
{
	const std::string what = step.at("do");
	const std::string ref = step.value("ref", "");
	const std::string text = step.value("text", "");

	if (what == "panel")
	{
		Work().ShowPanel(step.at("name"));
		ctx->Yield(4);
	}
	else if (what == "click")
	{
		const std::string key = step.value("held", "");
		const ImGuiKeyChord held = key == "Ctrl" ? ImGuiMod_Ctrl : key == "Shift" ? ImGuiMod_Shift : 0;

		if (held)
			ctx->KeyDown(held);

		step.value("twice", false) ? ctx->ItemDoubleClick(ref.c_str()) : ctx->ItemClick(ref.c_str());
		if (held)
			ctx->KeyUp(held);
		ctx->Yield(2);
	}
	else if (what == "fill")
	{
		ctx->ItemInputValue(ref.c_str(), text.c_str());
		ctx->Yield(2);
	}
	else if (what == "command")
	{
		Work().RunCommand(step.at("name"), step.value("arguments", std::vector<std::string>()));
		ctx->Yield(2);
	}
	else if (what == "wait")
		IM_CHECK(Settle(ctx, sample.Spec.value("seconds", 400.0)));
	else if (what == "picture")
		Picture(ctx, std::format("{}_{}", sample.Name, step.at("name").get<std::string>()));
	else if (what == "see")
	{
		IM_CHECK_EQ(ctx->ItemExists(ref.c_str()), !step.value("gone", false));
		if (step.value("disabled", false))
			IM_CHECK((ctx->ItemInfo(ref.c_str()).ItemFlags & ImGuiItemFlags_Disabled) != 0);
	}
	else if (what == "label")
		IM_CHECK_STR_EQ(std::string(ctx->ItemInfo(ref.c_str()).DebugLabel).substr(0, text.size()).c_str(),
			text.c_str());
	else if (what == "said")
		IM_CHECK_GE(Said(text, since), step.value("times", 1));
	else if (what == "copied")
		IM_CHECK(std::string_view(ImGui::GetClipboardText()).contains(text));
	else if (what == "setting")
	{
		const json value =
			Work().Settings(step.at("section")).value(json::json_pointer(step.at("at").get<std::string>()), json());
		IM_CHECK_STR_EQ(value.dump().c_str(), step.at("is").dump().c_str());
	}
	else if (what == "entities")
		IM_CHECK_GT(Work().Scene().Count(), step.at("over").get<size_t>());
	else if (what == "file")
		IM_CHECK_EQ(std::filesystem::exists(Stage.Out / step.at("path").get<std::string>()),
			!step.value("gone", false));
	else
		IM_ERRORF("no step is called %s", what.c_str());
}

void Play(ImGuiTestContext* ctx)
{
	const Sample& sample = *static_cast<const Sample*>(ctx->Test->UserData);
	Fresh(ctx);
	size_t errors = Errors();
	const uint64_t since = OutputLog::Count();
	json& report = Stage.Report[sample.Name] = json::object();
	int done = 0;

	for (const json& step : sample.Spec.at("steps"))
	{
		if (step.at("do") == "fails")
		{
			IM_CHECK_GT(Errors(), errors);
			errors = Errors();
		}
		else
			Take(ctx, sample, step, since);
		if (ctx->IsError())
		{
			ctx->LogError("at step %d: %s", done + 1, step.dump().c_str());
			return;
		}
		report["steps"] = ++done;
	}
	if (Errors() != errors)
		ctx->LogError("%s", LastError().c_str());

	IM_CHECK_EQ(Errors(), errors);
	report["done"] = true;
}
