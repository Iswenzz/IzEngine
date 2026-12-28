#pragma once
#include "Engine/Assets/Library.hpp"
#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Renderer/Device/Types.hpp"

namespace IzEngine::Render
{
	// A shader part with its values, ready for the card.
	struct ShownPart
	{
		const Assets::ShaderPart* Part = nullptr;
		std::vector<vec4> Values;
		std::vector<std::string> Textures;

		explicit operator bool() const
		{
			return Part != nullptr;
		}
	};

	// Writes the text that puts shader parts into the engine's programs, and packs their values the way it reads them.
	class API Look
	{
	public:
		static ShownPart Show(Assets::PartSlot slot, const Pick& pick);
		static void Pack(ShownPart& shown, const nlohmann::json& values);
		static std::string Write(const Assets::ShaderPart& part, const std::string& values, size_t first, int texture,
			const std::string& as = {});
		static std::string WriteSurface(const Assets::ShaderPart& part);
		static std::string WriteLighting(std::span<const ShownPart> parts);
		static std::string WriteTone(const ShownPart* tone, std::span<const ShownPart* const> effects);
		static std::string WriteEffect(std::span<const ShownPart* const> effects);
		static std::string Fault(const Assets::ShaderPart& part, RHI::Api api);
	};
}
