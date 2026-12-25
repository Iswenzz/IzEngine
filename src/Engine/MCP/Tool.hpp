#pragma once
#include "Engine/Core/Common.hpp"

#include <nlohmann/json.hpp>

namespace IzEngine::MCP
{
	struct ToolAnswer
	{
		nlohmann::json Data;
		// A PNG to look at, or empty.
		std::vector<uint8_t> Picture;
	};

	// What an AI may ask for: it must start no program a caller could choose. All on the main thread;
	// whatever it throws is the caller's answer.
	struct Tool
	{
		// Lower case with underscores; a plugin's own name is put in front of it.
		std::string Name;
		std::string Help;
		// A JSON schema of an object. What does not fit it never reaches Run.
		nlohmann::json Arguments = nlohmann::json::object();
		bool ReadOnly = false;
		std::function<ToolAnswer(const nlohmann::json& arguments)> Run;
		// Set for work that goes on after Run: asked again and again until it has the answer.
		std::function<std::optional<ToolAnswer>()> Finish;
	};
}
