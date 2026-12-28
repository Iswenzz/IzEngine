#pragma once
#include "Asset.hpp"

namespace IzEngine::Assets
{
	class API Shapes
	{
	public:
		static Ref<Mesh> Cube(const std::string& id, float size = 1.0f, const std::string& material = {});
		static Ref<Mesh> Sphere(const std::string& id, float radius = 0.5f, int rings = 32,
			const std::string& material = {});
		static Ref<Mesh> Cylinder(const std::string& id, float size = 1.0f, int around = 48,
			const std::string& material = {});
		static Ref<Mesh> Ramp(const std::string& id, float size = 1.0f, const std::string& material = {});
		static Ref<Mesh> Plane(const std::string& id, float size = 1.0f, const std::string& material = {});
	};
}
