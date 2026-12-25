#include "Scene.hpp"
#include "Registry.hpp"

namespace IzEngine
{
	Importer* Importer::For(const std::filesystem::path& file)
	{
		std::string extension = file.extension().string();
		std::ranges::transform(extension, extension.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		for (const Registered<Importer>& entry : Registry::All<Importer>())
		{
			if (!extension.empty() && std::ranges::contains(entry.Item->Extensions, extension))
				return entry.Item;
		}
		return nullptr;
	}

	std::string Exporter::Refusal(const World::Scene&) const
	{
		return {};
	}

	bool AssetType::Thumbnail(const Assets::Asset&, uint32_t, std::vector<uint8_t>&)
	{
		return false;
	}
}
