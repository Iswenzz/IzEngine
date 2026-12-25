#pragma once
#include "Types.hpp"

namespace IzEngine::RHI
{
	// In the short pieces a compiler takes.
	using EmbeddedShader = std::pair<const char*, std::vector<const char*>>;

	class API Shaders
	{
	public:
		static bool Embed(const EmbeddedShader* shaders, size_t count);
		static std::string Source(const std::string& file);
		static bool Compile(const ProgramDesc& desc, const std::string& entry, const char* profile, Api api,
			std::vector<uint8_t>& code, std::string& error);
		static void Prepare(const ProgramDesc& desc, Api api);
		static uint32_t Translated();
		static void SetOverride(const std::filesystem::path& folder);
		static void SetCache(const std::filesystem::path& folder);
		static std::vector<std::string> Files();

	private:
		static bool Load(uint64_t key, const std::string& text, const std::string& file, const std::string& entry,
			const char* profile, Api api, std::vector<uint8_t>& code, std::string& error);
		static bool Translate(const std::string& text, const std::string& file, const std::string& entry,
			const char* profile, Api api, std::vector<uint8_t>& code, std::string& error);
	};
}
