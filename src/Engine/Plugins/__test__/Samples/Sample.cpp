#include "Engine/Plugins/Common.hpp"
#include "Engine/Renderer/3D/Frame.hpp"

using namespace IzEngine;

#ifdef SAMPLE_STRANGER
extern "C" EXPORT int SomebodyElse()
{
	return 1;
}
#else

struct SampleComponent : World::ComponentOf<SampleComponent>
{
	static constexpr const char* TypeName = "Sample." SAMPLE_NAME;
	float Speed = 1.0f;

	static std::vector<Property> Describe()
	{
		return { { .Name = "Speed", .Access = AccessMember<&SampleComponent::Speed> } };
	}
};

class SampleImporter : public Importer
{
public:
	SampleImporter()
	{
		Name = "sample." SAMPLE_NAME;
		Label = Name;
		Extensions = { "." SAMPLE_NAME };
	}

	void Import(const ImportRequest& request, World::Scene& scene, JobContext& job) override
	{
		if (request.Path == "throw")
			throw std::runtime_error("the sample was told to throw");
		if (request.Path == "forever")
		{
			for (;;)
			{
				job.Progress(0.5f, "Waiting to be stopped");
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}
		}
		scene.Create("Sample").Add(SampleComponent::TypeName);
	}
};

class SampleExporter : public Exporter
{
public:
	SampleExporter()
	{
		Name = "sample." SAMPLE_NAME;
		Label = Name;
		Extension = ".sample";
	}

	std::function<void(JobContext&)> Begin(const World::Scene& scene, const ExportRequest& request) override
	{
		return [path = request.Path, count = scene.Count()](JobContext&) { std::ofstream(path) << count; };
	}
};

class SamplePass : public Render::Pass
{
public:
	void Draw(Render::Frame&) override { }
};

class SamplePanel : public Panel
{
public:
	SamplePanel()
	{
		Name = Title = "sample." SAMPLE_NAME;
	}

	void Draw(IEditor&) override { }
};

class SamplePage : public SettingsPage
{
public:
	void Draw(IEditor&) override { }
};

class SampleOverlay : public Overlay
{
public:
	void Draw(IEditor&, const OverlayContext&) override { }
};

class SampleModule : public PluginModule
{
public:
	bool Load(PluginContext& context, std::string& error) override
	{
		context.Add(CreateScope<SampleImporter>());
		context.Add(CreateScope<SampleExporter>());

		auto type = CreateScope<AssetType>();
		type->Name = "Sample." SAMPLE_NAME;
		context.Add(std::move(type));
		context.Add(Render::PassAddition{ .Name = "sample." SAMPLE_NAME, .Of = "Transparent", .Make = [] {
											 return CreateScope<SamplePass>();
										 } });
		context.Add(CreateScope<SamplePanel>());
		context.Add(CreateScope<SamplePage>());
		context.Add(CreateScope<SampleOverlay>());

		Command command;
		command.Name = "sample." SAMPLE_NAME;
		command.Run = [this](const std::vector<std::string>&) { Runs++; };
		context.Add(std::move(command));
		context.Add(MenuItem{ "Tools", "sample." SAMPLE_NAME });
		context.Add(ToolbarButton{ "sample." SAMPLE_NAME });
		context.Add(MCP::Tool{ .Name = "count",
			.Help = "Counts to a number",
			.Arguments = { { "properties",
							   { { "to", { { "type", "integer" }, { "minimum", 1 }, { "maximum", 50 } } } } },
				{ "required", { "to" } } },
			.Run =
				[this](const nlohmann::json& arguments)
			{
				Counted = 0;
				Goal = arguments["to"].get<int>();
				return MCP::ToolAnswer{};
			},
			.Finish = [this]() -> std::optional<MCP::ToolAnswer>
			{
				return ++Counted < Goal ? std::nullopt : std::optional(MCP::ToolAnswer{ { { "counted", Counted } }, {} });
			} });
		if (!World::ComponentTypes::Add<SampleComponent>("Sample", "", "", context.Name()))
			error = "the component was refused";

		context.Start({ .Name = "Sample work",
			.Work = [](JobContext& job)
			{
				for (int i = 0; i < 20; i++)
				{
					job.Progress(static_cast<float>(i) / 20.0f);
					std::this_thread::sleep_for(std::chrono::milliseconds(1));
				}
			} });
	#ifdef SAMPLE_THROWS
		throw std::runtime_error("the sample threw while loading");
	#elif defined(SAMPLE_REFUSES)
		error = "the sample does not want to";
		return false;
	#else
		return error.empty();
	#endif
	}

private:
	int Runs = 0;
	int Counted = 0;
	int Goal = 0;
};

	#ifdef SAMPLE_OTHER_ABI
extern "C" EXPORT void IzPluginQuery(PluginAbi* abi)
{
	*abi = PluginAbi();
	abi->SceneSize++;
}
extern "C" EXPORT PluginModule* IzPluginCreate()
{
	return nullptr;
}
extern "C" EXPORT void IzPluginDestroy(PluginModule*) { }
	#else
IZ_PLUGIN(SampleModule)
	#endif
#endif
