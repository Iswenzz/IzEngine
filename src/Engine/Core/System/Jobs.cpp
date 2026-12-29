#include "Jobs.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine
{
	constexpr size_t MaxRunning = 2;

	static std::vector<Ref<Job>> Active;
	static std::mutex ActiveGuard;
	static uint64_t NextJob = 1;

	const char* JobCancelled::what() const noexcept
	{
		return "cancelled";
	}

	// Throws JobCancelled when the job is no longer wanted.
	void JobContext::Progress(float fraction, const std::string& text)
	{
		if (Cancel)
			throw JobCancelled();

		const std::scoped_lock lock(Guard);
		Fraction = std::clamp(fraction, 0.0f, 1.0f);
		if (!text.empty())
			Text = text;
	}

	void JobContext::Fail(const std::string& reason)
	{
		const std::scoped_lock lock(Guard);
		if (Error.empty())
			Error = reason.empty() ? "failed" : reason;
	}

	bool JobContext::IsCancelled() const
	{
		return Cancel;
	}

	JobState Job::State() const
	{
		return static_cast<JobState>(Phase.load());
	}

	float Job::Progress() const
	{
		const std::scoped_lock lock(Context.Guard);
		return Context.Fraction;
	}

	std::string Job::Text() const
	{
		const std::scoped_lock lock(Context.Guard);
		return Context.Text;
	}

	std::string Job::Error() const
	{
		const std::scoped_lock lock(Context.Guard);
		return Context.Error;
	}

	void Job::Cancel()
	{
		Context.Cancel = true;
	}

	bool Job::IsOver() const
	{
		return State() >= JobState::Done;
	}

	Ref<Job> Jobs::Start(JobDesc desc)
	{
		auto job = CreateRef<Job>();
		job->Name = desc.Name;
		job->Plugins = desc.Plugins;
		job->InFront = desc.InFront;
		job->Desc = std::move(desc);

		const std::scoped_lock lock(ActiveGuard);
		job->Id = NextJob++;
		Active.push_back(job);
		return job;
	}

	void Jobs::Pump()
	{
		std::vector<Ref<Job>> finished;
		{
			const std::scoped_lock lock(ActiveGuard);
			size_t running = 0;

			for (const Ref<Job>& job : Active)
				running += job->State() == JobState::Running;

			for (const Ref<Job>& job : Active)
			{
				if (job->State() == JobState::Waiting && job->Context.Cancel)
					job->Phase = static_cast<int>(JobState::Finishing);
				if (job->State() != JobState::Waiting || running >= MaxRunning)
					continue;

				running++;
				job->Phase = static_cast<int>(JobState::Running);
				job->Thread = std::thread(
					[raw = job.get()]
					{
						try
						{
							raw->Desc.Work(raw->Context);
						}
						catch (const JobCancelled&)
						{
							raw->Context.Cancel = true;
						}
						catch (const std::exception& e)
						{
							raw->Context.Fail(e.what());
						}
						catch (...)
						{
							raw->Context.Fail("an unknown error");
						}
						raw->Phase = static_cast<int>(JobState::Finishing);
					});
			}
			for (const Ref<Job>& job : Active)
			{
				if (job->State() == JobState::Finishing)
					finished.push_back(job);
			}
			std::erase_if(Active, [&](const Ref<Job>& job) { return std::ranges::contains(finished, job); });
		}
		for (const Ref<Job>& job : finished)
		{
			if (job->Thread.joinable())
				job->Thread.join();

			const std::string error = job->Error();
			const JobState state = job->Context.Cancel ? JobState::Cancelled
				: error.empty()						   ? JobState::Done
													   : JobState::Failed;

			// Both functions may live in a plugin, so neither outlasts the job.
			const auto done = std::move(job->Desc.Done);
			job->Desc = {};
			job->Phase = static_cast<int>(state);

			if (state == JobState::Failed)
				Log::WriteLine(Channel::Error, "{}: {}", job->Name, error);
			if (done)
				done(state, error);
		}
	}

	std::vector<Ref<Job>> Jobs::List()
	{
		const std::scoped_lock lock(ActiveGuard);
		return Active;
	}

	bool Jobs::IsBusy()
	{
		const std::scoped_lock lock(ActiveGuard);
		return !Active.empty();
	}

	static void Stop(const std::function<bool(const Job&)>& wanted)
	{
		for (;;)
		{
			bool left = false;
			for (const Ref<Job>& job : Jobs::List())
			{
				if (!wanted(*job))
					continue;

				job->Cancel();
				left = true;
			}
			if (!left)
				return;

			Jobs::Pump();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}

	void Jobs::StopPlugin(const std::string& plugin)
	{
		Stop([&](const Job& job) { return std::ranges::contains(job.Plugins, plugin); });
	}

	void Jobs::StopAll()
	{
		Stop([](const Job&) { return true; });
	}

	void Jobs::Wait(const Ref<Job>& job)
	{
		while (!job->IsOver())
		{
			Pump();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}
}
