#pragma once
#include "Tool.hpp"

namespace IzEngine::MCP
{
	// The Model Context Protocol: one JSON message in, one or none out. It knows of tools: its own, and those that
	// plugins registered.
	class API Server
	{
	public:
		std::function<void()> Wait;

		explicit Server(std::string instructions);

		void Add(Tool tool);
		std::string Handle(const std::string& line);
		static std::string Check(const nlohmann::json& schema, const nlohmann::json& value, const std::string& name);

	private:
		std::string Instructions;
		std::vector<Tool> Own;

		std::vector<std::pair<std::string, const Tool*>> All() const;
		const Tool* Find(const std::string& name) const;
		nlohmann::json List() const;
		nlohmann::json Call(const nlohmann::json& parameters);
	};
}
