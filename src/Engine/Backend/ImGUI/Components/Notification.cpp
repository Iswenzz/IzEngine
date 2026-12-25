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
		if (message.empty())
			return;

		while (List.size() >= Max)
			List.erase(List.begin());

		List.push_back({ .ID = ++LastID,
			.Message = message,
			.Level = level,
			.Time = UI::Time() + std::max(0.0f, delay),
			.Duration = duration,
			.OnClick = std::move(onClick) });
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
			const vec2 size = { std::max(text.x + padding * 2 + accent, font * MinWidthScale), text.y + padding * 2 };

			if (notification.Slot < 0.0f)
				notification.Slot = target;
			else
				notification.Slot +=
					(target - notification.Slot) * std::clamp(UI::DeltaTime() * StackSpeed, 0.0f, 1.0f);

			if (Draw(notification, size, wrap, Fade(notification, time)))
			{
				notification.Duration = 0.0f;
				action = notification.OnClick;
			}
			target += size.y + font * SpacingScale;
		}
		std::erase_if(List, [time](const Notification& notification)
			{ return time > notification.Time + notification.Duration; });

		// Last, since it may push another.
		if (action)
			action();
	}

	// A window of its own, in front of all others, so that a click on it goes nowhere else. True for that click.
	bool Notifications::Draw(const Notification& notification, const vec2& size, float wrap, float alpha)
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

		const bool clicked = ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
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
