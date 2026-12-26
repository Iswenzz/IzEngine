#pragma once
#include "Engine/Core/Common.hpp"

#include <nlohmann/json.hpp>

namespace IzEngine::MCP
{
	struct ToolAnswer
	{
		nlohmann::json Data;
		std::vector<uint8_t> Picture; // A PNG to look at, or empty.
	};

	// What an AI may ask for: it must start no program a caller could choose. All on the main thread;
	// whatever it throws is the caller's answer.
	struct Tool
	{
		std::string Name; // Lower case with underscores; a plugin's own name is put in front of it.
		std::string Help;
		nlohmann::json Arguments = nlohmann::json::object(); // A JSON schema: what does not fit it never reaches Run.
		bool ReadOnly = false;
		std::function<ToolAnswer(const nlohmann::json& arguments)> Run;
		std::function<std::optional<ToolAnswer>()> Finish; // For work that goes on after Run: asked until it answers.
	};
}
