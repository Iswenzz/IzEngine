#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/Memory/CodeWriter.hpp"

using namespace IzEngine;

static constexpr int First = 0x11223344;
static constexpr int Second = 0x55667788;

static std::atomic<bool> Inside = false;
static std::atomic<bool> Leave = false;

__declspec(noinline) static int Answer()
{
	return First;
}

__declspec(noinline) static void Stay()
{
	Inside = true;
	while (!Leave)
		std::this_thread::yield();
}

__declspec(noinline) static int Around()
{
	Stay();
	return First;
}

// Called where the compiler cannot see what comes back.
static int Call(int (*function)())
{
	int (*volatile hidden)() = function;
	return hidden();
}

// The code of a function up to the number that it gives back, which is another one now.
static std::vector<uint8_t> WithNumber(int (*function)(), int from, int to)
{
	constexpr size_t most = 48;
	const auto* code = reinterpret_cast<const uint8_t*>(function);
	for (size_t i = 0; i < most; i++)
	{
		if (std::memcmp(code + i, &from, sizeof(from)))
			continue;
		std::vector<uint8_t> bytes(code, code + i + sizeof(to));
		std::memcpy(bytes.data() + i, &to, sizeof(to));
		return bytes;
	}
	return {};
}

TEST(CodeWriter, WritesWhatOthersAreRunning)
{
	const std::vector<uint8_t> second = WithNumber(Answer, First, Second);
	const std::vector<uint8_t> first = WithNumber(Answer, First, First);
	ASSERT_FALSE(second.empty());

	std::atomic<bool> stop = false;
	std::atomic<int> wrong = 0;
	std::vector<std::jthread> others;
	for (int i = 0; i < 4; i++)
	{
		others.emplace_back(
			[&]
			{
				while (!stop)
				{
					const int answer = Call(Answer);
					wrong += answer != First && answer != Second;
				}
			});
	}
	const auto at = reinterpret_cast<uintptr_t>(Answer);
	for (int i = 0; i < 50; i++)
	{
		EXPECT_TRUE(CodeWriter::Write(at, second));
		EXPECT_EQ(Call(Answer), Second);
		EXPECT_TRUE(CodeWriter::Write(at, first));
		EXPECT_EQ(Call(Answer), First);
	}
	stop = true;
	others.clear();
	EXPECT_EQ(wrong, 0);
}

TEST(CodeWriter, WaitsForWhoeverComesBackIntoIt)
{
	const std::vector<uint8_t> second = WithNumber(Around, First, Second);
	const std::vector<uint8_t> first = WithNumber(Around, First, First);
	ASSERT_FALSE(second.empty());

	Inside = false;
	Leave = false;
	int answer = 0;
	std::jthread other([&] { answer = Call(Around); });
	while (!Inside)
		std::this_thread::yield();

	const auto at = reinterpret_cast<uintptr_t>(Around);
	EXPECT_FALSE(CodeWriter::Write(at, second));
	Leave = true;
	other.join();
	EXPECT_EQ(answer, First);

	EXPECT_TRUE(CodeWriter::Write(at, second));
	EXPECT_EQ(Call(Around), Second);
	EXPECT_TRUE(CodeWriter::Write(at, first));
}

TEST(CodeWriter, GoesOnWhenAThreadHasLeft)
{
	const std::vector<uint8_t> second = WithNumber(Around, First, Second);
	const std::vector<uint8_t> first = WithNumber(Around, First, First);
	ASSERT_FALSE(second.empty());

	Inside = false;
	Leave = true;
	std::jthread other([] { Call(Around); });
	while (!Inside)
		std::this_thread::yield();

	const auto at = reinterpret_cast<uintptr_t>(Around);
	EXPECT_TRUE(CodeWriter::Write(at, second));
	EXPECT_TRUE(CodeWriter::Write(at, first));
}
