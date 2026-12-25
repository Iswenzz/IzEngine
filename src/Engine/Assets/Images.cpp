#include "Images.hpp"
#include "DDS.hpp"

namespace IzEngine::Assets
{
	// False for a PNG or JPEG that was cut off. Windows fills in what is missing and calls that a picture.
	static bool ReachesItsEnd(std::span<const uint8_t> file)
	{
		constexpr uint8_t PNG[] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
		constexpr uint8_t JPEG[] = { 0xFF, 0xD8, 0xFF };
		constexpr uint8_t EndOfJPEG[] = { 0xFF, 0xD9 };

		if (std::ranges::starts_with(file, JPEG))
			return !std::ranges::find_end(file, EndOfJPEG).empty();
		if (!std::ranges::starts_with(file, PNG))
			return true;

		// A chunk is its length, its name, its bytes and a checksum.
		constexpr size_t Around = 12;
		for (size_t at = std::size(PNG); at + Around <= file.size();)
		{
			const uint8_t* chunk = file.data() + at;
			const uint32_t size = chunk[0] << 24 | chunk[1] << 16 | chunk[2] << 8 | chunk[3];

			if (size > file.size() - at - Around)
				return false;
			if (!std::memcmp(chunk + 4, "IEND", 4))
				return true;

			at += Around + size;
		}
		return false;
	}

	Ref<Texture> Images::Decode(std::span<const uint8_t> file, std::string& error)
	{
		if (DDS::Is(file))
		{
			const Ref<Texture> texture = Texture::Create();
			if (!DDS::Decode(file, *texture, error))
				return nullptr;
			if (texture->Mips == 1)
				MakeMips(*texture);
			return texture;
		}
		if (!ReachesItsEnd(file))
		{
			error = "the picture is cut off";
			return nullptr;
		}
		const Ref<Texture> texture = Texture::Create();
		if (!Unpack(file, *texture, error))
			return nullptr;

		for (size_t i = 3; i < texture->Data.size() && !texture->HasAlpha; i += 4)
			texture->HasAlpha = texture->Data[i] != 255;

		MakeMips(*texture);
		return texture;
	}

	Ref<Texture> Images::Load(const std::filesystem::path& path, std::string& error)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file)
		{
			error = std::format("could not open {}", path.string());
			return nullptr;
		}
		const std::vector<uint8_t> bytes{ std::istreambuf_iterator<char>(file), {} };
		const Ref<Texture> texture = Decode(bytes, error);

		if (texture)
			texture->Source = path.string();
		return texture;
	}

	void Images::MakeMips(Texture& texture)
	{
		if (texture.Format != RHI::Format::RGBA8 || texture.Shape != RHI::TextureKind::Flat)
			return;

		uint32_t width = texture.Width;
		uint32_t height = texture.Height;

		texture.Data.resize(static_cast<size_t>(width) * height * 4);
		texture.Mips = 1;

		size_t from = 0;
		while (width > 1 || height > 1)
		{
			const uint32_t w = std::max(width / 2, 1u);
			const uint32_t h = std::max(height / 2, 1u);
			const size_t to = texture.Data.size();

			texture.Data.resize(to + static_cast<size_t>(w) * h * 4);
			const uint8_t* source = texture.Data.data() + from;
			uint8_t* target = texture.Data.data() + to;

			for (uint32_t y = 0; y < h; y++)
			{
				const uint32_t y1 = std::min(y * 2 + 1, height - 1);
				for (uint32_t x = 0; x < w; x++)
				{
					const uint32_t x1 = std::min(x * 2 + 1, width - 1);
					for (uint32_t c = 0; c < 4; c++)
					{
						const auto at = [&](uint32_t px, uint32_t py)
						{ return static_cast<uint32_t>(source[(static_cast<size_t>(py) * width + px) * 4 + c]); };
						*target++ = static_cast<uint8_t>(
							(at(x * 2, y * 2) + at(x1, y * 2) + at(x * 2, y1) + at(x1, y1) + 2) / 4);
					}
				}
			}
			from = to;
			width = w;
			height = h;
			texture.Mips++;
		}
	}

	bool Images::SavePng(const std::filesystem::path& path, std::span<const uint8_t> rgba, uint32_t width,
		uint32_t height, std::string& error)
	{
		const std::vector<uint8_t> bytes = EncodePng(rgba, width, height, error);
		if (bytes.empty())
			return false;

		std::error_code code;
		std::filesystem::create_directories(path.parent_path(), code);
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
		if (!file.flush())
			error = std::format("could not write {}", path.string());
		return static_cast<bool>(file);
	}
}
