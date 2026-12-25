// NVIDIA's FLIP (github.com/NVlabs/flip, BSD 3-Clause).
#include "FLIP.h"

#include "Engine/Assets/Images.hpp"

using namespace IzEngine;

static const char* Usage =
	"flip <reference> <test> [heat.png] [--ldr]   mean, largest, 95th percentile and the share over 0.1\n"
	"flip --png <in> <out.png> [exposure]        a look at a linear .pfm\n"
	"flip --shrink <times> <in> <out.pfm>        averages squares of that many pixels\n"
	"flip --stats <in> [x y width height]        mean, smallest and largest value of an area\n";

// Linear red, green and blue, from the top.
struct Picture
{
	int Width = 0;
	int Height = 0;
	bool HighRange = false;
	std::vector<float> Values;

	size_t Row() const
	{
		return static_cast<size_t>(Width) * 3;
	}
};

static void Need(bool good, const std::string& what)
{
	if (!good)
		throw std::runtime_error(what);
}

static float ToLinear(float value)
{
	return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
}

static float ToSrgb(float value)
{
	value = std::clamp(value, 0.0f, 1.0f);
	return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
}

static Picture LoadPfm(const std::string& path)
{
	Picture picture;
	std::ifstream file(path, std::ios::binary);
	std::string kind;
	float scale = 0.0f;

	file >> kind >> picture.Width >> picture.Height >> scale;
	Need(file && kind == "PF" && scale < 0.0f && picture.Width > 0 && picture.Height > 0 && picture.Width <= 16384
			&& picture.Height <= 16384,
		"not a colour .pfm: " + path);
	file.get();
	picture.HighRange = true;
	picture.Values.resize(picture.Row() * static_cast<size_t>(picture.Height));

	for (int y = picture.Height; y-- > 0;)
	{
		file.read(reinterpret_cast<char*>(picture.Values.data() + picture.Row() * static_cast<size_t>(y)),
			static_cast<std::streamsize>(picture.Row() * sizeof(float)));
	}
	Need(static_cast<bool>(file), "the file is too short: " + path);
	Need(std::ranges::all_of(picture.Values, [](float value) { return std::isfinite(value); }),
		"not a number in " + path);
	return picture;
}

static void SavePfm(const std::string& path, const Picture& picture)
{
	std::ofstream file(path, std::ios::binary);
	file << "PF\n" << picture.Width << " " << picture.Height << "\n-1.0\n";
	for (int y = picture.Height; y-- > 0;)
	{
		file.write(reinterpret_cast<const char*>(picture.Values.data() + picture.Row() * static_cast<size_t>(y)),
			static_cast<std::streamsize>(picture.Row() * sizeof(float)));
	}
	Need(static_cast<bool>(file.flush()), "cannot write " + path);
}

static Picture Load(const std::string& path)
{
	if (path.ends_with(".pfm"))
		return LoadPfm(path);

	std::string error;
	const Ref<Assets::Texture> texture = Assets::Images::Load(path, error);

	Need(texture != nullptr, path + ": " + error);
	Picture picture = { static_cast<int>(texture->Width), static_cast<int>(texture->Height) };
	picture.Values.resize(picture.Row() * static_cast<size_t>(picture.Height));
	for (size_t i = 0; i < picture.Values.size(); i++)
		picture.Values[i] = ToLinear(static_cast<float>(texture->Data[i / 3 * 4 + i % 3]) / 255.0f);
	return picture;
}

static void SavePng(const std::string& path, const Picture& picture)
{
	std::vector<uint8_t> pixels(picture.Values.size() / 3 * 4, 255);
	for (size_t i = 0; i < picture.Values.size(); i++)
		pixels[i / 3 * 4 + i % 3] = static_cast<uint8_t>(picture.Values[i] * 255.0f + 0.5f);

	std::string error;
	Need(Assets::Images::SavePng(path, pixels, static_cast<uint32_t>(picture.Width),
			 static_cast<uint32_t>(picture.Height), error),
		error);
}

static void Convert(const std::string& in, const std::string& out, float exposure)
{
	Picture picture = Load(in);
	for (float& value : picture.Values)
		value = ToSrgb(value * exposure);
	SavePng(out, picture);
}

static void Shrink(int times, const std::string& in, const std::string& out)
{
	const Picture picture = Load(in);
	Need(times > 0 && picture.Width % times == 0 && picture.Height % times == 0, "the size does not divide by that");
	Picture shrunk = { picture.Width / times, picture.Height / times, true };
	shrunk.Values.resize(shrunk.Row() * static_cast<size_t>(shrunk.Height));
	for (int y = 0; y < picture.Height; y++)
	{
		for (int x = 0; x < picture.Width; x++)
		{
			for (int c = 0; c < 3; c++)
			{
				shrunk.Values[static_cast<size_t>(y / times) * shrunk.Row() + static_cast<size_t>(x / times * 3 + c)] +=
					picture.Values[static_cast<size_t>(y) * picture.Row() + static_cast<size_t>(x * 3 + c)]
					/ static_cast<float>(times * times);
			}
		}
	}
	SavePfm(out, shrunk);
}

static void Stats(const std::string& in, std::span<const std::string> area)
{
	const Picture picture = Load(in);
	int x = 0;
	int y = 0;
	int width = picture.Width;
	int height = picture.Height;

	if (area.size() == 4)
	{
		x = std::stoi(area[0]);
		y = std::stoi(area[1]);
		width = std::stoi(area[2]);
		height = std::stoi(area[3]);
	}
	Need(x >= 0 && y >= 0 && width > 0 && height > 0 && x + width <= picture.Width && y + height <= picture.Height,
		"the area is outside the picture");
	double sums[3] = {};
	float low = FLT_MAX;
	float high = -FLT_MAX;

	for (int row = y; row < y + height; row++)
	{
		for (int i = x * 3; i < (x + width) * 3; i++)
		{
			const float value = picture.Values[static_cast<size_t>(row) * picture.Row() + static_cast<size_t>(i)];
			sums[i % 3] += value;
			low = std::min(low, value);
			high = std::max(high, value);
		}
	}
	const double count = static_cast<double>(width) * height;
	std::printf("%.6f %.6f %.6f min %.6f max %.6f\n", sums[0] / count, sums[1] / count, sums[2] / count, low, high);
}

static void Compare(const std::string& reference, const std::string& test, const std::string& heat, bool lowRange)
{
	Picture a = Load(reference);
	Picture b = Load(test);

	Need(a.Width == b.Width && a.Height == b.Height, "the pictures have different sizes");

	// FLIP takes its exposures from the reference, and a black one has none.
	const bool lit = std::ranges::any_of(a.Values, [](float value) { return value > 0.0f; });
	const bool highRange = a.HighRange && b.HighRange && !lowRange && lit;

	for (std::vector<float>* values : { &a.Values, &b.Values })
	{
		for (float& value : *values)
			value = highRange ? value : std::clamp(value, 0.0f, 1.0f);
	}
	FLIP::Parameters parameters;
	float mean = 0.0f;
	float* map = nullptr;

	FLIP::evaluate(a.Values.data(), b.Values.data(), a.Width, a.Height, highRange, parameters, false, true, mean, &map);
	const std::span<const float> errors(map, static_cast<size_t>(a.Width) * static_cast<size_t>(a.Height));
	std::vector<float> sorted(errors.begin(), errors.end());

	std::ranges::sort(sorted);
	const auto over = static_cast<double>(sorted.end() - std::ranges::upper_bound(sorted, 0.1f));
	std::printf("%.6f max %.4f p95 %.4f over0.1 %.2f%%\n", mean, sorted.back(), sorted[sorted.size() * 95 / 100],
		100.0 * over / static_cast<double>(sorted.size()));
	if (heat.empty())
		return;

	Picture colors = { a.Width, a.Height };
	for (const float error : errors)
	{
		const FLIP::color3 color = FLIP::MapMagma[static_cast<int>(std::clamp(error, 0.0f, 1.0f) * 255.0f + 0.5f)];
		colors.Values.insert(colors.Values.end(), { color.x, color.y, color.z });
	}
	SavePng(heat, colors);
}

int main(int argc, char** argv)
{
	try
	{
		std::vector<std::string> arguments(argv + 1, argv + argc);
		const bool lowRange = std::erase(arguments, "--ldr") > 0;
		const std::string what = arguments.empty() ? "" : arguments[0];
		const size_t count = arguments.size();

		if (what == "--png" && (count == 3 || count == 4))
			Convert(arguments[1], arguments[2], count == 4 ? std::stof(arguments[3]) : 1.0f);
		else if (what == "--shrink" && count == 4)
			Shrink(std::stoi(arguments[1]), arguments[2], arguments[3]);
		else if (what == "--stats" && (count == 2 || count == 6))
			Stats(arguments[1], std::span(arguments).subspan(2));
		else if (!what.starts_with("--") && (count == 2 || count == 3))
			Compare(arguments[0], arguments[1], count == 3 ? arguments[2] : "", lowRange);
		else
		{
			std::fputs(Usage, stderr);
			return 1;
		}
		return 0;
	}
	catch (const std::exception& failure)
	{
		std::fprintf(stderr, "flip: %s\n", failure.what());
		return 2;
	}
}
