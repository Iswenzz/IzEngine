#include "Resources.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Renderer/Drawing/Textures.hpp"

namespace IzEngine::Render
{
	constexpr uint64_t FrameBudget = uint64_t(16) << 20;

	static std::vector<uint8_t> CloudNoise(uint32_t size)
	{
		std::vector<float> sum(static_cast<size_t>(size) * size, 0.0f);
		uint32_t seed = 1337;

		// The C library's own generator, spelled out so the pattern never depends on it.
		const auto next = [&]
		{
			seed = seed * 214013u + 2531011u;
			return static_cast<float>((seed >> 16) & 0x7FFF) / 32767.0f;
		};
		float amplitude = 0.5f;
		float total = 0.0f;

		for (uint32_t octave = 0, period = 8; octave < 5; octave++, period *= 2, amplitude *= 0.5f)
		{
			std::vector<float> lattice(static_cast<size_t>(period) * period);
			for (float& value : lattice)
				value = next();

			for (uint32_t y = 0; y < size; y++)
			{
				const float fy = static_cast<float>(y) / static_cast<float>(size) * static_cast<float>(period);
				const auto y0 = static_cast<uint32_t>(fy);
				float ty = fy - static_cast<float>(y0);

				ty = ty * ty * (3.0f - 2.0f * ty);
				const float* upper = &lattice[static_cast<size_t>(y0) * period];
				const float* lower = &lattice[static_cast<size_t>((y0 + 1) % period) * period];

				for (uint32_t x = 0; x < size; x++)
				{
					const float fx = static_cast<float>(x) / static_cast<float>(size) * static_cast<float>(period);
					const auto x0 = static_cast<uint32_t>(fx);
					const uint32_t x1 = (x0 + 1) % period;
					float tx = fx - static_cast<float>(x0);

					tx = tx * tx * (3.0f - 2.0f * tx);
					const float top = upper[x0] + (upper[x1] - upper[x0]) * tx;
					const float bottom = lower[x0] + (lower[x1] - lower[x0]) * tx;
					sum[static_cast<size_t>(y) * size + x] += (top + (bottom - top) * ty) * amplitude;
				}
			}
			total += amplitude;
		}
		std::vector<uint8_t> bytes(sum.size());
		for (size_t i = 0; i < sum.size(); i++)
			bytes[i] = static_cast<uint8_t>(std::clamp(sum[i] / total * 255.0f, 0.0f, 255.0f));
		return bytes;
	}

	static Ref<RHI::Texture> Solid(RHI::Device& device, const char* name, uint32_t color)
	{
		const RHI::TextureData data = { &color, 4, 4 };
		return device.CreateTexture({ .Name = name }, { &data, 1 });
	}

	Resources::Resources(RHI::Device& device) : Device(device)
	{
		WhiteTexture = Solid(device, "White", 0xFFFFFFFF);
		BlackTexture = Solid(device, "Black", 0xFF000000);

		constexpr uint32_t size = 512;
		std::vector<std::vector<uint8_t>> mips = { CloudNoise(size) };

		for (uint32_t width = size / 2; width; width /= 2)
		{
			const std::vector<uint8_t>& above = mips.back();
			std::vector<uint8_t> mip(static_cast<size_t>(width) * width);

			for (uint32_t y = 0; y < width; y++)
			{
				for (uint32_t x = 0; x < width; x++)
				{
					const size_t at = (static_cast<size_t>(y) * 2 * width + x) * 2;
					mip[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>(
						(above[at] + above[at + 1] + above[at + width * 2] + above[at + width * 2 + 1] + 2) / 4);
				}
			}
			mips.push_back(std::move(mip));
		}
		std::vector<RHI::TextureData> data;
		for (size_t i = 0; i < mips.size(); i++)
			data.push_back({ mips[i].data(), size >> i, static_cast<uint32_t>(mips[i].size()) });

		CloudTexture = device.CreateTexture({ .Name = "Clouds",
												.Format = RHI::Format::R8,
												.Width = size,
												.Height = size,
												.Mips = static_cast<uint32_t>(mips.size()) },
			data);

		if (device.Api == RHI::Api::DX11)
			Worker = std::thread([this] { Run(); });
	}

	Resources::~Resources()
	{
		{
			const std::scoped_lock lock(Guard);
			Stopping = true;
		}
		Wake.notify_all();
		if (Worker.joinable())
			Worker.join();
	}

	RHI::Texture* Resources::White() const
	{
		return WhiteTexture.get();
	}

	RHI::Texture* Resources::Black() const
	{
		return BlackTexture.get();
	}

	RHI::Texture* Resources::Clouds() const
	{
		return CloudTexture.get();
	}

	ResourceEntry& Resources::Look(const Ref<Assets::Asset>& asset)
	{
		ResourceEntry& entry = Entries[asset.get()];

		// The address may have belonged to another asset before; that one's copy is of no use.
		if (entry.Source.expired())
			entry = {};
		if ((entry.Version != asset->Version || entry.Source.expired()) && !entry.Pending)
		{
			entry.Source = asset;
			entry.Pending = true;

			{
				const std::scoped_lock lock(Guard);
				Waiting.push_back({ asset.get(), asset, asset->Version });
				Unfinished++;
			}
			Wake.notify_one();
		}
		return entry;
	}

	// Null while it is still on its way, and also for a texture that does not exist.
	RHI::Texture* Resources::Find(const Ref<Assets::Texture>& texture)
	{
		return texture ? Look(texture).Texture.get() : nullptr;
	}

	const GpuMesh* Resources::Find(const Ref<Assets::Mesh>& mesh)
	{
		if (!mesh)
			return nullptr;

		const ResourceEntry& entry = Look(mesh);
		return entry.Mesh.Vertices ? &entry.Mesh : nullptr;
	}

	RHI::Buffer* Resources::Find(const Ref<Assets::Bake>& bake)
	{
		return bake ? Look(bake).Bake.get() : nullptr;
	}

	ResourceEntry Resources::Upload(const ResourceRequest& request) const
	{
		ResourceEntry out;
		out.Source = request.Source;
		out.Version = request.Version;

		if (const auto* mesh = dynamic_cast<const Assets::Mesh*>(request.Source.get()))
		{
			if (mesh->Vertices.empty() || mesh->Indices.empty())
				return out;

			out.Mesh.Vertices =
				Device.CreateBuffer({ .Name = mesh->Name,
										.Kind = RHI::BufferKind::Vertex,
										.Size = static_cast<uint32_t>(mesh->Vertices.size() * sizeof(Assets::Vertex)),
										.Stride = sizeof(Assets::Vertex) },
					mesh->Vertices.data());
			out.Mesh.Indices = Device.CreateBuffer({ .Name = mesh->Name,
													   .Kind = RHI::BufferKind::Index,
													   .Size = static_cast<uint32_t>(mesh->Indices.size() * 4),
													   .Stride = 4 },
				mesh->Indices.data());

			if (!out.Mesh.Indices)
				out.Mesh = {};
		}
		else if (const auto* bake = dynamic_cast<const Assets::Bake*>(request.Source.get()))
		{
			if (!bake->Colors.empty())
				out.Bake = Device.CreateBuffer({ .Name = bake->Name,
												   .Kind = RHI::BufferKind::Vertex,
												   .Size = static_cast<uint32_t>(bake->Colors.size() * 4),
												   .Stride = 4 },
					bake->Colors.data());
		}
		else if (const auto* texture = dynamic_cast<const Assets::Texture*>(request.Source.get()))
		{
			out.Texture = Textures::Upload(Device, *texture);
		}
		return out;
	}

	void Resources::Run()
	{
		for (;;)
		{
			ResourceRequest request;
			{
				std::unique_lock lock(Guard);
				Wake.wait(lock, [this] { return Stopping || !Waiting.empty(); });
				if (Stopping)
					return;

				request = std::move(Waiting.front());
				Waiting.pop_front();
			}
			ResourceEntry entry = Upload(request);
			const std::scoped_lock lock(Guard);
			Ready.emplace_back(std::move(request), std::move(entry));
		}
	}

	void Resources::Take()
	{
		std::vector<std::pair<ResourceRequest, ResourceEntry>> ready;
		{
			const std::scoped_lock lock(Guard);
			ready.swap(Ready);
			Unfinished -= ready.size();
		}
		for (auto& [request, entry] : ready)
		{
			const auto it = Entries.find(request.Key);
			if (it != Entries.end() && it->second.Source.lock() == request.Source)
				it->second = std::move(entry);
		}
	}

	void Resources::Pump()
	{
		if (!Worker.joinable())
		{
			uint64_t spent = 0;
			while (!Waiting.empty() && spent < FrameBudget)
			{
				ResourceRequest request = std::move(Waiting.front());
				Waiting.pop_front();
				spent += request.Source->Bytes() + 4096;

				ResourceEntry entry = Upload(request);
				Ready.emplace_back(std::move(request), std::move(entry));
			}
		}
		Take();
		if (++Sweep % 64 == 0)
			std::erase_if(Entries, [](const auto& entry) { return entry.second.Source.expired(); });
	}

	bool Resources::IsIdle() const
	{
		const std::scoped_lock lock(Guard);
		return Unfinished == 0;
	}

	void Resources::Finish()
	{
		while (!IsIdle())
		{
			Pump();
			if (Worker.joinable())
				std::this_thread::sleep_for(std::chrono::microseconds(200));
		}
	}

	void Resources::Clear()
	{
		Finish();
		Entries.clear();
	}
}
