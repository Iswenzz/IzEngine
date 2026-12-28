#pragma once
#include "Base.hpp"

#include <glm/gtc/quaternion.hpp>

namespace IzEngine::Physics
{
	inline JPH::Vec3 ToJolt(const vec3& v)
	{
		return JPH::Vec3(v.x, v.y, v.z);
	}

	inline JPH::Quat ToJolt(const glm::quat& q)
	{
		return JPH::Quat(q.x, q.y, q.z, q.w).Normalized();
	}

	inline vec3 FromJolt(JPH::Vec3Arg v)
	{
		return vec3(v.GetX(), v.GetY(), v.GetZ());
	}

	inline glm::quat FromJolt(JPH::QuatArg q)
	{
		return glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ());
	}
}
