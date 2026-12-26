#pragma once
#include "Engine/Assets/Library.hpp"
#include "Engine/Renderer/Device/Device.hpp"

namespace IzEngine::Render
{
	struct GpuMesh
	{
		Ref<RHI::Buffer> Vertices;
		Ref<RHI::Buffer> Indices;
	};

	struct ResourceEntry
	{
		std::weak_ptr<Assets::Asset> Source;
		uint32_t Version = 0;
		bool Pending = false;
		Ref<RHI::Texture> Texture;
		GpuMesh Mesh;
		Ref<RHI::Buffer> Bake;
	};

	struct ResourceRequest
	{
		const void* Key = nullptr;
		Ref<Assets::Asset> Source;
		uint32_t Version = 0;
	};

	// DX11 fills them on a thread of its own; DX9 a few each frame.
	class API Resources
	{
	public:
		explicit Resources(RHI::Device& device);
		~Resources();
		Resources(const Resources&) = delete;
		Resources& operator=(const Resources&) = delete;

		RHI::Texture* Find(const Ref<Assets::Texture>& texture);
		const GpuMesh* Find(const Ref<Assets::Mesh>& mesh);
		RHI::Buffer* Find(const Ref<Assets::Bake>& bake);
		RHI::Texture* White() const;
		RHI::Texture* Black() const;
		RHI::Texture* Clouds() const;

		void Pump();
		bool IsIdle() const;
		void Finish();
		void Clear();

	private:
		RHI::Device& Device;
		std::unordered_map<const void*, ResourceEntry> Entries;
		Ref<RHI::Texture> WhiteTexture;
		Ref<RHI::Texture> BlackTexture;
		Ref<RHI::Texture> CloudTexture;

		mutable std::mutex Guard;
		std::condition_variable Wake;
		std::deque<ResourceRequest> Waiting;
		std::vector<std::pair<ResourceRequest, ResourceEntry>> Ready;
		size_t Unfinished = 0;
		bool Stopping = false;
		std::thread Worker;
		uint32_t Sweep = 0;

		ResourceEntry& Look(const Ref<Assets::Asset>& asset);
		ResourceEntry Upload(const ResourceRequest& request) const;
		void Run();
		void Take();
	};
}
