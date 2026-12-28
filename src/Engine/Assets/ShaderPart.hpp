#pragma once
#include "Engine/Core/Reflection/Property.hpp"
#include "Engine/Plugins/Registry.hpp"
#include "Engine/Renderer/Device/Types.hpp"

namespace IzEngine::Assets
{
	enum class PartSlot : int
	{
		Surface,  // What a material shows: Move, Vertex, Read, Cut.
		Lighting, // What light does to it: Reach, Direct, Ambient, Finish.
		Tone,	  // How light becomes a colour of the screen: Curve.
		Effect,	  // What is done to the finished picture: Apply, Draw.
	};

	// A piece of HLSL that takes the place of one of the engine's own, in a file of its own. The functions it has say what
	// it is, its uniforms are the values it can be given, and the comment at its top is its help. See docs/looks.md.
	struct API ShaderPart
	{
		std::string Name;
		PartSlot Slot = PartSlot::Surface;
		std::string Help;
		std::string Text;
		std::vector<std::string> Functions;
		std::vector<Parameter> Parameters;
		uint32_t Revision = 0; // Another number for every text there has been.
		bool Moving = false;   // Its shape changes by itself, so a shadow of it cannot be kept.

		bool Has(std::string_view function) const;
	};

	class API ShaderParts
	{
	public:
		static bool Parse(const std::string& name, const std::string& text, ShaderPart& part, std::string& error);
		static bool Add(const std::string& plugin, const std::string& name, const std::string& text,
			std::string& error);
		static int Load(const std::string& plugin, const std::filesystem::path& folder);
		static void Unload(const std::string& plugin, const std::filesystem::path& folder = {});
		static bool Refresh();
		static const std::map<std::string, std::string>& Faults();
		static void Blame(const RHI::ProgramDesc& desc, RHI::Api api);

		static const ShaderPart* Find(PartSlot slot, const std::string& name);
		static std::vector<Registered<ShaderPart>> All();
		static std::vector<std::string> Names(PartSlot slot);
		static std::span<const Parameter> ParametersOf(PartSlot slot, const std::string& name);
		static const char* SlotName(PartSlot slot);
	};
}
