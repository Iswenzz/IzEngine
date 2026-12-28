#include "Library.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::Assets
{
	void Library::Put(const Ref<Asset>& asset)
	{
		Ref<Asset>& entry = Entries[asset->Id];
		if (entry && entry->Kind() != asset->Kind())
			Log::WriteLine(IzEngine::Channel::Error, "{} \"{}\" was left out: a {} already has that name",
				asset->Kind(), asset->Id, entry->Kind());
		else
			entry = asset;
	}

	void Library::Add(const Ref<Asset>& asset)
	{
		if (!asset || asset->Id.empty())
			return;

		const std::scoped_lock lock(Guard);
		Put(asset);
		Changes++;
	}

	void Library::Remove(const std::string& id)
	{
		const std::scoped_lock lock(Guard);
		if (Entries.erase(id))
			Changes++;
	}

	void Library::Clear()
	{
		const std::scoped_lock lock(Guard);
		Entries.clear();
		Changes++;
	}

	void Library::Merge(Library&& other)
	{
		const std::scoped_lock lock(Guard, other.Guard);
		if (Entries.empty())
			Entries.swap(other.Entries);
		else
		{
			for (const auto& [id, asset] : other.Entries)
				Put(asset);
			other.Entries.clear();
		}
		Changes++;
	}

	// The same assets, not copies of them.
	void Library::Share(const Library& other)
	{
		const std::scoped_lock lock(Guard, other.Guard);
		Entries = other.Entries;
		Changes++;
	}

	bool Library::Contains(const std::string& id) const
	{
		const std::scoped_lock lock(Guard);
		return Entries.contains(id);
	}

	size_t Library::Count() const
	{
		const std::scoped_lock lock(Guard);
		return Entries.size();
	}

	uint64_t Library::Bytes() const
	{
		const std::scoped_lock lock(Guard);
		uint64_t bytes = 0;

		for (const auto& [id, asset] : Entries)
			bytes += asset->Bytes();
		return bytes;
	}

	uint32_t Library::Version() const
	{
		const std::scoped_lock lock(Guard);
		return Changes;
	}

	std::vector<std::string> Library::Ids(const std::string& kind) const
	{
		const std::scoped_lock lock(Guard);
		std::vector<std::string> ids;

		for (const auto& [id, asset] : Entries)
		{
			if (kind.empty() || asset->Kind() == kind)
				ids.push_back(id);
		}
		std::ranges::sort(ids);
		return ids;
	}

	Ref<Asset> Library::FindAny(const std::string& id) const
	{
		const std::scoped_lock lock(Guard);
		const auto it = Entries.find(id);
		return it != Entries.end() ? it->second : nullptr;
	}

	Ref<Texture> Library::FindTexture(const std::string& id) const
	{
		return std::dynamic_pointer_cast<Texture>(FindAny(id));
	}

	Ref<Material> Library::FindMaterial(const std::string& id) const
	{
		return std::dynamic_pointer_cast<Material>(FindAny(id));
	}

	Ref<Mesh> Library::FindMesh(const std::string& id) const
	{
		return std::dynamic_pointer_cast<Mesh>(FindAny(id));
	}

	Ref<Sound> Library::FindSound(const std::string& id) const
	{
		return std::dynamic_pointer_cast<Sound>(FindAny(id));
	}

	Ref<Bake> Library::FindBake(const std::string& id) const
	{
		return std::dynamic_pointer_cast<Bake>(FindAny(id));
	}

	Ref<Attachment> Library::FindAttachment(const std::string& id) const
	{
		return std::dynamic_pointer_cast<Attachment>(FindAny(id));
	}
}
