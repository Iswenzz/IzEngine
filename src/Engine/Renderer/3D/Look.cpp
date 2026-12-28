#include "Look.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"

#include <regex>

namespace IzEngine::Render
{
	using Assets::PartSlot;
	using Assets::ShaderPart;
	using Assets::ShaderParts;
	using nlohmann::json;

	// Whole registers for vectors; single numbers share theirs four at a time.
	struct ValuePlace
	{
		size_t Register = 0;
		int Component = 0;
	};

	static std::vector<ValuePlace> PlacesOf(std::span<const Parameter> parameters, size_t& count)
	{
		std::vector<ValuePlace> places;
		size_t open = 0;
		int used = 4;
		count = 0;

		for (const Parameter& parameter : parameters)
		{
			const PropertyType type = parameter.About.Type;
			if (type == PropertyType::Asset)
			{
				places.push_back({});
				continue;
			}
			if (type != PropertyType::Float && type != PropertyType::Int && type != PropertyType::Bool)
			{
				places.push_back({ count++, 0 });
				continue;
			}
			if (used == 4)
			{
				open = count++;
				used = 0;
			}
			places.push_back({ open, used++ });
		}
		return places;
	}

	void Look::Pack(ShownPart& shown, const json& values)
	{
		size_t count = 0;
		const std::vector<ValuePlace> places = PlacesOf(shown.Part->Parameters, count);

		shown.Values.assign(count, vec4(0.0f));
		shown.Textures.clear();
		vec4 none;

		for (size_t i = 0; i < places.size(); i++)
		{
			const Parameter& parameter = shown.Part->Parameters[i];
			const Loose loose = Properties::Take(parameter, values);
			vec4& at = parameter.About.Type == PropertyType::Asset ? none : shown.Values[places[i].Register];

			switch (parameter.About.Type)
			{
			case PropertyType::Asset:
				shown.Textures.push_back(loose.Text);
				break;
			case PropertyType::Bool:
				at[places[i].Component] = loose.Flag ? 1.0f : 0.0f;
				break;
			case PropertyType::Int:
				at[places[i].Component] = static_cast<float>(loose.Whole);
				break;
			case PropertyType::Float:
				at[places[i].Component] = loose.Numbers.x;
				break;
			default:
				at = loose.Numbers;
			}
		}
	}

	// Nothing for no name, and for one that is not there.
	ShownPart Look::Show(PartSlot slot, const Pick& pick)
	{
		ShownPart shown;
		if (pick.Name.empty())
			return shown;

		shown.Part = ShaderParts::Find(slot, pick.Name);
		if (!shown.Part)
		{
			Log::WriteLine(Channel::Warning, "There is no {} shader {}", ShaderParts::SlotName(slot), pick.Name);
			return shown;
		}
		Pack(shown, pick.Values);
		return shown;
	}

	static std::string ValueLine(const Parameter& parameter, const ValuePlace& place, const std::string& values,
		size_t first)
	{
		const std::string at = std::format("{}[{}]", values, first + place.Register);
		const std::string one = std::format("{}.{}", at, "xyzw"[place.Component]);
		const std::string name = std::string("Value_") + parameter.About.Name;

		switch (parameter.About.Type)
		{
		case PropertyType::Bool:
			return std::format("static const bool {} = {} > 0.5;\n", name, one);
		case PropertyType::Int:
			return std::format("static const int {} = (int){};\n", name, one);
		case PropertyType::Float:
			return std::format("static const float {} = {};\n", name, one);
		case PropertyType::Vec2:
			return std::format("static const float2 {} = {}.xy;\n", name, at);
		case PropertyType::Vec3:
		case PropertyType::Color:
			return std::format("static const float3 {} = {}.xyz;\n", name, at);
		default:
			return std::format("static const float4 {} = {};\n", name, at);
		}
	}

	// In a namespace of its own, with its uniforms read from the constants. They get another name there, since the
	// engine's shaders have macros called Tint and the like.
	std::string Look::Write(const ShaderPart& part, const std::string& values, size_t first, int texture,
		const std::string& as)
	{
		size_t count = 0;
		const std::vector<ValuePlace> places = PlacesOf(part.Parameters, count);
		std::string above;
		std::string head;
		std::string body;

		for (size_t i = 0; i < places.size(); i++)
		{
			const Parameter& parameter = part.Parameters[i];
			head += parameter.About.Type == PropertyType::Asset
				? std::format("TEXTURE2D(Value_{}, {});\n", parameter.About.Name, texture++)
				: ValueLine(parameter, places[i], values, first);
		}
		std::istringstream lines(part.Text);
		for (std::string line; std::getline(lines, line); body += '\n')
		{
			const size_t start = line.find_first_not_of(" \t");
			if (start == std::string::npos || line.compare(start, 8, "uniform ") == 0)
				continue;
			if (line.compare(start, 9, "#include ") == 0)
			{
				above += line + '\n';
				continue;
			}
			body += line;
		}
		for (const Parameter& parameter : part.Parameters)
			body = std::regex_replace(body, std::regex(std::format("(^|[^\\w.]){}\\b", parameter.About.Name)),
				std::format("$1Value_{}", parameter.About.Name));

		return std::format("{}namespace {}\n{{\n{}#line 1 \"{}.hlsli\"\n{}\n}}\n", above, as.empty() ? part.Name : as,
			head, part.Name, body);
	}

	std::string Look::WriteSurface(const ShaderPart& part)
	{
		std::string out = Write(part, "cb2", 0, 12);
		for (const auto& [function, macro] : { std::pair("Move", "SURFACE_MOVE"), std::pair("Vertex", "SURFACE_VERTEX"),
				 std::pair("Read", "SURFACE_READ"), std::pair("Cut", "SURFACE_CUT") })
		{
			if (part.Has(function))
				out += std::format("#define {} {}::{}\n", macro, part.Name, function);
		}
		return out;
	}

	// The first is the scene's own; the others belong to materials that ask for them, by their number.
	std::string Look::WriteLighting(std::span<const ShownPart> parts)
	{
		const ShaderPart* usual = ShaderParts::Find(PartSlot::Lighting, "Physical");
		if (!usual)
			return {};

		std::string out;
		size_t first = 4;
		const auto owner = [&](const ShaderPart& part, const char* function) -> const std::string&
		{ return part.Has(function) ? part.Name : usual->Name; };

		if (!std::ranges::contains(parts, usual, &ShownPart::Part))
			out += Write(*usual, "cb3", 0, 15);
		for (const ShownPart& shown : parts)
		{
			out += Write(*shown.Part, "cb3", first, 15);
			first += shown.Values.size();
		}
		if (parts.size() == 1)
		{
			const ShaderPart& part = *parts.front().Part;
			out += std::format(
				"#define LIGHT_REACH {}::Reach\n#define LIGHT_DIRECT {}::Direct\n"
				"#define LIGHT_AMBIENT {}::Ambient\n",
				owner(part, "Reach"), owner(part, "Direct"), owner(part, "Ambient"));
			if (part.Has("Finish"))
				out += std::format("#define LIGHT_FINISH {}::Finish\n", part.Name);
			return out;
		}
		const auto choose =
			[&](const char* type, const char* name, const char* function, const char* takes, const char* gives)
		{
			out += std::format("{} {}({})\n{{\n", type, name, takes);
			for (size_t i = parts.size(); i-- > 0;)
			{
				const ShaderPart& part = *parts[i].Part;
				if (i)
					out += std::format("\tif (surface.Model > {}.5)\n\t", i - 1);
				out += std::string(function) == "Finish" && !part.Has("Finish")
					? "\treturn color;\n"
					: std::format("\treturn {}::{}({});\n", owner(part, function), function, gives);
			}
			out += "}\n";
		};
		choose("float", "ReachOf", "Reach", "Surface surface, float3 L", "surface, L");
		choose("float3", "DirectOf", "Direct", "Surface surface, float3 V, Light light", "surface, V, light");
		choose("float3", "AmbientOf", "Ambient", "Surface surface, float3 V", "surface, V");
		choose("float3", "FinishOf", "Finish", "Surface surface, float3 V, float3 color", "surface, V, color");
		return out
			+ "#define LIGHT_REACH ReachOf\n#define LIGHT_DIRECT DirectOf\n"
			  "#define LIGHT_AMBIENT AmbientOf\n#define LIGHT_FINISH FinishOf\n";
	}

	static std::string WriteApplied(std::span<const ShownPart* const> effects, size_t first, int texture)
	{
		std::string out;
		std::string calls;
		for (size_t i = 0; i < effects.size(); i++)
		{
			// The same effect may come twice, with other values.
			const ShaderPart& part = *effects[i]->Part;
			const std::string name = std::format("{}_{}", part.Name, i);
			out += Look::Write(part, "cb2", first, texture, name);
			first += effects[i]->Values.size();
			texture += static_cast<int>(effects[i]->Textures.size());

			if (part.Has("Apply"))
				calls += std::format("\tcolor = {}::Apply(color, uv);\n", name);
		}
		return out
			+ std::format(
				"float3 Applied(float3 color, float2 uv)\n{{\n{}\treturn color;\n}}\n"
				"#define EFFECTS_APPLIED Applied\n",
				calls);
	}

	std::string Look::WriteTone(const ShownPart* tone, std::span<const ShownPart* const> effects)
	{
		const ShaderPart* curve = tone ? tone->Part : ShaderParts::Find(PartSlot::Tone, "Filmic");
		std::string out;
		if (curve)
			out = Write(*curve, "cb2", 0, 6) + std::format("#define TONE_CURVE {}::Curve\n", curve->Name);
		if (effects.empty())
			return out;
		return out
			+ WriteApplied(effects, tone ? tone->Values.size() : 0,
				tone ? 6 + static_cast<int>(tone->Textures.size()) : 6);
	}

	// What the compiler says against it in the programs it would be part of, or nothing.
	std::string Look::Fault(const ShaderPart& part, RHI::Api api)
	{
		using namespace RHI;
		ShownPart shown = { &part };
		Pack(shown, nullptr);
		const ShownPart* one[] = { &shown };
		std::vector<ProgramDesc> programs;

		switch (part.Slot)
		{
		case PartSlot::Surface:
			for (const char* pass : { "PASS_GBUFFER", "PASS_FORWARD", "PASS_DEPTH" })
				programs.push_back({ .File = "Surface.hlsl",
					.Vertex = "VS",
					.Pixel = "PS",
					.Macros = { { pass }, { "PART_SURFACE" } },
					.Swaps = { { "SurfacePart.hlsli", WriteSurface(part) } } });
			break;
		case PartSlot::Lighting:
			for (const char* pass : { "PASS_SCREEN", "PASS_LAMP" })
				programs.push_back({ .File = "Deferred.hlsl",
					.Vertex = "ScreenVS",
					.Pixel = "PS",
					.Macros = { { pass } },
					.Swaps = { { "LightingPart.hlsli", WriteLighting({ &shown, 1 }) } } });
			break;
		default:
			const bool draws = part.Has("Draw");
			const std::string text = draws	  ? WriteEffect(one)
				: part.Slot == PartSlot::Tone ? WriteTone(&shown, {})
											  : WriteTone(nullptr, one);
			programs.push_back({ .File = "Post.hlsl",
				.Vertex = "ScreenVS",
				.Pixel = "PS",
				.Macros = { { draws ? "PASS_EFFECT" : "PASS_COMPOSITE" }, { "PART_EFFECT" } },
				.Swaps = { { "TonePart.hlsli", text } } });
		}
		for (const ProgramDesc& program : programs)
		{
			if (std::string fault = Shaders::Fault(program, api); !fault.empty())
				return fault;
		}
		return {};
	}

	// The first draws the picture anew, the others change what it leaves.
	std::string Look::WriteEffect(std::span<const ShownPart* const> effects)
	{
		return WriteApplied(effects, 0, 6)
			+ std::format("#define EFFECT_DRAW {}_0::Draw\n", effects.front()->Part->Name);
	}
}
