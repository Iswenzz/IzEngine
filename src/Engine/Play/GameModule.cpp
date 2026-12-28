#include "Engine/Play/GameCode.hpp"

// Built into every game, never into the engine.
class GameModule : public IzEngine::PluginModule
{
public:
	bool Load(IzEngine::PluginContext& context, std::string&) override
	{
		for (const IzEngine::Play::GameParts::Part part : IzEngine::Play::GameParts::All)
			part(context);
		return true;
	}
};

IZ_PLUGIN(GameModule)
