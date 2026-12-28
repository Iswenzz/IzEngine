#include "Shaders.hpp"

#include "Engine/Core/System/System.hpp"

namespace IzEngine::RHI
{
	static std::filesystem::path OverrideFolder;
	static std::filesystem::path CacheFolder;
	static std::mutex CacheGuard;
	static std::atomic<uint32_t> Translations = 0;

	struct CompiledShader
	{
		std::vector<uint8_t> Code;
		std::string Error;
		bool Done = false;
		bool Good = false;
	};

	static std::mutex CompiledGuard;
	static std::condition_variable CompiledReady;

	static uint64_t Hash(std::string_view text, uint64_t hash = 0xcbf29ce484222325ull)
	{
		for (const char c : text)
			hash = (hash ^ static_cast<uint8_t>(c)) * 0x100000001b3ull;
		return hash;
	}

	static std::unordered_map<uint64_t, Ref<CompiledShader>>& Compiled()
	{
		static std::unordered_map<uint64_t, Ref<CompiledShader>> compiled;
		return compiled;
	}

	static std::vector<std::span<const EmbeddedShader>>& Embedded()
	{
		static std::vector<std::span<const EmbeddedShader>> embedded;
		return embedded;
	}

	struct AddedShader
	{
		const ShaderFile* Owner = nullptr;
		std::string Name;
		std::string Text;
	};

	static std::mutex AddedGuard;
	static std::atomic<uint32_t> Changes = 1;

	static std::vector<AddedShader>& Added()
	{
		static std::vector<AddedShader> added;
		return added;
	}

	ShaderFile::ShaderFile(std::string name, std::string text) : Name(std::move(name))
	{
		const std::scoped_lock lock(AddedGuard);
		Added().push_back({ this, Name, std::move(text) });
		Changes++;
	}

	ShaderFile::~ShaderFile()
	{
		const std::scoped_lock lock(AddedGuard);
		std::erase_if(Added(), [&](const AddedShader& shader) { return shader.Owner == this; });
		Changes++;
	}

	// Another number whenever a file has been added, changed or taken away.
	uint32_t Shaders::Version()
	{
		return Changes;
	}

	bool Shaders::Embed(const EmbeddedShader* shaders, size_t count)
	{
		Embedded().emplace_back(shaders, count);
		return true;
	}

	void Shaders::SetOverride(const std::filesystem::path& folder)
	{
		OverrideFolder = folder;
		Changes++;
	}

	void Shaders::SetCache(const std::filesystem::path& folder)
	{
		std::error_code error;
		std::filesystem::create_directories(folder, error);
		CacheFolder = error ? std::filesystem::path() : folder;

		const std::scoped_lock lock(CompiledGuard);
		Compiled().clear();
	}

	std::vector<std::string> Shaders::Files()
	{
		std::vector<std::string> files;
		for (const auto& [name, parts] : std::views::join(Embedded()))
			files.emplace_back(name);
		return files;
	}

	std::string Shaders::Source(const std::string& file)
	{
		if (!OverrideFolder.empty())
		{
			std::ifstream stream(OverrideFolder / file, std::ios::binary);
			if (stream)
				return { std::istreambuf_iterator<char>(stream), {} };
		}
		{
			const std::scoped_lock lock(AddedGuard);
			const auto newest = std::ranges::find(Added() | std::views::reverse, file, &AddedShader::Name);
			if (newest != Added().rend())
				return newest->Text;
		}
		for (const auto& [name, parts] : std::views::join(Embedded()))
		{
			if (file != name)
				continue;

			std::string text;
			for (const char* part : parts)
				text += part;
			return text;
		}
		return {};
	}

	// The guards leave it to the compiler which of several includes counts: one may stand in a branch
	// that is not taken.
	static std::string Expand(const std::string& file, const ProgramDesc& desc, std::vector<std::string>& open)
	{
		if (std::ranges::contains(open, file))
			return {};

		const auto swap = std::ranges::find(desc.Swaps, file, &ShaderText::File);
		const std::string source = swap != desc.Swaps.end() ? swap->Text : Shaders::Source(file);
		if (source.empty())
			return std::format("#error missing shader file {}\n", file);

		open.push_back(file);
		std::string guard = "INCLUDED_" + file;
		std::ranges::replace_if(guard, [](unsigned char c) { return !std::isalnum(c); }, '_');
		std::string out = std::format("#ifndef {0}\n#define {0}\n#line 1 \"{1}\"\n", guard, file);
		std::istringstream lines(source);
		std::string line;

		for (int number = 1; std::getline(lines, line); number++)
		{
			const size_t at = line.find("#include \"");
			if (at == std::string::npos)
			{
				out += line + '\n';
				continue;
			}
			const size_t begin = at + 10;
			out += Expand(line.substr(begin, line.find('"', begin) - begin), desc, open);
			out += std::format("#line {} \"{}\"\n", number + 1, file);
		}
		open.pop_back();
		return out + "#endif\n";
	}

	// Safe on any thread: a shader two of them want is compiled once.
	bool Shaders::Compile(const ProgramDesc& desc, const std::string& entry, const char* profile, Api api,
		std::vector<uint8_t>& code, std::string& error)
	{
		std::vector<std::string> open;
		std::string text;

		for (const ShaderMacro& macro : desc.Macros)
			text += std::format("#define {} {}\n", macro.Name, macro.Value);

		text += std::format("#define {} 1\n", api == Api::DX9 ? "SM3" : "SM5");
		if (*profile != 'c')
			text += *profile == 'v' ? "#define VERTEX 1\n" : "#define PIXEL_STAGE 1\n";

		text += Expand(desc.File, desc, open);

		const uint64_t key = Hash(entry, Hash(profile, Hash(text)));
		Ref<CompiledShader> shader;

		{
			std::unique_lock lock(CompiledGuard);
			const auto [it, fresh] = Compiled().try_emplace(key);

			if (fresh)
				it->second = CreateRef<CompiledShader>();

			shader = it->second;
			if (!fresh)
			{
				CompiledReady.wait(lock, [&] { return shader->Done; });
				code = shader->Code;
				error = shader->Error;
				return shader->Good;
			}
		}
		const auto tell = [&](bool good)
		{
			const std::scoped_lock lock(CompiledGuard);
			shader->Good = good;
			shader->Done = true;
			CompiledReady.notify_all();
		};
		try
		{
			const bool good = Load(key, text, desc.File, entry, profile, api, shader->Code, shader->Error);
			tell(good);
		}
		catch (...)
		{
			shader->Error = "out of memory";
			tell(false);
		}
		code = shader->Code;
		error = shader->Error;
		return shader->Good;
	}

	bool Shaders::Load(uint64_t key, const std::string& text, const std::string& file, const std::string& entry,
		const char* profile, Api api, std::vector<uint8_t>& code, std::string& error)
	{
		const std::filesystem::path cached = CacheFolder / std::format("{:016x}.dxbc", key);
		if (!CacheFolder.empty())
		{
			std::ifstream stream(cached, std::ios::binary);
			if (stream)
			{
				code.assign(std::istreambuf_iterator<char>(stream), {});
				if (code.size() > 4)
					return true;
			}
		}
		Translations++;
		if (!Translate(text, file, entry, profile, api, code, error))
			return false;
		if (!CacheFolder.empty())
		{
			// Written aside and renamed, so a second program never reads half a file.
			const std::scoped_lock lock(CacheGuard);
			const std::filesystem::path pending =
				std::filesystem::path(cached).concat(std::format(".{}", System::ProcessId()));

			std::ofstream(pending, std::ios::binary).write(reinterpret_cast<const char*>(code.data()), code.size());
			std::error_code ignored;
			std::filesystem::rename(pending, cached, ignored);
			if (ignored)
				std::filesystem::remove(pending, ignored);
		}
		return true;
	}

	void Shaders::Prepare(const ProgramDesc& desc, Api api)
	{
		std::vector<uint8_t> code;
		std::string error;
		const bool old = api == Api::DX9;

		if (!desc.Vertex.empty())
			Compile(desc, desc.Vertex, old ? "vs_3_0" : "vs_5_0", api, code, error);
		if (!desc.Pixel.empty())
			Compile(desc, desc.Pixel, old ? "ps_3_0" : "ps_5_0", api, code, error);
		if (!desc.Compute.empty() && !old)
			Compile(desc, desc.Compute, "cs_5_0", api, code, error);
	}

	// What the compiler says against it, or nothing.
	std::string Shaders::Fault(const ProgramDesc& desc, Api api)
	{
		std::vector<uint8_t> code;
		std::string error;
		const bool old = api == Api::DX9;

		if (!desc.Vertex.empty() && !Compile(desc, desc.Vertex, old ? "vs_3_0" : "vs_5_0", api, code, error))
			return error;
		if (!desc.Pixel.empty() && !Compile(desc, desc.Pixel, old ? "ps_3_0" : "ps_5_0", api, code, error))
			return error;
		return {};
	}

	uint32_t Shaders::Translated()
	{
		return Translations;
	}
}
