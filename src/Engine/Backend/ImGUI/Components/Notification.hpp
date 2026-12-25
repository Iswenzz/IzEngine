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
		// When it starts to show, which may be later than now.
		double Time = 0;
		float Duration = 4.0f;
		// Where it stands in the stack, animated so that the others slide into a gap.
		float Slot = -1.0f;
		// Run by a click, which also takes it away.
		std::function<void()> OnClick;
	};

	class API Notifications
	{
	public:
		static inline std::vector<Notification> List;
		static inline size_t Max = 8;
		// The corner of the screen they stack up from.
		static inline vec2 Corner = Anchors::TopRight;

		static void Push(const std::string& message, NotificationLevel level = NotificationLevel::Info,
			float duration = 4.0f, float delay = 0.0f, std::function<void()> onClick = {});
		static void Clear();
		static void Render();

	private:
		static inline uint64_t LastID = 0;

		static bool Draw(const Notification& notification, const vec2& size, float wrap, float alpha);
		static ImU32 Accent(NotificationLevel level);
		static float Fade(const Notification& notification, double time);
	};
}
