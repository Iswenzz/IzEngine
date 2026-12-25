#pragma once
#include "Tools.hpp"

#include "Engine/MCP/Channel.hpp"

namespace IzEngine::Editor
{
	// "Editor --mcp" runs on its own without a window; "Editor --mcp --attach" connects to an open Editor
	// that was told to listen.
	class Service
	{
	public:
		Service(App& app, Scope<MCP::Channel> channel, MCP::Access access);

		void Update(std::chrono::milliseconds wait = {});
		bool IsOpen() const;
		bool IsAnswering() const;
		static MCP::Access Allowed(Session& session, std::vector<std::filesystem::path> folders = {});
		static int Run(const std::vector<std::string>& arguments);

	private:
		App& Whole;
		Scope<MCP::Channel> Line;
		MCP::Server Protocol;
		Tools Offered;
		bool Answering = false;
	};
}
