#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/System/Jobs.hpp"

using namespace IzEngine;

TEST(Jobs, WorkRunsAsideAndTheResultComesHome)
{
	const std::thread::id home = std::this_thread::get_id();
	std::thread::id worked;
	std::thread::id finished;
	const Ref<Job> job = Jobs::Start({ .Name = "Sum",
		.Work =
			[&](JobContext& context)
		{
			worked = std::this_thread::get_id();
			context.Progress(0.25f, "Adding");
		},
		.Done =
			[&](JobState state, const std::string& error)
		{
			finished = std::this_thread::get_id();
			EXPECT_EQ(state, JobState::Done);
			EXPECT_TRUE(error.empty());
		} });
	EXPECT_EQ(job->State(), JobState::Waiting);
	Jobs::Wait(job);
	EXPECT_EQ(job->State(), JobState::Done);
	EXPECT_NE(worked, home);
	EXPECT_EQ(finished, home);
	EXPECT_FLOAT_EQ(job->Progress(), 0.25f);
	EXPECT_EQ(job->Text(), "Adding");
	EXPECT_FALSE(Jobs::IsBusy());
}

TEST(Jobs, EveryWayOfFailingGivesAReason)
{
	const std::vector<std::pair<std::string, std::function<void(JobContext&)>>> ways = {
		{ "out of cheese", [](JobContext&) { throw std::runtime_error("out of cheese"); } },
		{ "it said so", [](JobContext& context) { context.Fail("it said so"); } },
		{ "an unknown error", [](JobContext&) { throw 5; } },
		{ "failed", [](JobContext& context) { context.Fail(""); } },
	};
	for (const auto& [reason, work] : ways)
	{
		std::string told;
		const Ref<Job> job = Jobs::Start({ .Name = "Fails",
			.Work = work,
			.Done = [&](JobState state, const std::string& error)
			{
				EXPECT_EQ(state, JobState::Failed);
				told = error;
			} });
		Jobs::Wait(job);
		EXPECT_EQ(job->Error(), reason);
		EXPECT_EQ(told, reason);
	}
}

TEST(Jobs, CancellingReachesTheWork)
{
	JobState told = JobState::Waiting;
	const Ref<Job> job = Jobs::Start({ .Name = "Endless",
		.Work =
			[](JobContext& context)
		{
			for (;;)
				context.Progress(0.5f);
		},
		.Done = [&](JobState state, const std::string&) { told = state; } });

	Jobs::Pump();
	EXPECT_EQ(job->State(), JobState::Running);
	job->Cancel();
	Jobs::Wait(job);
	EXPECT_EQ(told, JobState::Cancelled);

	bool ran = false;
	const Ref<Job> early = Jobs::Start({ .Name = "Early", .Work = [&](JobContext&) { ran = true; } });

	early->Cancel();
	Jobs::Wait(early);
	EXPECT_EQ(early->State(), JobState::Cancelled);
	EXPECT_FALSE(ran);
}

TEST(Jobs, StoppingAPluginLeavesTheOthers)
{
	const auto endless = [](JobContext& context)
	{
		for (;;)
			context.Progress(0.0f);
	};
	const Ref<Job> mine = Jobs::Start({ .Name = "Mine", .Plugins = { "Another", "Mine" }, .Work = endless });
	const Ref<Job> other = Jobs::Start({ .Name = "Other", .Plugins = { "Other" }, .Work = endless });

	Jobs::Pump();
	Jobs::StopPlugin("Mine");
	EXPECT_EQ(mine->State(), JobState::Cancelled);
	EXPECT_EQ(other->State(), JobState::Running);
	Jobs::StopAll();
	EXPECT_EQ(other->State(), JobState::Cancelled);
	EXPECT_TRUE(Jobs::List().empty());
}

TEST(Jobs, ManyJobsAllFinish)
{
	std::atomic<int> running = 0;
	std::atomic<int> most = 0;
	std::atomic<int> done = 0;

	for (int i = 0; i < 50; i++)
	{
		Jobs::Start({ .Name = "One of many",
			.Work = [&](JobContext&)
			{
				const int now = ++running;
				for (int seen = most; now > seen && !most.compare_exchange_weak(seen, now);)
				{
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
				running--;
				done++;
			} });
	}
	while (Jobs::IsBusy())
		Jobs::Pump();

	EXPECT_EQ(done, 50);
	EXPECT_LE(most, 2);
}
