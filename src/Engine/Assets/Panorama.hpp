#pragma once
#include "Asset.hpp"

namespace IzEngine::Assets
{
	struct PanoramaSun
	{
		vec3 Direction = vec3(0.0f, 1.0f, 0.0f); // To it.
		vec3 Color = vec3(1.0f);
		float Intensity = 0.0f;
	};

	// Light from all around in one picture, twice as wide as high. Its middle is what a camera sees that is not turned.
	class API Panorama
	{
	public:
		uint32_t Width = 0;
		uint32_t Height = 0;
		std::vector<vec3> Pixels; // From the top left, linear and as bright as it was.

		static std::optional<Panorama> Decode(std::span<const uint8_t> file, std::string& error);

		vec3 Direction(float x, float y) const;
		vec3 Sample(const vec3& direction) const;
		float SolidAngle(uint32_t row) const;
		std::optional<PanoramaSun> TakeSun();
		Ref<Texture> Cube(uint32_t largest = 1024) const;

	private:
		Panorama Half() const;
	};
}
