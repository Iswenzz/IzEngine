#include "Application.hpp"

namespace IzEngine
{
	static std::vector<EventListener> Listeners;

	void Application::Listen(EventListener listener)
	{
		Listeners.push_back(std::move(listener));
	}

	void Application::Dispatch(Event& event)
	{
		for (const EventListener& listener : Listeners)
			listener(event);
	}
}
