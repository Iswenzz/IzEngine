#include "ShaderPart.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/IO/Zip.hpp"
#include "Engine/Core/Utils/StringUtils.hpp"
#include "Engine/Plugins/Registry.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"

#include <regex>

namespace IzEngine::Assets
{
	using nlohmann::json;

	static constexpr std::pair<PartSlot, std::string_view> Hooks[] = { { PartSlot::Surface, "Move" },
		{ PartSlot::Surface, "Vertex" }, { PartSlot::Surface, "Read" }, { PartSlot::Surface, "Cut" },
		{ PartSlot::Lighting, "Reach" }, { PartSlot::Lighting, "Direct" }, { PartSlot::Lighting, "Ambient" },
		{ PartSlot::Lighting, "Finish" }, { PartSlot::Tone, "Curve" }, { PartSlot::Effect, "Apply" },
		{ PartSlot::Effect, "Draw" } };

	bool ShaderPart::Has(std::string_view function) const
	{
		return std::ranges::contains(Functions, function);
	}

	static std::optional<PropertyType> TypeOf(const std::string& word)
	{
		static const std::map<std::string, PropertyType> types = { { "float", PropertyType::Float },
			{ "float2", PropertyType::Vec2 }, { "float3", PropertyType::Vec3 }, { "float4", PropertyType::Vec4 },
			{ "color", PropertyType::Color }, { "color4", PropertyType::Color4 }, { "int", PropertyType::Int },
			{ "bool", PropertyType::Bool }, { "texture", PropertyType::Asset } };
		const auto it = types.find(word);
		return it != types.end() ? std::optional(it->second) : std::nullopt;
	}

	static json DefaultOf(PropertyType type, const std::string& text)
	{
		static const std::regex number(R"([-+]?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?)");

		// Without the 3 of float3.
		const std::string inside = text.substr(text.find('(') == std::string::npos ? 0 : text.find('('));
		std::vector<float> numbers;

		for (std::sregex_iterator it(inside.begin(), inside.end(), number), end; it != end; ++it)
			numbers.push_back(std::strtof(it->str().c_str(), nullptr));

		const float first = numbers.empty() ? 0.0f : numbers.front();
		const size_t count = type == PropertyType::Vec2					? 2
			: type == PropertyType::Vec3 || type == PropertyType::Color ? 3
																		: 4;
		switch (type)
		{
		case PropertyType::Bool:
			return text.contains("true");
		case PropertyType::Int:
			return static_cast<int>(first);
		case PropertyType::Float:
			return first;
		case PropertyType::Asset:
			return "";
		default:
		{
			json out = json::array();
			for (size_t i = 0; i < count; i++)
				out.push_back(i < numbers.size() ? numbers[i] : first);
			return out;
		}
		}
	}

	// uniform float Bands = 3.0; // 1..8 How many steps the light falls in
	static bool ReadUniform(const std::string& line, ShaderPart& part, std::string& error)
	{
		static const std::regex pattern(R"(^\s*uniform\s+(\w+)\s+(\w+)\s*(?:=\s*([^;]+?)\s*)?;\s*(?://\s*(.*?)\s*)?$)");
		static const std::regex range(R"(^(-?[\d.]+?)\s*\.\.\s*(-?[\d.]+?)(?:[.:,]?\s+(.*))?$)");
		std::smatch found;

		if (!std::regex_match(line, found, pattern))
		{
			error = std::format("this is no uniform the engine can read: {}", line);
			return false;
		}
		const std::optional<PropertyType> type = TypeOf(found[1]);
		if (!type)
		{
			error = std::format("{} is of the type {}, which no value has", found[2].str(), found[1].str());
			return false;
		}
		Parameter parameter;
		parameter.About.Name = found[2];
		parameter.About.Type = *type;
		parameter.About.Access = Properties::LooseAccess(*type);
		parameter.About.Help = found[4];
		parameter.Default = DefaultOf(*type, found[3]);
		if (*type == PropertyType::Asset)
			parameter.About.Asset = "Texture";

		const std::string comment = found[4];
		std::smatch limits;
		if (std::regex_match(comment, limits, range))
		{
			parameter.About.Min = std::strtof(limits[1].str().c_str(), nullptr);
			parameter.About.Max = std::strtof(limits[2].str().c_str(), nullptr);
			parameter.About.Help = limits[3];
		}
		part.Parameters.push_back(std::move(parameter));
		return true;
	}

	static size_t Count(const std::string& text, const std::string& word)
	{
		const std::regex pattern("\\b" + word + "\\b");
		return static_cast<size_t>(std::distance(std::sregex_iterator(text.begin(), text.end(), pattern), {}));
	}

	// Its last argument is the time.
	static bool IsMoving(const std::string& text)
	{
		static const std::regex move(R"(\bvoid\s+Move\s*\([^)]*?(\w+)\s*\))");
		std::smatch found;
		return std::regex_search(text, found, move) && (Count(text, found[1]) > 1 || Count(text, "Time") > 0);
	}

	bool ShaderParts::Parse(const std::string& name, const std::string& text, ShaderPart& part, std::string& error)
	{
		static const std::regex function(R"(^\s*(?:float[234]?|void|bool|Material)\s+(\w+)\s*\(.*)");
		static std::atomic<uint32_t> revisions = 0;

		part = {};
		part.Name = name;
		part.Text = text;
		std::erase(part.Text, '\r');

		if (name.empty() || std::isdigit(static_cast<uint8_t>(name.front()))
			|| !std::ranges::all_of(name, [](unsigned char c) { return std::isalnum(c) || c == '_'; }))
		{
			error = std::format("{} cannot name a shader: letters, digits and _ only", name);
			return false;
		}
		std::istringstream lines(part.Text);
		std::optional<PartSlot> slot;
		bool top = true;

		for (std::string line; std::getline(lines, line);)
		{
			const size_t start = line.find_first_not_of(" \t");
			if (start == std::string::npos)
			{
				top &= part.Help.empty();
				continue;
			}
			if (line.compare(start, 2, "//") == 0)
			{
				const size_t words = line.find_first_not_of(" \t", start + 2);
				if (top && words != std::string::npos)
					part.Help += (part.Help.empty() ? "" : " ") + line.substr(words);
				continue;
			}
			top = false;
			if (line.compare(start, 8, "uniform ") == 0)
			{
				if (!ReadUniform(line, part, error))
					return false;
				continue;
			}
			std::smatch found;
			if (!std::regex_match(line, found, function))
				continue;

			const auto hook = std::ranges::find(Hooks, std::string_view(found[1].first, found[1].second),
				&std::pair<PartSlot, std::string_view>::second);
			if (hook == std::end(Hooks))
				continue;
			if (slot && *slot != hook->first)
			{
				error = std::format("{} and {} do not go into one file", part.Functions.front(), hook->second);
				return false;
			}
			slot = hook->first;
			part.Functions.emplace_back(hook->second);
		}
		if (!slot)
		{
			error = "it has none of the functions the engine calls";
			return false;
		}
		part.Slot = *slot;
		part.Moving = IsMoving(part.Text);
		part.Revision = ++revisions;
		return true;
	}

	static std::map<std::string, std::string>& Broken()
	{
		static std::map<std::string, std::string> broken;
		return broken;
	}

	// By file or part name, what was wrong with those that could not be read.
	const std::map<std::string, std::string>& ShaderParts::Faults()
	{
		return Broken();
	}

	// Keeps what the compiler has against a program, for the part its first complaint is about.
	void ShaderParts::Blame(const RHI::ProgramDesc& desc, RHI::Api api)
	{
		static const std::regex place(R"(([\w.]+\.hlsli?)\()");
		const std::string error = RHI::Shaders::Fault(desc, api);
		std::smatch found;

		const std::string name = std::regex_search(error, found, place) ? found[1].str() : desc.File;
		Broken()[name] = error;
		Log::WriteLine(IzEngine::Channel::Error, "Shader {} is left out: {}", name, error);
	}

	static void AddOwn()
	{
		static bool added = false;
		if (std::exchange(added, true))
			return;

		for (const char* name : { "Physical", "Filmic", "Neutral", "Linear", "Grid" })
		{
			const std::string text = RHI::Shaders::Source(std::string(name) + ".hlsli");
			std::string error;
			if (!ShaderParts::Add("", name, text, error))
				Log::WriteLine(IzEngine::Channel::Error, "The engine's shader {}: {}", name, error);
		}
	}

	// One of the same name from the same plugin is replaced.
	bool ShaderParts::Add(const std::string& plugin, const std::string& name, const std::string& text,
		std::string& error)
	{
		// Before all others, as the newest of a name is the one in use.
		AddOwn();

		ShaderPart part;
		if (!Parse(name, text, part, error))
			return false;

		for (const Registered<ShaderPart>& entry : Registry::All<ShaderPart>())
		{
			if (entry.Plugin == plugin && entry.Item->Name == name)
			{
				Registry::Remove(entry.Item);
				break;
			}
		}
		Broken().erase(name + ".hlsli");
		Registry::Add(plugin, std::move(part));
		return true;
	}

	struct LoadedFile
	{
		std::string Plugin;
		std::filesystem::file_time_type Changed;
	};

	struct LoadedFolder
	{
		std::string Plugin;
		std::filesystem::path Path;
		std::vector<File> Packed; // Those of the archive beside it, such as shaders.zip for Shaders.
		std::filesystem::file_time_type PackedAt;
	};

	static std::vector<LoadedFolder> Folders;
	static std::map<std::filesystem::path, LoadedFile> Loaded;

	static void Drop(const std::string& plugin, const std::filesystem::path& file)
	{
		const std::string name = file.filename().string();
		const std::string stem = file.stem().string();

		for (const Registered<ShaderPart>& entry : Registry::All<ShaderPart>())
		{
			if (entry.Plugin == plugin && entry.Item->Name == stem)
			{
				Registry::Remove(entry.Item);
				break;
			}
		}
		for (const Registered<RHI::ShaderFile>& entry : Registry::All<RHI::ShaderFile>())
		{
			if (entry.Plugin == plugin && entry.Item->Name == name)
			{
				Registry::Remove(entry.Item);
				break;
			}
		}
		Broken().erase(name);
	}

	static void Read(const std::string& plugin, const std::filesystem::path& file, const std::string& text)
	{
		const std::string name = file.filename().string();
		const bool hooks = std::ranges::any_of(Hooks,
			[&](const auto& hook)
			{
				return std::regex_search(text,
					std::regex(
						"(^|\\n)\\s*(float[234]?|void|bool|Material)\\s+" + std::string(hook.second) + "\\s*\\("));
			});
		Drop(plugin, file);

		// Whole programs, and what several files share, are read by their name.
		if (file.extension() == ".hlsl" || !hooks)
		{
			Registry::Add(plugin, CreateScope<RHI::ShaderFile>(name, text));
			return;
		}
		std::string error;
		if (ShaderParts::Add(plugin, file.stem().string(), text, error))
			return;

		Broken()[name] = error;
		Log::WriteLine(IzEngine::Channel::Error, "Shader {}: {}", name, error);
	}

	static bool IsShader(const std::filesystem::path& file)
	{
		return file.extension() == ".hlsl" || file.extension() == ".hlsli";
	}

	static void LookInArchive(LoadedFolder& folder)
	{
		const std::string name = StringUtils::ToLower(StringUtils::ToUtf8(folder.Path.filename()));
		const std::filesystem::path archive = folder.Path.parent_path() / StringUtils::FromUtf8(name + ".zip");

		std::error_code error;
		const auto time = std::filesystem::last_write_time(archive, error);
		if (error)
			folder.Packed.clear();
		if (time == folder.PackedAt)
			return;

		// One that is still being written has nothing in it yet, and is looked at again.
		std::vector<File> files = error ? std::vector<File>() : Zip::ReadAll(archive);
		if (files.empty() && !error)
			return;
		folder.Packed = std::move(files);
		folder.PackedAt = time;
	}

	// A file in the folder goes before the one of its name in the archive.
	static bool Look(LoadedFolder& folder)
	{
		std::error_code error;
		std::set<std::filesystem::path> seen;
		bool changed = false;

		const auto look = [&](const std::filesystem::path& file, std::filesystem::file_time_type time, const auto& text)
		{
			if (!IsShader(file) || !seen.insert(file).second)
				return;
			const auto [it, fresh] = Loaded.try_emplace(file, folder.Plugin, time);
			if (!fresh && it->second.Changed == time)
				return;

			it->second.Changed = time;
			Read(folder.Plugin, file, text());
			changed = true;
		};
		for (const auto& entry : std::filesystem::directory_iterator(folder.Path, error))
			look(entry.path(), entry.last_write_time(error), [&] { return File::ReadText(entry.path()); });

		LookInArchive(folder);
		for (const File& file : folder.Packed)
		{
			look(folder.Path / file.Path.filename(), folder.PackedAt,
				[&] { return std::string(file.Data.begin(), file.Data.end()); });
		}
		for (auto it = Loaded.begin(); it != Loaded.end();)
		{
			if (it->first.parent_path() != folder.Path || seen.contains(it->first))
			{
				++it;
				continue;
			}
			Drop(folder.Plugin, it->first);
			it = Loaded.erase(it);
			changed = true;
		}
		return changed;
	}

	// Every .hlsl and .hlsli of a folder or of the archive of its name, and how many there are.
	int ShaderParts::Load(const std::string& plugin, const std::filesystem::path& folder)
	{
		Unload(plugin, folder);
		Look(Folders.emplace_back(plugin, folder));
		return static_cast<int>(
			std::ranges::count_if(Loaded, [&](const auto& file) { return file.first.parent_path() == folder; }));
	}

	// Without a folder, whatever that plugin loaded.
	void ShaderParts::Unload(const std::string& plugin, const std::filesystem::path& folder)
	{
		std::erase_if(Folders, [&](const LoadedFolder& known)
			{ return known.Plugin == plugin && (folder.empty() || known.Path == folder); });
		std::erase_if(Loaded,
			[&](const auto& file)
			{
				if (file.second.Plugin != plugin || (!folder.empty() && file.first.parent_path() != folder))
					return false;

				Drop(plugin, file.first);
				return true;
			});
	}

	// Reads what was changed in them since, so a shader can be worked on while it is shown.
	bool ShaderParts::Refresh()
	{
		bool changed = false;
		for (LoadedFolder& folder : Folders)
			changed |= Look(folder);
		return changed;
	}

	// The newest of that name, so a plugin's stands in for the engine's.
	const ShaderPart* ShaderParts::Find(PartSlot slot, const std::string& name)
	{
		AddOwn();
		for (const Registered<ShaderPart>& entry : Registry::All<ShaderPart>() | std::views::reverse)
		{
			if (entry.Item->Slot == slot && entry.Item->Name == name)
				return entry.Item;
		}
		return nullptr;
	}

	// With the engine's own, which are there as soon as one is asked for.
	std::vector<Registered<ShaderPart>> ShaderParts::All()
	{
		AddOwn();
		return Registry::All<ShaderPart>() | std::ranges::to<std::vector>();
	}

	std::vector<std::string> ShaderParts::Names(PartSlot slot)
	{
		AddOwn();
		std::vector<std::string> names;
		for (const Registered<ShaderPart>& entry : Registry::All<ShaderPart>())
		{
			if (entry.Item->Slot == slot && !std::ranges::contains(names, entry.Item->Name))
				names.push_back(entry.Item->Name);
		}
		return names;
	}

	std::span<const Parameter> ShaderParts::ParametersOf(PartSlot slot, const std::string& name)
	{
		const ShaderPart* part = Find(slot, name);
		return part ? std::span<const Parameter>(part->Parameters) : std::span<const Parameter>();
	}

	const char* ShaderParts::SlotName(PartSlot slot)
	{
		static constexpr const char* names[] = { "Surface", "Lighting", "Tone", "Effect" };
		return names[static_cast<int>(slot)];
	}
}
