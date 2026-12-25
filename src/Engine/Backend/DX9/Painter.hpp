#pragma once
#include "Engine/Backend/ImGUI/Painter.hpp"

namespace IzEngine
{
	class DX9Painter : public Painter
	{
	public:
		DX9Painter(RHI::Device& device);
		~DX9Painter() override;

		void BeginFrame() override;
		void Draw() override;
		void Release() override;
		void Recreate() override;
	};
}
