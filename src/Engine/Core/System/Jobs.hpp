#pragma once
#include "Engine/Core/Base.hpp"
#include "Engine/Core/Base/Ref.hpp"

namespace IzEngine
{
	enum class JobState : int
	{
		Waiting,
		Running,
		Finishing, // Its work is over; the main thread still has to take the result.
		Done,
		Failed,
		Cancelled,
	};

	class API JobContext
	{
	public:
		void Progress(float fraction, const std::string& text = {});
		void Fail(const std::string& reason);
		bool IsCancelled() const;

	private:
		friend class Jobs;
		friend class Job;

		std::atomic<bool> Cancel = false;
		mutable std::mutex Guard;
		float Fraction = 0.0f;
		std::string Text;
		std::string Error;
	};

	class API JobCancelled : public std::exception
	{
	public:
		const char* what() const noexcept override;
	};

	struct JobDesc
	{
		std::string Name;
		std::vector<std::string> Plugins;
		std::function<void(JobContext&)> Work;
		std::function<void(JobState, const std::string& error)> Done; // Last, on the main thread, whatever the outcome.
		bool InFront = false; // Somebody waits for it: the Editor says so where they look, and lets them end it.
	};

	class API Job
	{
	public:
		uint64_t Id = 0;
		std::string Name;
		std::vector<std::string> Plugins;
		bool InFront = false;

		JobState State() const;
		float Progress() const;
		std::string Text() const;
		std::string Error() const;
		void Cancel();
		bool IsOver() const;

	private:
		friend class Jobs;

		JobContext Context;
		std::atomic<int> Phase = 0;
		JobDesc Desc;
		std::thread Thread;
	};

	class API Jobs
	{
	public:
		static Ref<Job> Start(JobDesc desc);
		static void Pump();
		static std::vector<Ref<Job>> List();
		static bool IsBusy();
		static void StopPlugin(const std::string& plugin);
		static void StopAll();
		static void Wait(const Ref<Job>& job);
	};
}
