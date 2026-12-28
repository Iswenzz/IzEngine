#include "Panorama.hpp"

#include <glm/gtc/packing.hpp>

#pragma warning(push, 0)
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_HDR
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 16384
#include <stb_image.h>
#pragma warning(pop)

namespace IzEngine::Assets
{
	static float Luminance(const vec3& color)
	{
		return glm::dot(color, vec3(0.2126f, 0.7152f, 0.0722f));
	}

	std::optional<Panorama> Panorama::Decode(std::span<const uint8_t> file, std::string& error)
	{
		int width = 0;
		int height = 0;
		int channels = 0;
		if (!stbi_is_hdr_from_memory(file.data(), static_cast<int>(file.size())))
		{
			error = "the file is no Radiance picture";
			return std::nullopt;
		}
		const std::unique_ptr<float, decltype(&stbi_image_free)> pixels(
			stbi_loadf_from_memory(file.data(), static_cast<int>(file.size()), &width, &height, &channels, 3),
			stbi_image_free);
		if (!pixels)
		{
			error = stbi_failure_reason();
			return std::nullopt;
		}
		if (width != height * 2)
		{
			error =
				std::format("{}x{} is no picture of everything around, which is twice as wide as high", width, height);
			return std::nullopt;
		}
		Panorama picture;
		picture.Width = static_cast<uint32_t>(width);
		picture.Height = static_cast<uint32_t>(height);
		picture.Pixels.resize(static_cast<size_t>(width) * height);
		std::memcpy(picture.Pixels.data(), pixels.get(), picture.Pixels.size() * sizeof(vec3));
		return picture;
	}

	vec3 Panorama::Direction(float x, float y) const
	{
		const float turn = (x / static_cast<float>(Width) - 0.5f) * glm::two_pi<float>();
		const float down = y / static_cast<float>(Height) * glm::pi<float>();
		return { std::sin(turn) * std::sin(down), std::cos(down), -std::cos(turn) * std::sin(down) };
	}

	vec3 Panorama::Sample(const vec3& direction) const
	{
		const float x =
			(std::atan2(direction.x, -direction.z) / glm::two_pi<float>() + 0.5f) * static_cast<float>(Width) - 0.5f;
		const float y =
			std::acos(std::clamp(direction.y, -1.0f, 1.0f)) / glm::pi<float>() * static_cast<float>(Height) - 0.5f;
		const vec2 corner = glm::floor(vec2(x, y));
		const vec2 part = vec2(x, y) - corner;

		const auto at = [&](int column, int row) -> const vec3&
		{
			const uint32_t across = static_cast<uint32_t>(column + static_cast<int>(Width)) % Width;
			const uint32_t down = static_cast<uint32_t>(std::clamp(row, 0, static_cast<int>(Height) - 1));
			return Pixels[static_cast<size_t>(down) * Width + across];
		};
		const int column = static_cast<int>(corner.x);
		const int row = static_cast<int>(corner.y);
		return glm::mix(glm::mix(at(column, row), at(column + 1, row), part.x),
			glm::mix(at(column, row + 1), at(column + 1, row + 1), part.x), part.y);
	}

	// Of one pixel. Rows near the poles cover less of the sphere.
	float Panorama::SolidAngle(uint32_t row) const
	{
		const float step = glm::pi<float>() / static_cast<float>(Height);
		return step * step * std::sin((static_cast<float>(row) + 0.5f) * step);
	}

	// A sun is far too small and bright for the light of a sky, and casts shadows. It is a light of its own from here
	// on, and what stays in the picture is only as bright as it takes to see it. None if nothing there is like one.
	std::optional<PanoramaSun> Panorama::TakeSun()
	{
		constexpr float widest = 0.0086f; // The solid angle of three degrees around.
		constexpr float reach = 0.9848f;  // The cosine of the ten degrees that belong to it.

		float total = 0.0f;
		float most = 0.0f;
		vec3 brightest = vec3(0.0f, 1.0f, 0.0f);
		for (uint32_t y = 0; y < Height; y++)
		{
			float row = 0.0f;
			for (uint32_t x = 0; x < Width; x++)
			{
				const float light = Luminance(Pixels[static_cast<size_t>(y) * Width + x]);
				row += light;
				if (light > most)
				{
					most = light;
					brightest = Direction(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
				}
			}
			total += row * SolidAngle(y);
		}
		const float mean = total / (4.0f * glm::pi<float>());
		const float cap = mean * 8.0f;

		float size = 0.0f;
		vec3 light = vec3(0.0f);
		vec3 middle = vec3(0.0f);
		std::vector<std::pair<size_t, float>> dimmed;
		for (uint32_t y = 0; y < Height; y++)
		{
			const float angle = SolidAngle(y);
			for (uint32_t x = 0; x < Width; x++)
			{
				const size_t at = static_cast<size_t>(y) * Width + x;
				const float bright = Luminance(Pixels[at]);
				if (bright <= cap)
					continue;
				const vec3 direction = Direction(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
				if (glm::dot(direction, brightest) < reach)
					continue;

				const float over = 1.0f - cap / bright;
				size += bright > most * 0.5f ? angle : 0.0f;
				light += Pixels[at] * (over * angle);
				middle += direction * (bright * over * angle);
				dimmed.emplace_back(at, cap / bright);
			}
		}
		if (size > widest || Luminance(light) <= mean * glm::pi<float>() * 0.15f)
			return std::nullopt;

		for (const auto& [at, scale] : dimmed)
			Pixels[at] *= scale;

		// A surface that faces it gets this much, and the renderer leaves the pi to whoever sets a light.
		const vec3 power = light / glm::pi<float>();
		const float intensity = std::max({ power.x, power.y, power.z });
		return PanoramaSun{ glm::normalize(middle), power / intensity, intensity };
	}

	Panorama Panorama::Half() const
	{
		Panorama half;
		half.Width = Width / 2;
		half.Height = Height / 2;
		half.Pixels.resize(static_cast<size_t>(half.Width) * half.Height);
		for (uint32_t y = 0; y < half.Height; y++)
		{
			const vec3* upper = &Pixels[static_cast<size_t>(y) * 2 * Width];
			const vec3* lower = upper + Width;
			for (uint32_t x = 0; x < half.Width; x++)
				half.Pixels[static_cast<size_t>(y) * half.Width + x] =
					(upper[x * 2] + upper[x * 2 + 1] + lower[x * 2] + lower[x * 2 + 1]) * 0.25f;
		}
		return half;
	}

	// Its faces as the renderer's cubes have them, x mirrored, with every mip.
	Ref<Texture> Panorama::Cube(uint32_t largest) const
	{
		const uint32_t side = std::min(std::bit_floor(std::max(Width / 4, 1u)), largest);
		if (Width / 4 >= side * 2)
			return Half().Cube(largest);

		const Ref<Texture> cube = Texture::Create();
		cube->Shape = RHI::TextureKind::Cube;
		cube->Format = RHI::Format::RGBA16F;
		cube->Linear = true;
		cube->Width = cube->Height = side;
		cube->Mips = RHI::FormatInfo::MipCount(side, side);

		std::array<std::vector<uint64_t>, 6> faces;
		const auto fill = [&](size_t face)
		{
			static constexpr vec3 middles[] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 },
				{ 0, 0, -1 } };
			static constexpr vec3 rights[] = { { 0, 0, -1 }, { 0, 0, 1 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 },
				{ -1, 0, 0 } };
			static constexpr vec3 downs[] = { { 0, -1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 0, -1, 0 },
				{ 0, -1, 0 } };

			std::vector<vec3> level(static_cast<size_t>(side) * side);
			for (uint32_t y = 0; y < side; y++)
			{
				for (uint32_t x = 0; x < side; x++)
				{
					const vec2 at = (vec2(x, y) + 0.5f) / static_cast<float>(side) * 2.0f - 1.0f;
					const vec3 way = glm::normalize(middles[face] + rights[face] * at.x + downs[face] * at.y);
					level[static_cast<size_t>(y) * side + x] = Sample({ -way.x, way.y, way.z });
				}
			}
			for (uint32_t size = side; size; size /= 2)
			{
				for (size_t i = 0; i < static_cast<size_t>(size) * size; i++)
					faces[face].push_back(glm::packHalf4x16(vec4(glm::clamp(level[i], 0.0f, 60000.0f), 1.0f)));

				const uint32_t next = size / 2;
				for (uint32_t y = 0; y < next; y++)
				{
					for (uint32_t x = 0; x < next; x++)
					{
						const size_t from = (static_cast<size_t>(y) * size + x) * 2;
						level[static_cast<size_t>(y) * next + x] =
							(level[from] + level[from + 1] + level[from + size] + level[from + size + 1]) * 0.25f;
					}
				}
			}
		};
		{
			std::vector<std::jthread> threads;
			for (size_t face = 0; face < faces.size(); face++)
				threads.emplace_back(fill, face);
		}
		for (const std::vector<uint64_t>& face : faces)
		{
			const auto* bytes = reinterpret_cast<const uint8_t*>(face.data());
			cube->Data.insert(cube->Data.end(), bytes, bytes + face.size() * sizeof(uint64_t));
		}
		return cube;
	}
}
