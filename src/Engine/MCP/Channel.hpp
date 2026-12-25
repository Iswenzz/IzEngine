#pragma once
#include "Engine/Core/Base.hpp"

namespace IzEngine::MCP
{
	class API Channel
	{
	public:
		static constexpr size_t MaxLine = size_t{ 16 } << 20;

		virtual ~Channel() = default;
		virtual std::vector<std::string> Take(std::chrono::milliseconds wait = {}) = 0;
		virtual void Send(const std::string& line) = 0;
		virtual bool IsOpen() const = 0;

		static Scope<Channel> Standard();
		static Scope<Channel> Listen(const std::string& name);
		static int Bridge(const std::string& name, uint32_t process);
	};
}
