#pragma once
#include "Camera.hpp"

namespace IzEngine
{
	struct CameraControllerSettings
	{
		// Degrees for each pixel the mouse moves.
		float RotationSpeed = 0.15f;
		// Units a second.
		float TranslationSpeed = 5.0f;
		float ZoomSpeed = 1.0f;
		float MinHeight = 0.1f;
		float MaxHeight = 10000.0f;
	};

	class API CameraController
	{
	public:
		CameraControllerSettings Settings;
		vec3 Pivot = vec3(0.0f);
		vec3 Velocity = vec3(0.0f);

		void Look(Camera& camera, const vec2& motion) const;
		void Orbit(Camera& camera, const vec2& motion) const;
		void Slide(Camera& camera, const vec2& motion, float height);
		void Fly(Camera& camera, const vec3& wanted, float delta, float slowest = 1e-4f);

		void Update(Camera& camera, float delta);

	private:
		vec2 LastMouse = vec2(0.0f);
	};
}
