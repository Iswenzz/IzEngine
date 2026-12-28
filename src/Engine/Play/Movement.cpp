#include "Movement.hpp"

#include "Engine/Plugins/Registry.hpp"

namespace IzEngine::Play
{
	constexpr float GroundGrip = 60.0f; // How fast the speed changes, in metres per second squared.
	constexpr float AirGrip = 15.0f;

	static float SpeedOf(const MovementStep& step)
	{
		return step.IsCrouched							   ? step.Character.CrouchSpeed
			: step.Wanted.Sprint && step.Wanted.Move.y > 0 ? step.Character.SprintSpeed
														   : step.Character.Speed;
	}

	static vec3 Towards(const vec3& from, const vec3& to, float most)
	{
		const vec3 way = to - from;
		const float length = glm::length(way);
		return length <= most ? to : from + way * (most / length);
	}

	static void Walk(MovementStep& step)
	{
		const vec3 wanted =
			step.Heading * vec3(step.Wanted.Move.x, 0.0f, -step.Wanted.Move.y) * SpeedOf(step) + step.Ground;
		const vec3 level(step.Velocity.x, 0.0f, step.Velocity.z);

		// In the air what it has is kept until it asks for something else.
		const bool steers = step.OnGround || step.Wanted.Move != vec2(0.0f);
		const vec3 next = steers
			? Towards(level, vec3(wanted.x, 0.0f, wanted.z), (step.OnGround ? GroundGrip : AirGrip) * step.Delta)
			: level;
		float upward = step.OnGround ? step.Ground.y : step.Velocity.y;

		if (step.Jump)
		{
			upward = step.Ground.y + std::sqrt(2.0f * step.Character.Gravity * step.Character.JumpHeight);
			step.Jumped = true;
		}
		else
			upward -= step.Character.Gravity * step.Delta;
		step.Velocity = vec3(next.x, upward, next.z);
	}

	static void Fly(MovementStep& step)
	{
		const float upward = static_cast<float>(step.Wanted.Jump) - static_cast<float>(step.Wanted.Crouch);
		const float speed = step.Wanted.Sprint ? step.Character.SprintSpeed * 2.0f : step.Character.SprintSpeed;
		const vec3 wanted = step.Looking * vec3(step.Wanted.Move.x, 0.0f, -step.Wanted.Move.y) + vec3(0, upward, 0);
		step.Velocity = Towards(step.Velocity, wanted * speed, GroundGrip * step.Delta);
	}

	static bool AddOwn()
	{
		Registry::Add(std::string(), Movement{ "Walk", "Walks, runs, crouches and jumps", Walk });
		Registry::Add(std::string(), Movement{ "Fly", "Goes where it looks, without weight", Fly });
		return true;
	}

	static auto All()
	{
		[[maybe_unused]] static const bool ready = AddOwn();
		return Registry::All<Movement>();
	}

	const Movement* Movements::Find(const std::string& name)
	{
		const Movement* found = nullptr;
		for (const Registered<Movement>& movement : All())
		{
			if (movement.Item->Name == name)
				found = movement.Item;
		}
		return found;
	}

	std::vector<std::string> Movements::Names()
	{
		std::vector<std::string> names;
		for (const Registered<Movement>& movement : All())
		{
			if (!std::ranges::contains(names, movement.Item->Name))
				names.push_back(movement.Item->Name);
		}
		return names;
	}
}
