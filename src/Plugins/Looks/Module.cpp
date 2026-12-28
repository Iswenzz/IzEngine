#include "Engine/Plugins/Plugin.hpp"
#include "Engine/Renderer/3D/Pass.hpp"

namespace IzEngine::Looks
{
	using Render::PassList;
	using Render::Pipeline;
	using Render::Pipelines;

	class LooksModule : public PluginModule
	{
	public:
		bool Load(PluginContext& context, std::string& error) override;
	};

	// The shaders these name are in the Shaders folder, which the engine reads by itself.
	bool LooksModule::Load(PluginContext& context, std::string&)
	{
		context.Add(Pipeline{ .Name = "Toon",
			.Help = "A drawn cartoon: light in flat steps, and ink around every shape",
			.Build = [](PassList& list) { Pipelines::Find(Pipelines::Usual)->Build(list); },
			.Lighting = { "Toon" },
			.Effects = { { "Ink" } } });

		context.Add(Pipeline{ .Name = "Retro",
			.Help = "A console of the nineties: big pixels, few colours, corners that jump and textures that swim",
			.Build =
				[](PassList& list)
			{
				Pipelines::Find("Forward")->Build(list);
				for (const char* modern : { "Occlusion", "Exposure", "Bloom", "Edges" })
					list.Remove(modern);
			},
			.Surface = { "Wobble" },
			.Lighting = { "Faceted" },
			.Tone = { "Neutral" },
			.Effects = { { "Pixels" } } });
		return true;
	}
}

IZ_PLUGIN(IzEngine::Looks::LooksModule)
