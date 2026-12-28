#include "Package.hpp"

#include "Engine/Assets/AssetFile.hpp"
#include "Engine/Core/IO/Zip.hpp"

namespace IzEngine::World
{
	using nlohmann::json;

	constexpr const char* IndexName = "index.json";
	constexpr size_t ChunkBytes = 16u << 20; // Read as a whole, several at once.

	// Every text that names an asset counts: a pick or the code of a game may mean one.
	static void Note(const Assets::Library& library, const json& values, std::vector<std::string>& found)
	{
		if (values.is_string() && library.Contains(values.get_ref<const std::string&>()))
			found.push_back(values);
		else if (values.is_structured())
		{
			for (const json& value : values)
				Note(library, value, found);
		}
	}

	static std::vector<std::string> NamedBy(const Assets::Library& library, const Assets::Asset& asset)
	{
		std::vector<std::string> found;
		if (const auto* mesh = dynamic_cast<const Assets::Mesh*>(&asset))
		{
			for (const Assets::SubMesh& part : mesh->Parts)
				Note(library, part.Material, found);
		}
		else if (const auto* material = dynamic_cast<const Assets::Material*>(&asset))
		{
			Note(library, Properties::ReadAll(Assets::Material::Describe(), material), found);
			Note(library, material->Frames, found);
			for (const std::string& map : material->LayerMaps)
				Note(library, map, found);
		}
		return found;
	}

	static void Follow(const Assets::Library& library, std::vector<std::string> open, std::set<std::string>& used)
	{
		while (!open.empty())
		{
			const std::string id = std::move(open.back());
			open.pop_back();
			if (!used.insert(id).second)
				continue;
			if (const Ref<Assets::Asset> asset = library.FindAny(id))
				open.append_range(NamedBy(library, *asset));
		}
	}

	std::set<std::string> Package::Used(const Scene& scene)
	{
		std::vector<std::string> named;
		scene.Each(
			[&](const Entity& entity)
			{
				for (const ComponentPtr& component : entity.Components())
				{
					if (const auto* unknown = dynamic_cast<const UnknownComponent*>(component.get()))
						Note(scene.Library, unknown->Values, named);
					else if (const ComponentType* type = ComponentTypes::Find(component->Type()))
						Note(scene.Library, Properties::ReadAll(type->Properties, component->Object()), named);
				}
			});
		std::set<std::string> used;
		Follow(scene.Library, std::move(named), used);
		return used;
	}

	void Package::Write(const std::filesystem::path& path, const PackageDesc& desc, JobContext& job)
	{
		std::vector<File> files;
		json index = { { "Version", Assets::AssetFile::Version }, { "Info", desc.Info }, { "Scenes", json::object() },
			{ "Chunks", json::array() } };
		std::set<std::string> written;
		std::vector<uint8_t> chunk;
		json parts = json::array();

		const auto close = [&]
		{
			if (parts.empty())
				return;
			const std::string name = std::format("assets/{}", index["Chunks"].size());
			index["Chunks"].push_back({ { "File", name }, { "Assets", std::exchange(parts, json::array()) } });
			files.push_back({ name, std::exchange(chunk, {}) });
		};
		float done = 0.0f;
		for (const auto& [name, scene] : desc.Scenes)
		{
			job.Progress(done++ / static_cast<float>(desc.Scenes.size()) * 0.4f, std::format("Packing {}", name));
			std::set<std::string> used = Used(*scene);
			for (const std::string& kind : desc.Kinds)
				Follow(scene->Library, scene->Library.Ids(kind), used);

			for (const std::string& id : used)
			{
				if (!written.insert(id).second)
					continue;
				if (job.IsCancelled())
					throw JobCancelled();

				const std::vector<uint8_t> bytes = Assets::AssetFile::Write(*scene->Library.FindAny(id));
				parts.push_back({ id, chunk.size(), bytes.size() });
				chunk.insert(chunk.end(), bytes.begin(), bytes.end());
				if (chunk.size() >= ChunkBytes)
					close();
			}
			close();

			// All that its sources and edits did is in the assets.
			const Scope<Scene> bare = scene->Copy();
			bare->Sources.clear();
			bare->MaterialEdits.clear();
			const std::string text = SceneFile::Save(*bare);
			const std::string file = std::format("scenes/{}", index["Scenes"].size());
			files.push_back({ file, { text.begin(), text.end() } });
			index["Scenes"][name] = { { "File", file }, { "Assets", used } };
		}
		const std::string text = index.dump();
		files.push_back({ IndexName, { text.begin(), text.end() } });

		job.Progress(0.4f, "Writing");
		const std::filesystem::path pending = std::filesystem::path(path).concat(".saving");
		if (!Zip::Write(pending, files))
			throw std::runtime_error(std::format("could not write {}", pending.string()));
		std::filesystem::rename(pending, path);
	}

	Package::Package(const std::filesystem::path& path) : Path(path)
	{
		const File read = Zip::Read(path, IndexName);
		Index = json::parse(read.Data, nullptr, false);
		if (!Index.is_object() || !Index.contains("Scenes"))
			throw std::runtime_error(std::format("{} is no package", path.string()));
		if (Index.value("Version", 0u) != Assets::AssetFile::Version)
			throw std::runtime_error(std::format("{} was made by another version of the engine", path.string()));
	}

	const json& Package::Info() const
	{
		return Index["Info"];
	}

	std::vector<std::string> Package::Names() const
	{
		std::vector<std::string> names;
		for (const auto& [name, scene] : Index["Scenes"].items())
			names.push_back(name);
		return names;
	}

	Ref<Scene> Package::Read(const std::string& name, JobContext& job) const
	{
		const auto found = Index["Scenes"].find(name);
		if (found == Index["Scenes"].end())
			throw std::runtime_error(std::format("the package has no scene {}", name));

		const File file = Zip::Read(Path, (*found)["File"].get<std::string>());
		const Ref<Scene> scene = CreateRef<Scene>();
		std::string error;
		std::vector<std::string> problems;
		if (!SceneFile::Load(*scene, { file.Data.begin(), file.Data.end() }, error, problems))
			throw std::runtime_error(error);

		const std::set<std::string> wanted = (*found)["Assets"].get<std::set<std::string>>();
		std::vector<const json*> chunks;
		for (const json& chunk : Index["Chunks"])
		{
			if (std::ranges::any_of(chunk["Assets"],
					[&](const json& part) { return wanted.contains(part[0].get_ref<const std::string&>()); }))
				chunks.push_back(&chunk);
		}
		std::atomic<size_t> next = 0;
		std::atomic<size_t> done = 0;
		std::mutex guard;
		std::string fault;
		const auto work = [&]
		{
			for (size_t at = next++; at < chunks.size() && !job.IsCancelled(); at = next++)
			{
				std::string wrong;
				const json& chunk = *chunks[at];
				const File data = Zip::Read(Path, chunk["File"].get<std::string>());
				for (const json& part : chunk["Assets"])
				{
					if (!wanted.contains(part[0].get_ref<const std::string&>()))
						continue;

					const size_t from = part[1];
					const size_t size = part[2];
					const Ref<Assets::Asset> asset = from <= data.Data.size() && size <= data.Data.size() - from
						? Assets::AssetFile::Read(std::span(data.Data).subspan(from, size), wrong)
						: nullptr;
					if (asset)
						scene->Library.Add(asset);
					else
						wrong =
							std::format("{}: {}", part[0].get<std::string>(), wrong.empty() ? "it is cut off" : wrong);
				}
				const std::scoped_lock lock(guard);
				if (!wrong.empty())
					fault = wrong;
				job.Progress(static_cast<float>(++done) / static_cast<float>(chunks.size()), "Loading");
			}
		};
		{
			std::vector<std::jthread> helpers;
			const size_t many = std::min<size_t>(chunks.size(), std::max(std::thread::hardware_concurrency() / 2, 1u));
			for (size_t i = 1; i < many; i++)
				helpers.emplace_back(work);
			work();
		}
		if (job.IsCancelled())
			throw JobCancelled();
		if (!fault.empty())
			throw std::runtime_error(std::format("the package is damaged: {}", fault));
		return scene;
	}
}
