#pragma once
#include "Engine/Core/Input/Input.hpp"
#include "Engine/Core/Math/Math.hpp"

namespace IzEngine::Play
{
	// Something a player can do, apart from walking, and the keys for it. The newest of a name is taken.
	struct Action
	{
		std::string Name;
		std::string Help;
		std::vector<InputEnum> Keys;
	};

	class API Actions
	{
	public:
		static const Action* Find(const std::string& name);
		static std::vector<std::string> Names();
	};

	// What a player wants, wherever that comes from: keys, a script or another computer.
	struct API Controls
	{
		static inline float TurnSpeed = 0.1f;	 // Degrees for each count of the mouse,
		static inline float StickSpeed = 220.0f; // and in a second with the stick all the way.

		vec2 Move = vec2(0.0f); // To the right and ahead, one at most.
		vec2 Look = vec2(0.0f); // Degrees to turn right and up. Taken once.
		bool Jump = false;
		bool Crouch = false;
		bool Sprint = false;
		std::set<std::string, std::less<>> Actions; // Those that are held.

		static Controls Read(float delta);
	};
}
