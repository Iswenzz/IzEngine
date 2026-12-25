#pragma once
#include "Engine/Renderer/Device/Device.hpp"

namespace IzEngine
{
	class Painter
	{
	public:
		virtual ~Painter() = default;
		static Scope<Painter> Create(RHI::Device& device);

		virtual void BeginFrame() = 0;
		virtual void Draw() = 0;
		virtual void Release() = 0;
		virtual void Recreate() = 0;
	};
}
