#include "Timer.hpp"
#include "Device.hpp"

namespace IzEngine::RHI
{
	void DX9Device::CollectTimers(DX9TimerFrame& frame)
	{
		uint64_t frequency = 0;
		if (!frame.Pending || !frame.Frequency || frame.Frequency->GetData(&frequency, sizeof(frequency), 0) != S_OK
			|| !frequency)
			return;

		frame.Pending = false;
		Results.clear();

		for (size_t i = 0; i < frame.Used; i++)
		{
			uint64_t begin = 0;
			uint64_t end = 0;

			if (frame.Timers[i].Begin->GetData(&begin, sizeof(begin), 0) != S_OK
				|| frame.Timers[i].End->GetData(&end, sizeof(end), 0) != S_OK)
				continue;

			Results.push_back({ frame.Timers[i].Name,
				static_cast<float>(static_cast<double>(end - begin) * 1000.0 / static_cast<double>(frequency)) });
		}
	}

	void DX9Device::BeginTimer(const std::string& name)
	{
		DX9TimerFrame& frame = Frames[FrameIndex];
		if (frame.Used == frame.Timers.size())
		{
			DX9Timer timer;
			if (FAILED(Handle->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &timer.Begin))
				|| FAILED(Handle->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &timer.End)))
				return;

			frame.Timers.push_back(timer);
		}
		DX9Timer& timer = frame.Timers[frame.Used];
		timer.Name = name;
		timer.Begin->Issue(D3DISSUE_END);
		OpenTimers.push_back(frame.Used++);
	}

	void DX9Device::EndTimer()
	{
		if (OpenTimers.empty())
			return;

		Frames[FrameIndex].Timers[OpenTimers.back()].End->Issue(D3DISSUE_END);
		OpenTimers.pop_back();
	}

	const std::vector<TimerResult>& DX9Device::Timers() const
	{
		return Results;
	}
}
