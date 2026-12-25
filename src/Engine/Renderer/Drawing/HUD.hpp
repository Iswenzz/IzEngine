#pragma once
#include "Element2D.hpp"

namespace IzEngine
{
	class API HUD : public Element2D
	{
	public:
		std::string TextureName;

		HUD() = default;
		HUD(const std::string& texture, float x, float y, float w, float h, const vec4& color);

		void SetTexture(const std::string& texture);
		vec2 Measure(const vec2& room) override;
		void Draw() override;

		SERIALIZE_POLY(HUD, Element2D, TextureName)
	};
}
