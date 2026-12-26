#pragma once
#include "Engine/Core/Base.hpp"

namespace IzEngine
{
	// Linear red, green and blue, from the top.
	struct FlipPicture
	{
		int Width = 0;
		int Height = 0;
		bool HighRange = false;
		std::vector<float> Values;

		size_t Row() const;
	};

	struct FlipResult
	{
		float Mean = 0.0f;
		// Of each pixel, from 0 to 1.
		std::vector<float> Errors;
	};

	// How different two pictures look, by NVIDIA's FLIP (github.com/NVlabs/flip, BSD 3-Clause).
	class Flip
	{
	public:
		static FlipResult Compare(FlipPicture reference, FlipPicture test, bool lowRange = false);
		static FlipPicture Shrink(const FlipPicture& picture, int times);
		static int Run(std::vector<std::string> arguments);
	};
}
