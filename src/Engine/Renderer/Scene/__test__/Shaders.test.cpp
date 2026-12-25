#include "Engine/Renderer/Device/Shaders.hpp"
#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Renderer/Device/Device.hpp"

#include <regex>

using namespace IzEngine::RHI;

struct Variant
{
	ProgramDesc Desc;
	std::string Entry;
	const char* Profile;
	Api Target;

	std::string Name() const
	{
		std::string name = Desc.File + " " + Entry + " " + Profile;
		for (const ShaderMacro& macro : Desc.Macros)
			name += " " + macro.Name;
		return name;
	}
};

static std::vector<Variant> AllVariants()
{
	std::vector<Variant> variants;
	for (const std::string& file : Shaders::Files())
	{
		if (!file.ends_with(".hlsl"))
			continue;

		const std::string text = Shaders::Source(file);
		std::set<std::string> passes;
		static const std::regex pattern(R"(PASS_[A-Z]+)");

		for (std::sregex_iterator it(text.begin(), text.end(), pattern), end; it != end; ++it)
			passes.insert(it->str());
		if (passes.empty())
			passes.insert("");
		if (text.contains(" CS("))
		{
			variants.push_back({ { .File = file }, "CS", "cs_5_0", Api::DX11 });
			continue;
		}
		std::vector<std::vector<ShaderMacro>> looks = { {} };
		if (file == "Surface.hlsl")
			looks = { {}, { { "TERRAIN" } }, { { "CUTOUT" } }, { { "BAKED_INSTANCE" } },
				{ { "CUTOUT" }, { "BAKED_INSTANCE" } }, { { "SKY" } }, { { "SKY" }, { "CUTOUT" } } };

		for (const std::string& pass : passes)
		{
			for (const std::vector<ShaderMacro>& look : looks)
			{
				ProgramDesc desc = { .File = file, .Macros = look };
				if (!pass.empty())
					desc.Macros.insert(desc.Macros.begin(), { pass });

				const std::string vertex = text.contains(" VS(") ? "VS" : "ScreenVS";
				for (const Api api : { Api::DX11, Api::DX9 })
				{
					variants.push_back({ desc, vertex, api == Api::DX9 ? "vs_3_0" : "vs_5_0", api });
					variants.push_back({ desc, "PS", api == Api::DX9 ? "ps_3_0" : "ps_5_0", api });
				}
			}
		}
	}
	return variants;
}

TEST(Shaders, EveryVariantCompilesForBothModels)
{
	Shaders::SetCache({});
	const std::vector<Variant> variants = AllVariants();
	EXPECT_GT(variants.size(), 150u);
	std::atomic<size_t> next = 0;
	std::mutex guard;
	std::vector<std::string> faults;
	std::vector<std::thread> threads;

	for (uint32_t i = 0; i < std::clamp(std::thread::hardware_concurrency() / 4, 1u, 8u); i++)
	{
		threads.emplace_back(
			[&]
			{
				for (size_t at = next++; at < variants.size(); at = next++)
				{
					const Variant& variant = variants[at];
					std::vector<uint8_t> code;
					std::string error;

					if (Shaders::Compile(variant.Desc, variant.Entry, variant.Profile, variant.Target, code, error)
						&& !code.empty())
						continue;

					const std::scoped_lock lock(guard);
					faults.push_back(variant.Name() + ": " + error);
				}
			});
	}
	for (std::thread& thread : threads)
		thread.join();

	std::cout << variants.size() << " variants\n";
	EXPECT_TRUE(faults.empty()) << faults.size() << " do not compile, the first: " << faults.front();
}

TEST(Shaders, ABrokenShaderSaysWhatAndWhere)
{
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / "IzEngine.Tests.Shaders";
	std::filesystem::create_directories(folder);
	std::ofstream(folder / "Broken.hlsl") << "float4 PS() : SV_Target0\n{\n\treturn Nothing;\n}\n";
	Shaders::SetOverride(folder);

	std::vector<uint8_t> code;
	std::string error;

	EXPECT_FALSE(Shaders::Compile({ .File = "Broken.hlsl" }, "PS", "ps_5_0", Api::DX11, code, error));
	EXPECT_NE(error.find("Nothing"), std::string::npos) << error;
	EXPECT_NE(error.find("(3,"), std::string::npos) << error;
	EXPECT_FALSE(Shaders::Compile({ .File = "Missing.hlsl" }, "PS", "ps_5_0", Api::DX11, code, error));
	EXPECT_NE(error.find("Missing.hlsl"), std::string::npos) << error;
	Shaders::SetOverride({});
	std::filesystem::remove_all(folder);
}
