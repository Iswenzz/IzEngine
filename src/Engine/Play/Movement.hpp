#pragma once
#include "Controls.hpp"

#include "Engine/Scene/Component.hpp"

namespace IzEngine::Play
{
	// One step of a character. A way of moving reads it and leaves the velocity it wants.
	struct MovementStep
	{
		const World::CharacterComponent& Character;
		const Controls& Wanted;
		glm::quat Heading; // Level, where the body faces.
		glm::quat Looking;
		float Delta = 0.0f;
		bool OnGround = false;
		bool IsCrouched = false;
		bool Jump = false;		  // Asked for, and there was ground a moment ago.
		vec3 Ground = vec3(0.0f); // The velocity of what it stands on.
		vec3 Velocity = vec3(0.0f);
		bool Jumped = false; // Set by the one that did.
	};

	// A way of moving under a name. The newest of a name is taken.
	struct Movement
	{
		std::string Name;
		std::string Help;
		std::function<void(MovementStep& step)> Step;
	};

	class API Movements
	{
	public:
		static const Movement* Find(const std::string& name);
		static std::vector<std::string> Names();
	};
}
