#include "CameraController.hpp"

#include "Engine/Core/Input/Input.hpp"
#include "Engine/Core/Input/Mouse.hpp"

namespace IzEngine
{
	void CameraController::Look(Camera& camera, const vec2& motion) const
	{
		const vec3 forward = camera.Forward();
		const vec3 right = camera.Right();

		// Straight up or down only the side still says which way it is turned.
		const bool steep = std::abs(forward.y) > 0.99f;
		const float turned = steep ? std::atan2(right.z, right.x) : std::atan2(forward.x, -forward.z);
		const float yaw = turned + glm::radians(motion.x * Settings.RotationSpeed);
		const float pitch =
			std::asin(std::clamp(forward.y, -1.0f, 1.0f)) - glm::radians(motion.y * Settings.RotationSpeed);
		camera.Rotation = glm::angleAxis(-yaw, vec3(0, 1, 0))
			* glm::angleAxis(std::clamp(pitch, glm::radians(-89.5f), glm::radians(89.5f)), vec3(1, 0, 0));
	}

	// Around the pivot, which stays where it is in the picture.
	void CameraController::Orbit(Camera& camera, const vec2& motion) const
	{
		const vec3 away = glm::inverse(camera.Rotation) * (camera.Position - Pivot);
		Look(camera, motion);
		camera.Position = Pivot + camera.Rotation * away;
	}

	// What is as far as the pivot stays under the mouse. Height is that of the picture.
	void CameraController::Slide(Camera& camera, const vec2& motion, float height)
	{
		const float seen = camera.Mode == CameraMode::Orthographic
			? camera.Height
			: 2.0f * std::tan(glm::radians(camera.FieldOfView) * 0.5f) * glm::distance(camera.Position, Pivot);
		const vec3 step = (camera.Up() * motion.y - camera.Right() * motion.x) * (seen / std::max(height, 1.0f));

		camera.Position += step;
		Pivot += step;
	}

	void CameraController::Fly(Camera& camera, const vec3& wanted, float delta, float slowest)
	{
		const float step = std::min(delta, 0.1f);
		Velocity += (wanted - Velocity) * (1.0f - std::exp(-step * 14.0f));
		if (glm::length(Velocity) < slowest)
			Velocity = vec3(0.0f);
		camera.Position += Velocity * step;
	}

	// Right button to look, the keys in the places of W, A, S, D, Q and E to move, and the wheel to zoom a camera without
	// perspective.
	void CameraController::Update(Camera& camera, float delta)
	{
		const vec2 motion = Mouse::Position - LastMouse;
		LastMouse = Mouse::Position;
		const auto key = [](InputEnum id) { return Input::IsDown(Input::AtPlace(id)) ? 1.0f : 0.0f; };
		const float across = key(Key_D) - key(Key_A);
		const float ahead = key(Key_W) - key(Key_S);

		if (camera.Mode == CameraMode::Orthographic)
		{
			camera.Height = std::clamp(camera.Height * std::pow(1.0f - 0.1f * Settings.ZoomSpeed, Mouse::ScrollDelta),
				Settings.MinHeight, Settings.MaxHeight);
			Fly(camera, (camera.Right() * across + camera.Up() * ahead) * Settings.TranslationSpeed, delta);
			return;
		}
		if (Input::IsDown(Button_Right))
			Look(camera, motion);

		const vec3 wanted =
			camera.Forward() * ahead + camera.Right() * across + vec3(0, 1, 0) * (key(Key_E) - key(Key_Q));
		Fly(camera, wanted * Settings.TranslationSpeed, delta);
	}
}
