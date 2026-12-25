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
		// How far a held mouse was moved since the last frame.
		static inline vec2 HeldDelta;

		static void Register();
		static void Process(uint64_t msg, uint64_t state);
		static void ProcessRaw(const void* input);

		static void Hold(bool state);
		static bool IsHeld();
		static void Follow();

	private:
		static inline vec2 HeldAt;
		static inline bool Held = false;
	};
}
