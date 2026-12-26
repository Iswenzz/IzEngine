#include "Textures.hpp"
#include "Draw2D.hpp"

#include "Engine/Assets/BlockDecoder.hpp"
#include "Engine/Assets/Images.hpp"
#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/IO/VFS.hpp"

namespace IzEngine
{
	static std::unordered_map<std::string, Ref<RHI::Texture>>& Loaded()
	{
		static std::unordered_map<std::string, Ref<RHI::Texture>> loaded;
		return loaded;
	}

	Ref<RHI::Texture> Textures::Upload(RHI::Device& device, const Assets::Texture& picture)
	{
		std::string error;
		if (!picture.Validate(error))
		{
			Log::WriteLine(Channel::Error, "Texture {}: {}", picture.Id, error);
			return nullptr;
		}
		const uint32_t levels = picture.Mips * (picture.Shape == RHI::TextureKind::Cube ? 6 : 1);
		RHI::Format format = picture.Format;
		std::span<const uint8_t> bytes = picture.Data;
		std::vector<uint8_t> unpacked;

		if (format == RHI::Format::BC7 && device.Api == RHI::Api::DX9)
		{
			size_t at = 0;
			for (uint32_t i = 0; i < levels; i++)
			{
				const uint32_t mip = i % picture.Mips;
				const uint32_t width = std::max(1u, picture.Width >> mip);
				const uint32_t height = std::max(1u, picture.Height >> mip);
				const auto size = static_cast<size_t>(RHI::FormatInfo::Size(format, width, height));
				const std::vector<uint8_t> level =
					Assets::BlockDecoder::Decode(format, bytes.subspan(at, size), width, height);

				unpacked.insert(unpacked.end(), level.begin(), level.end());
				at += size;
			}
			format = RHI::Format::RGBA8;
			bytes = unpacked;
		}
		std::vector<RHI::TextureData> data;
		size_t at = 0;

		for (uint32_t i = 0; i < levels; i++)
		{
			const uint32_t mip = i % picture.Mips;
			const uint32_t width = std::max(1u, picture.Width >> mip);
			const uint32_t height = std::max(1u, picture.Height >> mip);
			const auto size = static_cast<uint32_t>(RHI::FormatInfo::Size(format, width, height));

			data.push_back({ bytes.data() + at, RHI::FormatInfo::Pitch(format, width), size });
			at += size;
		}
		return device.CreateTexture({ .Name = picture.Name,
										.Kind = picture.Shape,
										.Format = format,
										.Width = picture.Width,
										.Height = picture.Height,
										.Mips = picture.Mips },
			data);
	}

	Ref<RHI::Texture> Textures::Load(const std::string& path)
	{
		const Ref<RHI::Texture> loaded = Get(path);
		return loaded ? loaded : Load(path, VFS::GetFile(path));
	}

	Ref<RHI::Texture> Textures::Load(const std::string& name, const File& file)
	{
		RHI::Device* device = Draw2D::Device();
		if (!device)
			return nullptr;

		std::string error = "there is no such file";
		const Ref<Assets::Texture> picture = file.IsValid() ? Assets::Images::Decode(file.Data, error) : nullptr;

		if (!picture)
		{
			Log::WriteLine(Channel::Error, "Texture {}: {}", name, error);
			return nullptr;
		}
		picture->Id = picture->Name = name;
		const Ref<RHI::Texture> texture = Upload(*device, *picture);
		if (texture)
			Add(name, texture);
		return texture;
	}

	Ref<RHI::Texture> Textures::Get(const std::string& name)
	{
		const auto it = Loaded().find(name);
		return it != Loaded().end() ? it->second : nullptr;
	}

	void Textures::Add(const std::string& name, const Ref<RHI::Texture>& texture)
	{
		Loaded()[name] = texture;
	}

	void Textures::Remove(const std::string& name)
	{
		Loaded().erase(name);
	}

	void Textures::Clear()
	{
		Loaded().clear();
	}
}
