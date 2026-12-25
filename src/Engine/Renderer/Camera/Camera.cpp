#include "Camera.hpp"

namespace IzEngine
{
	vec3 Camera::Forward() const
	{
		return Rotation * vec3(0.0f, 0.0f, -1.0f);
	}

	vec3 Camera::Up() const
	{
		return Rotation * vec3(0.0f, 1.0f, 0.0f);
	}

	vec3 Camera::Right() const
	{
		return Rotation * vec3(1.0f, 0.0f, 0.0f);
	}

	void Camera::LookAt(const vec3& target, const vec3& up)
	{
		const vec3 away = Position - target;
		if (glm::dot(away, away) == 0.0f)
			return;

		const vec3 back = glm::normalize(away);
		vec3 right = glm::cross(up, back);

		if (glm::dot(right, right) < 1e-8f)
			right = glm::cross(std::abs(back.z) < 0.9f ? vec3(0.0f, 0.0f, 1.0f) : vec3(0.0f, 1.0f, 0.0f), back);

		right = glm::normalize(right);
		Rotation = glm::normalize(glm::quat_cast(mat3(right, glm::cross(back, right), back)));
	}

	mat4 Camera::View() const
	{
		const mat3 turn = glm::transpose(glm::mat3_cast(Rotation));
		mat4 view = mat4(turn);

		view[3] = vec4(turn * -Position, 1.0f);
		return view;
	}

	// Depth runs from one at the near plane to zero at the far one, which keeps it exact far away.
	mat4 Camera::Projection(float aspect) const
	{
		mat4 projection(0.0f);
		if (Mode == CameraMode::Orthographic)
		{
			projection[0][0] = 2.0f / (Height * aspect);
			projection[1][1] = 2.0f / Height;
			projection[2][2] = 1.0f / (Far - Near);
			projection[3][2] = Far / (Far - Near);
			projection[3][3] = 1.0f;
			return projection;
		}
		const float scale = 1.0f / std::tan(glm::radians(FieldOfView) * 0.5f);
		projection[0][0] = scale / aspect;
		projection[1][1] = scale;
		projection[2][2] = Near / (Far - Near);
		projection[2][3] = -1.0f;
		projection[3][2] = Far * Near / (Far - Near);
		return projection;
	}

	mat4 Camera::ViewProjection(float aspect) const
	{
		return Projection(aspect) * View();
	}
}
