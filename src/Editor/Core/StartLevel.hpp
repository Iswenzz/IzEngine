#pragma once
#include "Engine/Scene/Scene.hpp"

namespace IzEngine::Editor
{
	// The small level a new scene begins with: walls, a deck with a ramp and stairs, a room and crates, all in metres.
	class StartLevel
	{
	public:
		static void Build(World::Scene& scene);
	};
}
