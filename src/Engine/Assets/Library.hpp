#pragma once
#include "Asset.hpp"

namespace IzEngine::Assets
{
	// Read from any thread, changed from the main one.
	class API Library
	{
	public:
		void Add(const Ref<Asset>& asset);
		void Remove(const std::string& id);
		void Clear();
		void Merge(Library&& other);
		void Share(const Library& other);
		bool Contains(const std::string& id) const;
		size_t Count() const;
		uint64_t Bytes() const;
		uint32_t Version() const;
		std::vector<std::string> Ids(const std::string& kind = {}) const;

		Ref<Asset> FindAny(const std::string& id) const;
		Ref<Texture> FindTexture(const std::string& id) const;
		Ref<Material> FindMaterial(const std::string& id) const;
		Ref<Mesh> FindMesh(const std::string& id) const;
		Ref<Sound> FindSound(const std::string& id) const;
		Ref<Bake> FindBake(const std::string& id) const;
		Ref<Attachment> FindAttachment(const std::string& id) const;

	private:
		void Put(const Ref<Asset>& asset);

		mutable std::mutex Guard;
		std::unordered_map<std::string, Ref<Asset>> Entries;
		uint32_t Changes = 1;
	};
}
