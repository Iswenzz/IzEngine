#include "Importers.hpp"

#include "Engine/Plugins/Plugin.hpp"

namespace IzEngine::Media
{
	class MediaModule : public PluginModule
	{
	public:
		bool Load(PluginContext& context, std::string& error) override;
	};

	bool MediaModule::Load(PluginContext& context, std::string&)
	{
		context.Add(CreateScope<SoundImporter>());
		context.Add(CreateScope<PictureImporter>());
		context.Add(CreateScope<SkyImporter>());
		return true;
	}
}

IZ_PLUGIN(IzEngine::Media::MediaModule)
