#include "Notification.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

namespace IzEngine
{
	constexpr float MarginScale = 0.75f;
	constexpr float PaddingScale = 0.5f;
	constexpr float SpacingScale = 0.35f;
	constexpr float AccentScale = 0.16f;
	constexpr float RoundingScale = 0.25f;
	constexpr float MinWidthScale = 9.0f;
	constexpr float MaxWidthScale = 28.0f;
	constexpr float BusyWidthScale = 20.0f;
	constexpr float BarScale = 0.3f;

	constexpr float SlideTime = 0.25f;
	constexpr float StackSpeed = 12.0f;

	constexpr ImU32 NotificationBackground = IM_COL32(6, 6, 8, 235);
	constexpr ImU32 NotificationBorder = IM_COL32(255, 255, 255, 26);
	constexpr ImU32 NotificationText = IM_COL32(236, 236, 240, 255);

	static float EaseOut(float t)
	{
		t = std::clamp(t, 0.0f, 1.0f);
		const float inverse = 1.0f - t;
		return 1.0f - inverse * inverse * inverse;
	}

	static ImU32 WithAlpha(ImU32 color, float alpha)
	{
		const auto channel = static_cast<ImU32>(((color >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(alpha, 0.0f, 1.0f));
		return (color & ~IM_COL32_A_MASK) | (channel << IM_COL32_A_SHIFT);
	}

	void Notifications::Push(const std::string& message, NotificationLevel level, float duration, float delay,
		std::function<void()> onClick)
	{
		if (!message.empty())
			Push({ .Message = message,
				.Level = level,
				.Time = std::max(0.0f, delay),
				.Duration = duration,
				.OnClick = std::move(onClick) });
	}

	// Its time is counted from now. The oldest makes room, unless it is one that stays.
	uint64_t Notifications::Push(Notification notification)
	{
		while (List.size() >= Max)
		{
			const auto oldest =
				std::ranges::find_if(List, [](const Notification& one) { return one.Duration != Stays; });
			if (oldest == List.end())
				break;
			List.erase(oldest);
		}
		notification.ID = ++LastID;
		notification.Time += UI::Time();
		List.push_back(std::move(notification));
		return LastID;
	}

	Notification* Notifications::Find(uint64_t id)
	{
		const auto it = std::ranges::find(List, id, &Notification::ID);
		return it != List.end() ? &*it : nullptr;
	}

	void Notifications::Dismiss(uint64_t id)
	{
		std::erase_if(List, [id](const Notification& notification) { return notification.ID == id; });
	}

	void Notifications::Clear()
	{
		List.clear();
	}

	void Notifications::Render()
	{
		const double time = UI::Time();
		const float font = ImGui::GetFontSize();
		const float padding = font * PaddingScale;
		const float accent = std::max(2.0f, font * AccentScale);
		const float wrap = font * MaxWidthScale;

		float target = font * MarginScale;
		std::function<void()> action;

		for (auto& notification : List)
		{
			// A delayed one takes no slot until its turn.
			if (time < notification.Time)
				continue;

			const vec2 text = ImGui::CalcTextSize(notification.Message.c_str(), nullptr, false, wrap);
			const float least = font * (notification.Progress ? BusyWidthScale : MinWidthScale);
			const vec2 size = { std::max(text.x + padding * 2 + accent, least),
				text.y + padding * 2 + Below(notification) };

			if (notification.Slot < 0.0f)
				notification.Slot = target;
			else
				notification.Slot +=
					(target - notification.Slot) * std::clamp(UI::DeltaTime() * StackSpeed, 0.0f, 1.0f);

			if (Draw(notification, size, wrap, Fade(notification, time), action) && notification.Duration != Stays)
				notification.Duration = 0.0f;
			target += size.y + font * SpacingScale;
		}
		std::erase_if(List,
			[time](const Notification& notification) {
				return time > notification.Time + notification.Duration
					|| (notification.Holds && !notification.Holds());
			});

		// Last, since it may push another.
		if (action)
			action();
	}

	// The height of what it has besides its text.
	float Notifications::Below(const Notification& notification)
	{
		const float gap = ImGui::GetFontSize() * PaddingScale;
		return (notification.Progress ? gap + ImGui::GetFontSize() * BarScale : 0.0f)
			+ (notification.Buttons.empty() ? 0.0f : gap + ImGui::GetFrameHeight());
	}

	// A window of its own, in front of all others, so that a click on it goes nowhere else. True for that click, with
	// what it asks for.
	bool Notifications::Draw(const Notification& notification, const vec2& size, float wrap, float alpha,
		std::function<void()>& action)
	{
		const float font = ImGui::GetFontSize();
		const float margin = font * MarginScale;
		const float padding = font * PaddingScale;
		const float rounding = font * RoundingScale;
		const float accent = std::max(2.0f, font * AccentScale);
		const float slide = (1.0f - alpha) * (size.x + margin * 2);

		const ImGuiViewport* screen = ImGui::GetMainViewport();
		const bool right = Corner.x > 0.5f;
		const bool below = Corner.y > 0.5f;
		const vec2 position = { right ? screen->Size.x - margin - size.x + slide : margin - slide,
			below ? screen->Size.y - notification.Slot - size.y : notification.Slot };

		ImGui::SetNextWindowPos(vec2(screen->Pos) + position);
		ImGui::SetNextWindowSize(size);
#ifdef IMGUI_HAS_VIEWPORT
		ImGui::SetNextWindowViewport(screen->ID);
#endif
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.0f, 1.0f));
		ImGui::Begin(std::format("##notification{}", notification.ID).c_str(), nullptr,
			UI::Open ? ImGuiWindowFlags_Notification & ~ImGuiWindowFlags_NoMouseInputs : ImGuiWindowFlags_Notification);
		ImGui::PopStyleVar(2);

		const vec2 topLeft = ImGui::GetWindowPos();
		const vec2 bottomRight = topLeft + size;
		ImDrawList* draw = ImGui::GetWindowDrawList();

		draw->AddRectFilled(topLeft, bottomRight, WithAlpha(NotificationBackground, alpha), rounding);
		draw->AddRect(topLeft, bottomRight, WithAlpha(NotificationBorder, alpha), rounding);
		draw->AddRectFilled(topLeft, { topLeft.x + accent, bottomRight.y },
			WithAlpha(Accent(notification.Level), alpha), rounding, ImDrawFlags_RoundCornersLeft);
		draw->AddText(nullptr, 0.0f, topLeft + vec2(accent + padding, padding), WithAlpha(NotificationText, alpha),
			notification.Message.c_str(), nullptr, wrap);

		const float left = accent + padding;
		float at = size.y - Below(notification) - padding;
		if (notification.Progress)
		{
			// Without a number, a part of the bar runs along it.
			const float wide = size.x - left - padding;
			const float done = std::clamp(*notification.Progress, 0.0f, 1.0f);
			const float run = static_cast<float>(std::fmod(UI::Time() * 0.6, 1.0)) * 1.3f - 0.3f;
			const float from = done > 0.0f ? 0.0f : std::max(run, 0.0f);
			const float to = done > 0.0f ? done : std::min(run + 0.3f, 1.0f);

			at += padding;
			const vec2 bar = topLeft + vec2(left, at);
			const float thick = font * BarScale;
			draw->AddRectFilled(bar, bar + vec2(wide, thick), WithAlpha(NotificationBorder, alpha), thick * 0.5f);
			draw->AddRectFilled(bar + vec2(wide * from, 0.0f), bar + vec2(wide * to, thick),
				WithAlpha(Accent(notification.Level), alpha), thick * 0.5f);
			at += thick;
		}
		bool clicked = false;
		if (!notification.Buttons.empty())
		{
			ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(alpha, 0.01f));
			ImGui::SetCursorPos(vec2(left, at + padding));
			for (const auto& [label, run] : notification.Buttons)
			{
				if (ImGui::Button(label.c_str()))
				{
					clicked = true;
					action = run;
				}
				ImGui::SameLine();
			}
			ImGui::PopStyleVar();
		}
		if (!clicked && !ImGui::IsAnyItemHovered() && ImGui::IsWindowHovered()
			&& ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			clicked = true;
			action = notification.OnClick;
		}
		ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
		ImGui::End();
		return clicked;
	}

	ImU32 Notifications::Accent(NotificationLevel level)
	{
		switch (level)
		{
		case NotificationLevel::Success:
			return IM_COL32(64, 214, 122, 255);
		case NotificationLevel::Warning:
			return IM_COL32(255, 176, 46, 255);
		case NotificationLevel::Error:
			return IM_COL32(238, 78, 78, 255);
		default:
			return ImGui::GetColorU32(ImGuiCol_ButtonActive);
		}
	}

	// The closer end of the lifetime decides, so a toast shorter than two slides still fades out.
	float Notifications::Fade(const Notification& notification, double time)
	{
		const auto elapsed = static_cast<float>(time - notification.Time);
		const float remaining = notification.Duration - elapsed;
		return std::min(EaseOut(elapsed / SlideTime), EaseOut(remaining / SlideTime));
	}
}
