#pragma once
#include "Engine/Core/Communication/Event.hpp"

namespace IzEngine
{
	using EventListener = std::function<void(Event& event)>;

	// The program on top of the engine. It writes and calls the first three itself.
	class Application
	{
	public:
		static void Prepare();
		static void Initialize();
		static void Shutdown();

		API static void Listen(EventListener listener);
		API static void Dispatch(Event& event);
	};
}
