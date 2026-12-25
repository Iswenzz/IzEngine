#include "Engine/Core/Tests/Base.hpp"

#include "Engine/MCP/Access.hpp"
#include "Engine/MCP/Server.hpp"
#include "Engine/Plugins/Plugin.hpp"
#include "Engine/Core/Utils/StringUtils.hpp"

using namespace IzEngine;
using namespace IzEngine::MCP;
using nlohmann::json;

static json Ask(Server& server, const json& message)
{
	const std::string answer = server.Handle(message.dump());
	return answer.empty() ? json() : json::parse(answer);
}

static json Call(Server& server, const std::string& name, const json& arguments)
{
	return Ask(server,
		{ { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "tools/call" },
			{ "params", { { "name", name }, { "arguments", arguments } } } })["result"];
}

static Tool Echo()
{
	return { .Name = "echo",
		.Help = "Says it back",
		.Arguments = { { "properties",
						   { { "text", { { "type", "string" } } },
							   { "count", { { "type", "integer" }, { "minimum", 1 }, { "maximum", 3 } } },
							   { "place",
								   { { "type", "array" }, { "items", { { "type", "number" } } }, { "minItems", 3 },
									   { "maxItems", 3 } } } } },
			{ "required", { "text" } } },
		.Run = [](const json& arguments) { return ToolAnswer{ arguments, { 1, 2, 3, 4 } }; } };
}

TEST(MCP, Greets)
{
	Server server("How to use it");
	const json answer = Ask(server,
		{ { "jsonrpc", "2.0" }, { "id", "a" }, { "method", "initialize" },
			{ "params", { { "protocolVersion", "2025-03-26" } } } });

	EXPECT_EQ(answer["id"], "a");
	EXPECT_EQ(answer["result"]["protocolVersion"], "2025-03-26");
	EXPECT_EQ(answer["result"]["instructions"], "How to use it");
	EXPECT_TRUE(answer["result"]["capabilities"].contains("tools"));

	const json newer = Ask(server,
		{ { "jsonrpc", "2.0" }, { "id", 2 }, { "method", "initialize" },
			{ "params", { { "protocolVersion", "2999-01-01" } } } });
	EXPECT_EQ(newer["result"]["protocolVersion"], "2025-11-25");
	EXPECT_EQ(server.Handle(R"({"jsonrpc":"2.0","method":"notifications/initialized"})"), "");
}

TEST(MCP, AnswersWithoutAGreeting)
{
	Server server("How to use it");
	server.Add(Echo());
	const auto ask = [&](const std::string& method, const std::string& version, json parameters = json::object())
	{
		parameters["_meta"] = { { "io.modelcontextprotocol/protocolVersion", version },
			{ "io.modelcontextprotocol/clientCapabilities", json::object() } };
		return Ask(server, { { "jsonrpc", "2.0" }, { "id", 7 }, { "method", method }, { "params", parameters } });
	};
	const json self = ask("server/discover", "2026-07-28")["result"];

	EXPECT_EQ(self["supportedVersions"][0], "2026-07-28");
	EXPECT_EQ(self["resultType"], "complete");
	EXPECT_EQ(self["instructions"], "How to use it");
	EXPECT_TRUE(self["capabilities"].contains("tools"));
	EXPECT_TRUE(self["ttlMs"].is_number_integer() && self["cacheScope"].is_string());
	EXPECT_EQ(self["_meta"]["io.modelcontextprotocol/serverInfo"]["name"], "IzEngine");

	const json list = ask("tools/list", "2026-07-28")["result"];
	EXPECT_EQ(list["tools"].size(), 1u);
	EXPECT_TRUE(list.contains("ttlMs"));

	const json called =
		ask("tools/call", "2026-07-28", { { "name", "echo" }, { "arguments", { { "text", "a" } } } })["result"];
	EXPECT_EQ(called["resultType"], "complete");
	EXPECT_FALSE(called["isError"].get<bool>());

	const json refused = ask("tools/list", "1900-01-01");
	EXPECT_EQ(refused["error"]["code"], -32022);
	EXPECT_EQ(refused["error"]["data"]["requested"], "1900-01-01");
	EXPECT_EQ(refused["error"]["data"]["supported"], self["supportedVersions"]);
	EXPECT_EQ(Ask(server,
				  { { "id", 8 }, { "method", "tools/list" },
					  { "params",
						  { { "_meta",
							  { { "io.modelcontextprotocol/protocolVersion", "2026-07-28" } } } } } })["error"]["code"],
		-32602);
	EXPECT_EQ(Ask(server, { { "id", 9 }, { "method", "server/discover" } })["error"]["code"], -32602);
	EXPECT_FALSE(Ask(server, { { "id", 10 }, { "method", "tools/list" } })["result"].contains("resultType"));
}

TEST(MCP, RunsATool)
{
	Server server("");
	server.Add(Echo());
	const json list = Ask(server, { { "id", 1 }, { "method", "tools/list" } })["result"]["tools"];
	ASSERT_EQ(list.size(), 1u);
	EXPECT_EQ(list[0]["name"], "echo");
	EXPECT_EQ(list[0]["inputSchema"]["type"], "object");

	const json answer = Call(server, "echo", { { "text", "hello" }, { "place", { 1, 2.5, 3 } } });
	EXPECT_FALSE(answer["isError"].get<bool>());
	EXPECT_EQ(json::parse(answer["content"][0]["text"].get<std::string>())["text"], "hello");
	EXPECT_EQ(answer["content"][1]["mimeType"], "image/png");
	EXPECT_EQ(answer["content"][1]["data"], "AQIDBA==");
}

TEST(MCP, KeepsWhatDoesNotFitFromTheTool)
{
	Server server("");
	int runs = 0;
	Tool tool = Echo();

	tool.Run = [&](const json&)
	{
		runs++;
		return ToolAnswer{};
	};
	server.Add(std::move(tool));

	for (const char* arguments : { R"({})", R"({"text":5})", R"({"text":"a","other":1})", R"({"text":"a","count":0})",
			 R"({"text":"a","count":4})", R"({"text":"a","count":1.5})", R"({"text":"a","place":[1,2]})",
			 R"({"text":"a","place":[1,2,"3"]})", R"([])", R"("text")" })
	{
		const json answer = Call(server, "echo", json::parse(arguments));
		EXPECT_TRUE(answer["isError"].get<bool>()) << arguments;
		EXPECT_FALSE(answer["content"][0]["text"].get<std::string>().empty()) << arguments;
	}
	EXPECT_EQ(runs, 0);
	EXPECT_TRUE(Call(server, "nothing", json::object())["isError"].get<bool>());
}

TEST(MCP, AnswersBrokenRequestsAndGoesOn)
{
	Server server("");
	server.Add(Echo());
	const std::string deep = std::string(100000, '[');
	const std::string whole = R"({"id":1,"method":"tools/call","params":)" + deep + std::string(deep.size(), ']') + "}";

	for (const std::string& line : { std::string("{"), std::string("[]"), std::string("5"), std::string("\xff\xfe"),
			 std::string(R"({"id":1})"), std::string(R"({"id":1,"method":5})"),
			 std::string(R"({"id":1,"method":"no"})"), std::string(R"({"id":1,"method":"tools/call"})"),
			 std::string(R"({"id":1,"method":"tools/call","params":[1]})"),
			 std::string(R"({"id":1,"method":"tools/call","params":{"name":{}}})"), deep, whole })
	{
		const json answer = json::parse(server.Handle(line));
		EXPECT_TRUE(answer.contains("error")) << line.substr(0, 80);
	}
	EXPECT_FALSE(Call(server, "echo", { { "text", "still here" } })["isError"].get<bool>());
}

TEST(MCP, AToolThatThrowsAnswersWithTheReason)
{
	Server server("");
	int asked = 0;

	server.Add({ .Name = "fails", .Run = [](const json&) -> ToolAnswer { throw std::runtime_error("no such map"); } });
	server.Add({ .Name = "waits",
		.Run = [](const json&) { return ToolAnswer{}; },
		.Finish = [&]() -> std::optional<ToolAnswer>
		{ return ++asked < 4 ? std::nullopt : std::optional(ToolAnswer{ "done", {} }); } });

	int waits = 0;
	server.Wait = [&] { waits++; };
	EXPECT_EQ(Call(server, "fails", json::object())["content"][0]["text"], "no such map");
	EXPECT_EQ(Call(server, "waits", json::object())["content"][0]["text"], "done");
	EXPECT_EQ(waits, 3);
	asked = 0;
	server.Wait = [] { throw std::runtime_error("closed"); };
	EXPECT_TRUE(Call(server, "waits", json::object())["isError"].get<bool>());
}

TEST(MCP, OffersWhatPluginsBring)
{
	Server server("");
	PluginContext plugin("My.Plugin", {}, nullptr);

	plugin.Add(Echo());
	const json list = Ask(server, { { "id", 1 }, { "method", "tools/list" } })["result"]["tools"];
	ASSERT_EQ(list.size(), 1u);
	EXPECT_EQ(list[0]["name"], "my_plugin_echo");
	EXPECT_FALSE(Call(server, "my_plugin_echo", { { "text", "a" } })["isError"].get<bool>());
	Registry::RemovePlugin("My.Plugin");
	EXPECT_TRUE(Call(server, "my_plugin_echo", { { "text", "a" } })["isError"].get<bool>());
}

class MCPAccess : public testing::Test
{
protected:
	std::filesystem::path Base;

	void SetUp() override
	{
		Base = std::filesystem::weakly_canonical(std::filesystem::temp_directory_path())
			/ std::format("IzEngine.{}", testing::UnitTest::GetInstance()->random_seed() + 1);
		std::filesystem::create_directories(Base / "outside");
	}

	void TearDown() override
	{
		std::error_code code;
		std::filesystem::remove_all(Base, code);
	}
};

TEST_F(MCPAccess, WritesBelowItsFoldersOnly)
{
	const Access access({ Base / "one", Base / "two" });
	const std::filesystem::path one = std::filesystem::canonical(Base / "one");

	EXPECT_EQ(access.Writable("a.iz", ".iz"), one / "a.iz");
	EXPECT_EQ(access.Writable("b/c/../d.IZ", ".iz"), one / "b" / "d.IZ");
	EXPECT_EQ(access.Writable((Base / "two/x.iz").string(), ".iz"), std::filesystem::canonical(Base / "two") / "x.iz");

	const std::string outside = (Base / "outside").string();
	for (const std::string& path : { std::string("../outside/a.iz"), outside + "/a.iz", std::string("../one.iz"),
			 std::string("../onemore/a.iz"), std::string("a.txt"), std::string("a.iz.exe"), std::string("a.txt:b.iz"),
			 std::string("a.iz:b"), std::string(""), std::string("."), std::string("a\0.iz", 10), std::string("a\n.iz"),
			 std::string("//machine/share/a.iz"), std::string("\\\\machine\\share\\a.iz"),
			 std::string("\\\\.\\pipe\\a.iz"), std::string("\\\\?\\C:\\a.iz") })
		EXPECT_THROW(access.Writable(path, ".iz"), std::runtime_error) << path;

	EXPECT_THROW(access.Writable(one.string(), ""), std::runtime_error);
	EXPECT_EQ(access.Writable("folder", ""), one / "folder");
}

TEST_F(MCPAccess, ALinkIsWhereItLeads)
{
	const Access access({ Base / "one" });
	std::error_code code;

	std::filesystem::create_directory_symlink(Base / "outside", Base / "one/link", code);
	if (code)
		GTEST_SKIP() << "links need rights this user does not have";
	EXPECT_THROW(access.Writable("link/a.iz", ".iz"), std::runtime_error);
}

TEST_F(MCPAccess, OptionsNameNoOtherMachine)
{
	EXPECT_NO_THROW(Access::CheckOptions({ { "game", "quake3" }, { "list", { 1, "C:/games" } } }));
	EXPECT_THROW(Access::CheckOptions({ { "a", { { "b", { "//machine/share" } } } } }), std::runtime_error);

	const Access access({ Base / "one" });
	EXPECT_THROW(access.Readable("\\\\machine\\share\\a.glb"), std::runtime_error);
	EXPECT_NO_THROW(access.Readable((Base / "outside/a.glb").string()));
}

TEST(MCP, Base64)
{
	const auto text = [](std::string_view data)
	{ return StringUtils::Base64({ reinterpret_cast<const uint8_t*>(data.data()), data.size() }); };
	EXPECT_EQ(text(""), "");
	EXPECT_EQ(text("f"), "Zg==");
	EXPECT_EQ(text("fo"), "Zm8=");
	EXPECT_EQ(text("foo"), "Zm9v");
	EXPECT_EQ(text("foobar"), "Zm9vYmFy");
}
