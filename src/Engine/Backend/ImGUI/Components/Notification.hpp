#pragma once
#include "Engine/Backend/ImGUI/Base.hpp"

namespace IzEngine
{
	enum class NotificationLevel
	{
		Info,
		Success,
		Warning,
		Error
	};

	struct Notification
	{
		uint64_t ID = 0;
		std::string Message;
		NotificationLevel Level = NotificationLevel::Info;
		double Time = 0; // When it starts to show, which may be later than now.
		float Duration = 4.0f;
		float Slot = -1.0f;			   // Where it stands in the stack, animated so that the others slide into a gap.
		std::function<void()> OnClick; // Run by a click, which also takes it away.
		std::vector<std::pair<std::string, std::function<void()>>> Buttons; // Below the text. They take it away too.
		std::optional<float> Progress; // A bar from 0 to 1. At 0 nobody knows yet how far it is.
		std::function<bool()> Holds;   // It goes away once this is no longer so.
	};

	class API Notifications
	{
	public:
		static inline std::vector<Notification> List;
		static inline size_t Max = 8;
		static inline vec2 Corner = Anchors::TopRight; // The corner of the screen they stack up from.
		static constexpr float Stays =
			std::numeric_limits<float>::infinity(); // Until it is dismissed, whatever is clicked.

		static void Push(const std::string& message, NotificationLevel level = NotificationLevel::Info,
			float duration = 4.0f, float delay = 0.0f, std::function<void()> onClick = {});
		static uint64_t Push(Notification notification);
		static Notification* Find(uint64_t id);
		static void Dismiss(uint64_t id);
		static void Clear();
		static void Render();

	private:
		static inline uint64_t LastID = 0;

		static bool Draw(const Notification& notification, const vec2& size, float wrap, float alpha,
			std::function<void()>& action);
		static float Below(const Notification& notification);
		static ImU32 Accent(NotificationLevel level);
		static float Fade(const Notification& notification, double time);
	};
}
