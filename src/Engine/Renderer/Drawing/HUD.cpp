#include "HUD.hpp"
#include "Draw2D.hpp"
#include "Textures.hpp"

namespace IzEngine
{
	HUD::HUD(const std::string& texture, float x, float y, float w, float h, const vec4& color)
		: Element2D({ x, y }, { w, h }, color), TextureName(texture)
	{
	}

	void HUD::SetTexture(const std::string& texture)
	{
		TextureName = texture;
	}

	vec2 HUD::Measure(const vec2& room)
	{
		const Ref<RHI::Texture> texture = Textures::Get(TextureName);
		return texture ? vec2(texture->Desc.Width, texture->Desc.Height) : Size;
	}

	void HUD::Draw()
	{
		Draw2D::DrawQuad(vec3(RenderPosition, 0.0f), RenderSize, Textures::Get(TextureName), Color);
	}
}
