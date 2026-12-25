#include "Server.hpp"

#include "Engine/Core/Utils/StringUtils.hpp"
#include "Engine/Plugins/Registry.hpp"

namespace IzEngine::MCP
{
	using nlohmann::json;

	// Requests of this version say so themselves, those of an older one follow a greeting. Both are always answered.
	static constexpr const char* Version = "2026-07-28";
	static constexpr const char* OlderVersions[] = { "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05" };

	static constexpr const char* VersionKey = "io.modelcontextprotocol/protocolVersion";
	static constexpr const char* CapabilitiesKey = "io.modelcontextprotocol/clientCapabilities";
	static constexpr const char* ServerKey = "io.modelcontextprotocol/serverInfo";

	// Milliseconds. The tools change with the plugins.
	static constexpr int SelfLasts = 3600000;

	static constexpr int MaxDepth = 64;

	static constexpr int ParseError = -32700;
	static constexpr int InvalidRequest = -32600;
	static constexpr int UnknownMethod = -32601;
	static constexpr int InvalidParameters = -32602;
	static constexpr int UnsupportedVersion = -32022;

	Server::Server(std::string instructions) : Instructions(std::move(instructions)) { }

	void Server::Add(Tool tool)
	{
		Own.push_back(std::move(tool));
	}

	std::vector<std::pair<std::string, const Tool*>> Server::All() const
	{
		std::vector<std::pair<std::string, const Tool*>> all;
		for (const Tool& tool : Own)
			all.emplace_back(tool.Name, &tool);

		for (const Registered<Tool>& entry : Registry::All<Tool>())
		{
			std::string name = entry.Plugin + "_" + entry.Item->Name;
			std::ranges::transform(name, name.begin(),
				[](unsigned char c) { return std::isalnum(c) ? static_cast<char>(std::tolower(c)) : '_'; });
			all.emplace_back(name, entry.Item);
		}
		return all;
	}

	const Tool* Server::Find(const std::string& name) const
	{
		for (const auto& [known, tool] : All())
		{
			if (known == name)
				return tool;
		}
		return nullptr;
	}

	json Server::List() const
	{
		json list = json::array();
		for (const auto& [name, tool] : All())
		{
			json schema = tool->Arguments.is_object() ? tool->Arguments : json::object();
			schema["type"] = "object";
			if (!schema.contains("properties"))
				schema["properties"] = json::object();
			list.push_back({ { "name", name }, { "description", tool->Help }, { "inputSchema", schema },
				{ "annotations", { { "readOnlyHint", tool->ReadOnly }, { "openWorldHint", false } } } });
		}
		return { { "tools", list } };
	}

	std::string Server::Check(const json& schema, const json& value, const std::string& name)
	{
		if (const auto type = schema.find("type"); type != schema.end())
		{
			const std::string& wanted = type->get_ref<const std::string&>();
			const bool good = wanted == "object" ? value.is_object()
				: wanted == "array"				 ? value.is_array()
				: wanted == "string"			 ? value.is_string()
				: wanted == "boolean"			 ? value.is_boolean()
				: wanted == "integer"			 ? value.is_number_integer()
												 : value.is_number();

			if (!good)
				return std::format("{} has to be of type {}", name, wanted);
		}
		if (value.is_number_float() && !std::isfinite(static_cast<float>(value.get<double>())))
			return std::format("{} is no finite number", name);
		if (const auto options = schema.find("enum");
			options != schema.end() && !std::ranges::contains(*options, value))
			return std::format("{} has to be one of {}", name, options->dump());
		if (const auto low = schema.find("minimum"); low != schema.end() && value < *low)
			return std::format("{} is at least {}", name, low->dump());
		if (const auto high = schema.find("maximum"); high != schema.end() && value > *high)
			return std::format("{} is at most {}", name, high->dump());
		if (value.is_array())
		{
			if (value.size() < schema.value("minItems", size_t{ 0 })
				|| value.size() > schema.value("maxItems", SIZE_MAX))
				return std::format("{} has the wrong number of items", name);
			if (const auto items = schema.find("items"); items != schema.end())
			{
				for (size_t i = 0; i < value.size(); i++)
				{
					if (std::string wrong = Check(*items, value[i], std::format("{}[{}]", name, i)); !wrong.empty())
						return wrong;
				}
			}
		}
		if (!value.is_object())
			return {};

		for (const json& needed : schema.value("required", json::array()))
		{
			if (!value.contains(needed.get_ref<const std::string&>()))
				return std::format("{} is missing", needed.get_ref<const std::string&>());
		}
		const auto properties = schema.find("properties");
		if (properties == schema.end())
			return {};

		for (const auto& [key, item] : value.items())
		{
			const auto property = properties->find(key);
			if (property == properties->end())
			{
				std::string known;
				for (const auto& [option, ignored] : properties->items())
					known += (known.empty() ? "" : ", ") + option;
				return std::format("there is no argument {}; there are: {}", key, known);
			}
			if (std::string wrong = Check(*property, item, key); !wrong.empty())
				return wrong;
		}
		return {};
	}

	json Server::Call(const json& parameters)
	{
		const std::string name = parameters.at("name").get<std::string>();
		const auto fail = [](const std::string& text) -> json
		{ return { { "content", { { { "type", "text" }, { "text", text } } } }, { "isError", true } }; };
		const Tool* tool = Find(name);

		if (!tool)
			return fail("there is no such tool");

		const json arguments = parameters.value("arguments", json::object());
		if (!arguments.is_object())
			return fail("arguments has to be an object");
		if (const std::string wrong = Check(tool->Arguments, arguments, "arguments"); !wrong.empty())
			return fail(wrong);

		try
		{
			ToolAnswer answer = tool->Run(arguments);
			while (tool->Finish)
			{
				if (std::optional<ToolAnswer> finished = tool->Finish())
				{
					answer = std::move(*finished);
					break;
				}
				if (Wait)
					Wait();

				// Its plugin may have been unloaded meanwhile.
				tool = Find(name);
				if (!tool)
					return fail("the plugin of this tool is gone");
			}
			json content = json::array();
			content.push_back({ { "type", "text" },
				{ "text",
					answer.Data.is_string() ? answer.Data.get<std::string>()
											: answer.Data.dump(1, '\t', false, json::error_handler_t::replace) } });
			if (!answer.Picture.empty())
				content.push_back({ { "type", "image" }, { "mimeType", "image/png" },
					{ "data", StringUtils::Base64(answer.Picture) } });
			return { { "content", content }, { "isError", false } };
		}
		catch (const std::exception& e)
		{
			return fail(e.what());
		}
		catch (...)
		{
			return fail("the tool failed and did not say why");
		}
	}

	std::string Server::Handle(const std::string& line)
	{
		json id;
		const auto write = [&](const char* key, json value)
		{
			const json message = { { "jsonrpc", "2.0" }, { "id", id }, { key, std::move(value) } };
			return message.dump(-1, ' ', false, json::error_handler_t::replace);
		};
		const auto refuse = [&](int code, const std::string& text)
		{ return write("error", { { "code", code }, { "message", text } }); };

		bool deep = false;
		const json message = json::parse(
			line,
			[&](int depth, json::parse_event_t, json&)
			{
				deep |= depth > MaxDepth;
				return !deep;
			},
			false);

		if (deep || message.is_discarded())
			return refuse(ParseError, deep ? "this is nested too deep" : "this is not JSON of at most 16 MB");
		if (!message.is_object())
			return refuse(InvalidRequest, "one request a line");

		const auto given = message.find("id");
		if (given != message.end() && (given->is_string() || given->is_number_integer()))
			id = *given;

		const auto method = message.find("method");
		if (method == message.end() || !method->is_string())
			return message.contains("result") || message.contains("error")
				? std::string()
				: refuse(InvalidRequest, "a request names its method");
		if (id.is_null())
			return {};

		const json parameters = message.value("params", json::object());
		const std::string& what = method->get_ref<const std::string&>();
		const json self = { { "name", "IzEngine" }, { "version", APPLICATION_VERSION } };
		json known = { Version };

		for (const char* older : OlderVersions)
			known.push_back(older);

		try
		{
			const json about = parameters.is_object() ? parameters.value("_meta", json::object()) : json::object();
			const std::string version = about.value(VersionKey, "");
			const bool modern = version == Version;

			if (!version.empty() && !std::ranges::contains(known, json(version)))
				return write("error",
					{ { "code", UnsupportedVersion }, { "message", "this version of the protocol is not spoken here" },
						{ "data", { { "supported", known }, { "requested", version } } } });
			if (modern && !about.value(CapabilitiesKey, json()).is_object())
				return refuse(InvalidParameters, std::format("_meta lacks {}", CapabilitiesKey));

			const auto answer = [&](json result, std::optional<int> lasts = {})
			{
				if (modern)
				{
					result["resultType"] = "complete";
					result["_meta"][ServerKey] = self;

					if (lasts)
					{
						result["ttlMs"] = *lasts;
						result["cacheScope"] = "private";
					}
				}
				return write("result", std::move(result));
			};
			if (what == "server/discover")
			{
				if (!modern)
					return refuse(InvalidParameters, std::format("_meta lacks {}", VersionKey));
				return answer({ { "supportedVersions", known }, { "capabilities", { { "tools", json::object() } } },
								  { "instructions", Instructions } },
					SelfLasts);
			}
			if (what == "initialize")
			{
				const std::string wanted = parameters.value("protocolVersion", "");
				return write("result",
					{ { "protocolVersion", std::ranges::contains(OlderVersions, wanted) ? wanted : OlderVersions[0] },
						{ "capabilities", { { "tools", { { "listChanged", false } } } } }, { "serverInfo", self },
						{ "instructions", Instructions } });
			}
			if (what == "ping")
				return answer(json::object());
			if (what == "tools/list")
				return answer(List(), 0);
			if (what == "tools/call")
				return answer(Call(parameters));
		}
		catch (const json::exception& e)
		{
			return refuse(InvalidParameters, e.what());
		}
		return refuse(UnknownMethod, "there is no such method");
	}
}
