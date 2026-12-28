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

	SourceReader::SourceReader(const World::Scene& scene)
	{
		for (const World::SceneSource& source : scene.Sources)
		{
			Importer* importer = nullptr;
			for (const Registered<Importer>& entry : Registry::All<Importer>())
			{
				if (importer || entry.Item->Name != source.Importer)
					continue;
				importer = entry.Item;
				Plugins.insert(entry.Plugin);
			}
			if (importer)
				Imports.emplace_back(importer, ImportRequest{ source.Path, source.Options, source.Id });
			else
				Missing.push_back(std::format("{} needs the importer {}, which no loaded plugin brings", source.Path,
					source.Importer));
		}
	}

	void SourceReader::Read(JobContext& job)
	{
		for (const auto& [importer, request] : Imports)
		{
			World::Scene part;
			try
			{
				importer->Import(request, part, job);
			}
			catch (const std::exception& e)
			{
				if (job.IsCancelled())
					throw;

				Missing.push_back(std::format("{}: {}", request.Path, e.what()));
			}
			Assets.Library.Merge(std::move(part.Library));
		}
	}

	void SourceReader::Give(World::Scene& scene)
	{
		scene.Library.Merge(std::move(Assets.Library));
	}

	std::string Exporter::Refusal(const World::Scene&) const
	{
		return {};
	}

	std::vector<Parameter> Exporter::Options() const
	{
		return {};
	}

	bool AssetType::Thumbnail(const Assets::Asset&, uint32_t, std::vector<uint8_t>&)
	{
		return false;
	}
}
