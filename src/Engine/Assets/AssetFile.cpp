#include "AssetFile.hpp"

namespace IzEngine::Assets
{
	class Writer
	{
	public:
		std::vector<uint8_t> Out;

		void Raw(const void* data, size_t size)
		{
			const auto* bytes = static_cast<const uint8_t*>(data);
			Out.insert(Out.end(), bytes, bytes + size);
		}

		template <typename T>
		void Count(T& list, size_t)
		{
			const uint64_t count = list.size();
			Raw(&count, sizeof(count));
		}
	};

	class Reader
	{
	public:
		std::span<const uint8_t> In;

		void Raw(void* data, size_t size)
		{
			if (size > In.size())
				throw std::runtime_error("it ends too soon");
			std::memcpy(data, In.data(), size);
			In = In.subspan(size);
		}

		// Not more than the rest of the file could hold.
		template <typename T>
		void Count(T& list, size_t each)
		{
			uint64_t count = 0;
			Raw(&count, sizeof(count));
			if (count > In.size() / each)
				throw std::runtime_error("it says that it is longer than it is");
			list.resize(static_cast<size_t>(count));
		}
	};

	template <typename T>
	concept IsList = requires(T& list) {
		list.resize(1);
		list.data();
	};

	template <typename A>
	static void Fields(A& a, SubMesh& it);
	template <typename A>
	static void Fields(A& a, Node& it);
	template <typename A>
	static void Fields(A& a, Channel& it);
	template <typename A>
	static void Fields(A& a, Animation& it);

	template <typename A, typename T>
	static void One(A& a, T& value)
	{
		if constexpr (std::is_trivially_copyable_v<T>)
			a.Raw(&value, sizeof(T));
		else if constexpr (std::is_array_v<T>)
		{
			for (auto& item : value)
				One(a, item);
		}
		else if constexpr (IsList<T>)
		{
			using Item = typename T::value_type;
			constexpr bool plain = std::is_trivially_copyable_v<Item>;
			a.Count(value, plain ? sizeof(Item) : 1);
			if constexpr (plain)
				a.Raw(value.data(), value.size() * sizeof(Item));
			else
			{
				for (Item& item : value)
					One(a, item);
			}
		}
		else if constexpr (std::is_same_v<T, nlohmann::json>)
		{
			std::vector<uint8_t> bytes =
				std::is_same_v<A, Writer> ? nlohmann::json::to_cbor(value) : std::vector<uint8_t>();
			One(a, bytes);
			if constexpr (std::is_same_v<A, Reader>)
				value = nlohmann::json::from_cbor(bytes);
		}
		else if constexpr (std::is_same_v<T, Pick>)
		{
			One(a, value.Name);
			One(a, value.Values);
		}
		else
			Fields(a, value);
	}

	template <typename A, typename... T>
	static void All(A& a, T&... values)
	{
		(One(a, values), ...);
	}

	template <typename A>
	static void Fields(A& a, SubMesh& it)
	{
		All(a, it.FirstIndex, it.IndexCount, it.FirstVertex, it.VertexCount, it.Material, it.Node, it.Skinned,
			it.Brightness, it.Box, it.Solid);
	}

	template <typename A>
	static void Fields(A& a, Node& it)
	{
		All(a, it.Name, it.Parent, it.Bind, it.Inverse);
	}

	template <typename A>
	static void Fields(A& a, Channel& it)
	{
		All(a, it.Node, it.Track, it.Step, it.Times, it.Values);
	}

	template <typename A>
	static void Fields(A& a, Animation& it)
	{
		All(a, it.Name, it.Duration, it.Loop, it.Channels);
	}

	template <typename A>
	static void Fields(A& a, Texture& it)
	{
		All(a, it.Shape, it.Format, it.Width, it.Height, it.Mips, it.HasAlpha, it.Linear, it.Data);
	}

	template <typename A>
	static void Fields(A& a, Material& it)
	{
		All(a, it.Shading, it.Blending, it.Color, it.Emissive, it.Metallic, it.Roughness, it.Specular, it.NormalScale,
			it.OcclusionStrength, it.AlphaCutoff, it.Shader, it.Lighting, it.TwoSided, it.Decal, it.CastShadow,
			it.Classic, it.PointSampled, it.WrapU, it.WrapV, it.Sort, it.Scroll, it.Scale, it.Offset);
		All(a, it.ColorMap, it.NormalMap, it.SurfaceMap, it.EmissiveMap, it.SecondMap, it.MaskMap, it.MaskSoftness,
			it.LightMap, it.LightMapOnUV2, it.LightMapWrapU, it.LightMapWrapV, it.VertexColorIsLight, it.Frames,
			it.FrameTime, it.LayerMaps, it.LayerScales, it.LightMapScale);
	}

	template <typename A>
	static void Fields(A& a, Mesh& it)
	{
		All(a, it.Vertices, it.Indices, it.Skin, it.Parts, it.Nodes, it.Animations, it.Box);
	}

	template <typename A>
	static void Fields(A& a, Sound& it)
	{
		All(a, it.Format, it.Data);
	}

	template <typename A>
	static void Fields(A& a, Bake& it)
	{
		All(a, it.Colors);
	}

	template <typename A>
	static void Fields(A& a, Attachment& it)
	{
		All(a, it.Type, it.Info);
	}

	// Calls the code with the asset as what it is.
	template <typename F>
	static bool As(Asset& asset, F&& code)
	{
		const auto fits = [&]<typename T>(T*)
		{
			T* it = dynamic_cast<T*>(&asset);
			if (it)
				code(*it);
			return it != nullptr;
		};
		return fits(static_cast<Texture*>(nullptr)) || fits(static_cast<Material*>(nullptr))
			|| fits(static_cast<Mesh*>(nullptr)) || fits(static_cast<Sound*>(nullptr))
			|| fits(static_cast<Bake*>(nullptr)) || fits(static_cast<Attachment*>(nullptr));
	}

	static Ref<Asset> Make(const std::string& kind)
	{
		static const std::map<std::string, Ref<Asset> (*)()> makers = {
			{ "Texture", []() -> Ref<Asset> { return Texture::Create(); } },
			{ "Material", []() -> Ref<Asset> { return Material::Create(); } },
			{ "Mesh", []() -> Ref<Asset> { return Mesh::Create(); } },
			{ "Sound", []() -> Ref<Asset> { return Sound::Create(); } },
			{ "Bake", []() -> Ref<Asset> { return Bake::Create(); } },
			{ "Attachment", []() -> Ref<Asset> { return Attachment::Create(); } },
		};
		const auto it = makers.find(kind);
		return it != makers.end() ? it->second() : nullptr;
	}

	std::vector<uint8_t> AssetFile::Write(const Asset& asset)
	{
		Writer writer;
		writer.Out.reserve(static_cast<size_t>(asset.Bytes()) + 256);
		uint32_t version = Version;
		std::string kind = asset.Kind();
		auto& written = const_cast<Asset&>(asset); // One list of fields is for both ways. Writing changes nothing.
		All(writer, version, kind, written.Id, written.Name);
		As(written, [&](auto& it) { Fields(writer, it); });
		return std::move(writer.Out);
	}

	Ref<Asset> AssetFile::Read(std::span<const uint8_t> bytes, std::string& error)
	{
		try
		{
			Reader reader{ bytes };
			uint32_t version = 0;
			std::string kind;
			All(reader, version);
			if (version != Version)
				throw std::runtime_error("it was made by another version of the engine");

			All(reader, kind);
			const Ref<Asset> asset = Make(kind);
			if (!asset)
				throw std::runtime_error(std::format("{} is no kind of asset", kind));

			All(reader, asset->Id, asset->Name);
			As(*asset, [&](auto& it) { Fields(reader, it); });

			const auto* texture = dynamic_cast<const Texture*>(asset.get());
			const auto* mesh = dynamic_cast<const Mesh*>(asset.get());
			if ((texture && !texture->Validate(error)) || (mesh && !mesh->Validate(error)))
				return nullptr;
			return asset;
		}
		catch (const std::exception& e)
		{
			error = e.what();
			return nullptr;
		}
	}
}
