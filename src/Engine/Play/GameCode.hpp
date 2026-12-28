#pragma once
#include "Behaviour.hpp"

#include "Engine/Plugins/Common.hpp"
#include "Engine/Renderer/2D/Draw2D.hpp"
#include "Engine/Renderer/2D/Text.hpp"

namespace IzEngine::Play
{
	// What the files of a game add, each by itself, for the plugin they are built into.
	class GameParts
	{
	public:
		using Part = void (*)(PluginContext& context);
		static inline std::vector<Part> All;

		static bool Add(Part part)
		{
			All.push_back(part);
			return true;
		}
	};
}

// Written once for a behaviour, below its class. The icon is a name of Font Awesome's.
#define IZ_BEHAVIOUR(Type, Icon, Help)                                                                    \
	static const bool Type##IsAdded = IzEngine::Play::GameParts::Add([](IzEngine::PluginContext& context) \
		{ IzEngine::World::ComponentTypes::Add<Type>(Type::TypeName, Icon, Help, context.Name()); })
