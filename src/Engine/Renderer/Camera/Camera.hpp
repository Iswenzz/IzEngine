#pragma once
#include "Engine/Core/Math/Math.hpp"

namespace IzEngine
{
	enum class CameraMode
	{
		Perspective,
		Orthographic
	};

	// Looks along its own negative Z, with Y up.
	class API Camera
	{
	public:
		CameraMode Mode = CameraMode::Perspective;
		vec3 Position = vec3(0.0f);
		glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		// From top to bottom: degrees in perspective, units of the world without it.
		float FieldOfView = 60.0f;
		float Height = 10.0f;
		float Near = 0.1f;
		float Far = 50000.0f;

		vec3 Forward() const;
		vec3 Up() const;
		vec3 Right() const;
		void LookAt(const vec3& target, const vec3& up = vec3(0.0f, 1.0f, 0.0f));

		mat4 View() const;
		mat4 Projection(float aspect) const;
		mat4 ViewProjection(float aspect) const;
	};
}
