#pragma once
#include "Engine/Core/Common.hpp"

namespace IzEngine
{
	class API Mouse
	{
	public:
		static inline vec2 Position;
		static inline vec2 Delta;
		static inline vec2 LastDelta;
		static inline float ScrollDelta = 0;
		static inline vec2 HeldDelta; // How far a held mouse was moved since the last frame.

		static void Register();
		static void Process(uint64_t msg, uint64_t state);
		static void ProcessRaw(const void* input);

		static void Hold(bool state);
		static void Take(const vec2& at);
		static bool IsHeld();
		static bool IsTaken();
		static void Follow();

	private:
		static inline vec2 HeldAt;
		static inline vec2 HeldMoved;
		static inline bool IsAbsolute = false; // It says where it is and not how far it went, as on a remote desktop.
		static inline bool Held = false;
		static inline bool Taken = false;

		static void Pin();
	};
}
