#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/System/Process.hpp"

using namespace IzEngine;

static std::optional<int> Shell(const std::string& command, std::vector<std::string>& lines,
	std::function<bool()> cancelled = {})
{
	std::string error;
	const std::optional<int> code = Process::Run({ .Program = "cmd",
													 .Arguments = { "/d", "/c", command },
													 .Line = [&](const std::string& line) { lines.push_back(line); },
													 .IsCancelled = std::move(cancelled) },
		error);
	if (!code)
		lines.push_back(error);
	return code;
}

TEST(Process, TellsEveryLineAndHowItEnded)
{
	std::vector<std::string> lines;
	EXPECT_EQ(Shell("echo one& echo two 1>&2& echo.& exit 3", lines), 3);
	EXPECT_EQ(lines, (std::vector<std::string>{ "one", "two ", "" }));
}

// More than a pipe holds at once.
TEST(Process, TakesMuchOutput)
{
	std::vector<std::string> lines;
	EXPECT_EQ(Shell("for /l %i in (1,1,3000) do @echo A line that is long enough to fill what lies between %i", lines),
		0);
	ASSERT_EQ(lines.size(), 3000u);
	EXPECT_TRUE(lines.back().ends_with("3000"));
}

TEST(Process, PassesArgumentsWhole)
{
	std::string error;
	std::vector<std::string> lines;
	const std::vector<std::string> given = { "-NoProfile", "-Command", "& { $args | % { \"[$_]\" } } 'a b' 'c\\'" };
	EXPECT_EQ(Process::Run({ .Program = "powershell",
							   .Arguments = given,
							   .Line = [&](const std::string& line) { lines.push_back(line); } },
				  error),
		0);
	EXPECT_EQ(lines, (std::vector<std::string>{ "[a b]", "[c\\]" }));
}

TEST(Process, EndsWithWhateverItStartedWhenCancelled)
{
	std::vector<std::string> lines;
	const auto start = std::chrono::steady_clock::now();
	EXPECT_FALSE(Shell("cmd /d /c ping -n 30 127.0.0.1", lines, [&] { return !lines.empty(); }));
	EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(10));
	EXPECT_EQ(lines.back(), "cancelled");
}

TEST(Process, SaysWhatIsMissing)
{
	std::string error;
	EXPECT_FALSE(Process::Run({ .Program = "no-such-program" }, error));
	EXPECT_TRUE(error.contains("no-such-program"));
	EXPECT_TRUE(Process::Find("no-such-program").empty());
	EXPECT_FALSE(Process::Find("cmd").empty());
}
