#include "Importer.hpp"
#include "Panel.hpp"

#include "Engine/Plugins/Plugin.hpp"

namespace IzEngine::GLTF
{
	class GLTFModule : public PluginModule
	{
	public:
		bool Load(PluginContext& context, std::string& error) override;
	};

	bool GLTFModule::Load(PluginContext& context, std::string&)
	{
		// The engine takes back what it is given before this DLL goes, so there is no Unload here.
		context.Add(CreateScope<GLTFImporter>());

		IEditor* editor = context.Editor();
		if (!editor)
			return true;

		context.Add(CreateScope<GLTFPanel>());
		Command show;
		show.Name = "gltf.panel";
		show.Label = "glTF Inspector";
		show.Help = "Shows what the scene's glTF files held";
		show.Run = [editor](const std::vector<std::string>&) { editor->ShowPanel("gltf"); };
		context.Add(std::move(show));
		context.Add(MenuItem{ .Path = "Tools", .Command = "gltf.panel" });
		return true;
	}
}

IZ_PLUGIN(IzEngine::GLTF::GLTFModule)
