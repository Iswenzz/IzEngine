#pragma once
#include "Engine/Plugins/Editor.hpp"

namespace IzEngine::GLTF
{
	class GLTFPanel : public Panel
	{
	public:
		GLTFPanel();
		void Draw(IEditor& editor) override;
	};
}
