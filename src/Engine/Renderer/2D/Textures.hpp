#pragma once
#include "Engine/Assets/Asset.hpp"
#include "Engine/Core/IO/File.hpp"
#include "Engine/Renderer/Device/Device.hpp"

namespace IzEngine
{
	class API Textures
	{
	public:
		static Ref<RHI::Texture> Upload(RHI::Device& device, const Assets::Texture& picture);

		static Ref<RHI::Texture> Load(const std::string& path);
		static Ref<RHI::Texture> Load(const std::string& name, const File& file);
		static Ref<RHI::Texture> Get(const std::string& name);
		static void Add(const std::string& name, const Ref<RHI::Texture>& texture);
		static void Remove(const std::string& name);
		static void Clear();
	};
}
