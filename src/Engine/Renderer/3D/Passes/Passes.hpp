#pragma once
#include "Engine/Renderer/3D/Frame.hpp"

namespace IzEngine::Render
{
	struct PassType
	{
		const char* Name;
		Scope<Pass> (*Make)();
	};

	template <typename T>
	Scope<Pass> MakePass()
	{
		return CreateScope<T>();
	}

	std::span<const PassType> LightPasses();
	std::span<const PassType> SurfacePasses();
	std::span<const PassType> PostPasses();
	std::span<const PassType> OverlayPasses();
}
