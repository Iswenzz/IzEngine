#include "Timer.hpp"
#include "Device.hpp"

namespace IzEngine::RHI
{
	void DX11Device::CollectTimers(DX11TimerFrame& frame)
	{
		if (!frame.Pending)
			return;

		D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint = {};
		const HRESULT result = Context->GetData(frame.Disjoint.Get(), &disjoint, sizeof(disjoint), 0);

		if (result == S_FALSE)
			return;

		frame.Pending = false;
		std::vector<TimerResult> times;
		for (size_t i = 0; i < frame.Used; i++)
		{
			uint64_t begin = 0;
			uint64_t end = 0;

			if (Context->GetData(frame.Timers[i].Begin.Get(), &begin, sizeof(begin), 0) != S_OK
				|| Context->GetData(frame.Timers[i].End.Get(), &end, sizeof(end), 0) != S_OK)
				continue;

			times.push_back({ frame.Timers[i].Name,
				static_cast<float>(static_cast<double>(end - begin) * 1000.0
					/ static_cast<double>(std::max(disjoint.Frequency, UINT64{ 1 }))) });
		}
		if (result == S_OK && !disjoint.Disjoint)
			Results = std::move(times);
	}

	void DX11Device::BeginTimer(const std::string& name)
	{
		if (!IsTiming)
			return;

		DX11TimerFrame& frame = Frames[FrameIndex];
		if (frame.Used == frame.Timers.size())
		{
			const D3D11_QUERY_DESC desc = { D3D11_QUERY_TIMESTAMP, 0 };
			DX11Timer& timer = frame.Timers.emplace_back();

			Handle->CreateQuery(&desc, &timer.Begin);
			Handle->CreateQuery(&desc, &timer.End);
		}
		DX11Timer& timer = frame.Timers[frame.Used];
		timer.Name = name;
		Context->End(timer.Begin.Get());
		OpenTimers.push_back(frame.Used++);
	}

	void DX11Device::EndTimer()
	{
		if (OpenTimers.empty())
			return;

		Context->End(Frames[FrameIndex].Timers[OpenTimers.back()].End.Get());
		OpenTimers.pop_back();
	}

	const std::vector<TimerResult>& DX11Device::Timers() const
	{
		return Results;
	}
}
