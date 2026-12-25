#pragma once
#include "Engine/Backend/ImGUI/Painter.hpp"

namespace IzEngine
{
	class DX11Painter : public Painter
	{
	public:
		DX11Painter(RHI::Device& device);
		~DX11Painter() override;

		void BeginFrame() override;
		void Draw() override;
		void Release() override;
		void Recreate() override;
	};
}
