#include "Asset.hpp"

#include "ShaderPart.hpp"

namespace IzEngine::Assets
{
	bool BoundsMath::Valid(const Bounds& bounds)
	{
		return bounds.Min.x <= bounds.Max.x && bounds.Min.y <= bounds.Max.y && bounds.Min.z <= bounds.Max.z;
	}

	void BoundsMath::Add(Bounds& bounds, const vec3& point)
	{
		bounds.Min = glm::min(bounds.Min, point);
		bounds.Max = glm::max(bounds.Max, point);
	}

	void BoundsMath::Add(Bounds& bounds, const Bounds& other)
	{
		bounds.Min = glm::min(bounds.Min, other.Min);
		bounds.Max = glm::max(bounds.Max, other.Max);
	}

	Bounds BoundsMath::Transform(const Bounds& bounds, const mat4& matrix)
	{
		if (!Valid(bounds))
			return bounds;

		const vec3 center = Center(bounds);
		const vec3 half = (bounds.Max - bounds.Min) * 0.5f;
		const vec3 moved = vec3(matrix * vec4(center, 1.0f));
		const vec3 reach = glm::abs(vec3(matrix[0])) * half.x + glm::abs(vec3(matrix[1])) * half.y
			+ glm::abs(vec3(matrix[2])) * half.z;
		return { moved - reach, moved + reach };
	}

	vec3 BoundsMath::Center(const Bounds& bounds)
	{
		return Valid(bounds) ? (bounds.Min + bounds.Max) * 0.5f : vec3(0.0f);
	}

	float BoundsMath::Radius(const Bounds& bounds)
	{
		return Valid(bounds) ? glm::length(bounds.Max - bounds.Min) * 0.5f : 0.0f;
	}

	Ref<Texture> Texture::Create()
	{
		return CreateRef<Texture>();
	}

	std::string Texture::Kind() const
	{
		return "Texture";
	}

	uint64_t Texture::Bytes() const
	{
		return Data.size();
	}

	bool Texture::Validate(std::string& error) const
	{
		constexpr uint32_t Largest = 16384;
		if (Shape != RHI::TextureKind::Flat && Shape != RHI::TextureKind::Cube)
			error = "only flat textures and cubes";
		else if (Format == RHI::Format::Unknown || Format >= RHI::Format::Count || RHI::FormatInfo::IsDepth(Format))
			error = "unknown format";
		else if (!Width || !Height || Width > Largest || Height > Largest)
			error = std::format("size {}x{}", Width, Height);
		else if (!Mips || Mips > RHI::FormatInfo::MipCount(Width, Height))
			error = std::format("{} mips for {}x{}", Mips, Width, Height);
		else
		{
			uint64_t need = 0;
			for (uint32_t mip = 0; mip < Mips; mip++)
				need += RHI::FormatInfo::Size(Format, std::max(1u, Width >> mip), std::max(1u, Height >> mip));

			need *= Shape == RHI::TextureKind::Cube ? 6 : 1;
			if (Data.size() >= need)
				return true;

			error = std::format("{} bytes where {} are needed", Data.size(), need);
		}
		return false;
	}

	Ref<Material> Material::Create()
	{
		return CreateRef<Material>();
	}

	std::string Material::Kind() const
	{
		return "Material";
	}

	uint64_t Material::Bytes() const
	{
		return sizeof(Material);
	}

	std::span<const Property> Material::Describe()
	{
		static const std::vector<Property> properties = {
			{ .Name = "Shading",
				.Group = "Surface",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&Material::Shading>,
				.Options = { "Standard", "Baked", "Foliage", "Unlit", "Terrain" } },
			{ .Name = "Blending",
				.Group = "Surface",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&Material::Blending>,
				.Options = { "Opaque", "Alpha", "Additive", "Multiply" } },
			{ .Name = "Color",
				.Group = "Surface",
				.Type = PropertyType::Color4,
				.Access = AccessMember<&Material::Color> },
			{ .Name = "Emissive",
				.Group = "Surface",
				.Type = PropertyType::Color,
				.Access = AccessMember<&Material::Emissive> },
			{ .Name = "Metallic", .Group = "Surface", .Access = AccessMember<&Material::Metallic>, .Max = 1.0f },
			{ .Name = "Roughness", .Group = "Surface", .Access = AccessMember<&Material::Roughness>, .Max = 1.0f },
			{ .Name = "Specular", .Group = "Surface", .Access = AccessMember<&Material::Specular>, .Max = 1.0f },
			{ .Name = "NormalScale", .Group = "Surface", .Access = AccessMember<&Material::NormalScale>, .Max = 4.0f },
			{ .Name = "OcclusionStrength",
				.Group = "Surface",
				.Access = AccessMember<&Material::OcclusionStrength>,
				.Max = 1.0f },
			{ .Name = "AlphaCutoff", .Group = "Surface", .Access = AccessMember<&Material::AlphaCutoff>, .Max = 1.0f },
			{ .Name = "Shader",
				.Group = "Surface",
				.Type = PropertyType::Pick,
				.Access = AccessMember<&Material::Shader>,
				.Help = "Of its own, in place of the engine's",
				.Names = [] { return ShaderParts::Names(PartSlot::Surface); },
				.Parameters = [](const std::string& name)
				{ return ShaderParts::ParametersOf(PartSlot::Surface, name); } },
			{ .Name = "Lighting",
				.Group = "Surface",
				.Type = PropertyType::String,
				.Access = AccessMember<&Material::Lighting>,
				.Help = "How light falls on it, where that is not how it falls on the rest of the scene",
				.Names = [] { return ShaderParts::Names(PartSlot::Lighting); } },
			{ .Name = "TwoSided",
				.Group = "Drawing",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&Material::TwoSided> },
			{ .Name = "Decal",
				.Group = "Drawing",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&Material::Decal>,
				.Help = "Lies on another surface and is pulled slightly towards the camera" },
			{ .Name = "CastShadow",
				.Group = "Drawing",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&Material::CastShadow> },
			{ .Name = "Classic",
				.Group = "Drawing",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&Material::Classic>,
				.Help = "Guess roughness and reflectance from the colour, for games that have neither" },
			{ .Name = "PointSampled",
				.Group = "Drawing",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&Material::PointSampled> },
			{ .Name = "WrapU",
				.Group = "Drawing",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&Material::WrapU>,
				.Options = { "Repeat", "Mirror", "Clamp" } },
			{ .Name = "WrapV",
				.Group = "Drawing",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&Material::WrapV>,
				.Options = { "Repeat", "Mirror", "Clamp" } },
			{ .Name = "Sort", .Group = "Drawing", .Type = PropertyType::Int, .Access = AccessMember<&Material::Sort> },
			{ .Name = "Scroll",
				.Group = "Mapping",
				.Type = PropertyType::Vec2,
				.Access = AccessMember<&Material::Scroll> },
			{ .Name = "Scale",
				.Group = "Mapping",
				.Type = PropertyType::Vec2,
				.Access = AccessMember<&Material::Scale> },
			{ .Name = "Offset",
				.Group = "Mapping",
				.Type = PropertyType::Vec2,
				.Access = AccessMember<&Material::Offset> },
			{ .Name = "ColorMap",
				.Group = "Textures",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&Material::ColorMap>,
				.Asset = "Texture" },
			{ .Name = "NormalMap",
				.Group = "Textures",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&Material::NormalMap>,
				.Asset = "Texture" },
			{ .Name = "SurfaceMap",
				.Group = "Textures",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&Material::SurfaceMap>,
				.Asset = "Texture" },
			{ .Name = "EmissiveMap",
				.Group = "Textures",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&Material::EmissiveMap>,
				.Asset = "Texture" },
			{ .Name = "SecondMap",
				.Group = "Textures",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&Material::SecondMap>,
				.Asset = "Texture",
				.Help = "A second layer, revealed where the vertex alpha fades" },
			{ .Name = "MaskMap",
				.Group = "Textures",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&Material::MaskMap>,
				.Asset = "Texture" },
			{ .Name = "MaskSoftness",
				.Group = "Textures",
				.Access = AccessMember<&Material::MaskSoftness>,
				.Max = 1.0f },
			{ .Name = "LightMap",
				.Group = "Baked light",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&Material::LightMap>,
				.Asset = "Texture" },
			{ .Name = "LightMapOnUV2",
				.Group = "Baked light",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&Material::LightMapOnUV2> },
			{ .Name = "LightMapWrapU",
				.Group = "Baked light",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&Material::LightMapWrapU>,
				.Options = { "Repeat", "Mirror", "Clamp" } },
			{ .Name = "LightMapWrapV",
				.Group = "Baked light",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&Material::LightMapWrapV>,
				.Options = { "Repeat", "Mirror", "Clamp" } },
			{ .Name = "VertexColorIsLight",
				.Group = "Baked light",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&Material::VertexColorIsLight> },
			{ .Name = "FrameTime", .Group = "Mapping", .Access = AccessMember<&Material::FrameTime>, .Max = 60.0f },
		};
		return properties;
	}

	Ref<Mesh> Mesh::Create()
	{
		return CreateRef<Mesh>();
	}

	std::string Mesh::Kind() const
	{
		return "Mesh";
	}

	uint64_t Mesh::Bytes() const
	{
		return Vertices.size() * sizeof(Vertex) + Indices.size() * sizeof(uint32_t) + Skin.size() * sizeof(VertexSkin);
	}

	bool Mesh::Validate(std::string& error) const
	{
		const auto fail = [&](std::string text)
		{
			error = std::move(text);
			return false;
		};
		if (!Skin.empty() && Skin.size() != Vertices.size())
			return fail("skin and vertices differ in length");

		for (size_t i = 0; i < Nodes.size(); i++)
		{
			// Parents come first, which also rules out a loop.
			if (Nodes[i].Parent >= static_cast<int>(i) || Nodes[i].Parent < -1)
				return fail(std::format("node {} has parent {}", i, Nodes[i].Parent));
		}
		for (const VertexSkin& skin : Skin)
		{
			for (int i = 0; i < 4; i++)
			{
				if (!std::isfinite(skin.Weights[i]) || (skin.Weights[i] != 0.0f && skin.Nodes[i] >= Nodes.size()))
					return fail("a vertex is bound to a node that is not there");
			}
		}
		for (size_t i = 0; i < Parts.size(); i++)
		{
			const SubMesh& part = Parts[i];
			if (static_cast<uint64_t>(part.FirstIndex) + part.IndexCount > Indices.size() || part.IndexCount % 3)
				return fail(std::format("part {} reads past the indices", i));
			if (static_cast<uint64_t>(part.FirstVertex) + part.VertexCount > Vertices.size())
				return fail(std::format("part {} reads past the vertices", i));
			if (part.Node < -1 || part.Node >= static_cast<int>(Nodes.size()))
				return fail(std::format("part {} hangs on node {}", i, part.Node));
			if (part.Skinned && Skin.empty())
				return fail(std::format("part {} is skinned without a skin", i));

			for (uint32_t k = 0; k < part.IndexCount; k++)
			{
				const uint32_t index = Indices[part.FirstIndex + k];
				if (index < part.FirstVertex || index - part.FirstVertex >= part.VertexCount)
					return fail(std::format("part {} points at vertex {}", i, index));
			}
		}
		for (const Animation& animation : Animations)
		{
			if (!std::isfinite(animation.Duration) || animation.Duration < 0.0f)
				return fail("an animation lasts no real time");

			for (const Channel& channel : animation.Channels)
			{
				if (channel.Node < 0 || channel.Node >= static_cast<int>(Nodes.size()) || channel.Times.empty()
					|| channel.Times.size() != channel.Values.size() || !std::ranges::is_sorted(channel.Times))
					return fail(std::format("animation {} has a broken channel", animation.Name));
			}
		}
		return true;
	}

	void Mesh::ComputeBounds()
	{
		Box = {};
		for (SubMesh& part : Parts)
		{
			part.Box = {};
			for (uint32_t i = 0; i < part.VertexCount; i++)
			{
				const vec3& position = Vertices[part.FirstVertex + i].Position;
				if (std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z))
					BoundsMath::Add(part.Box, position);
			}
			if (!BoundsMath::Valid(part.Box))
				continue;

			BoundsMath::Add(Box, part.Box);
		}
	}

	Ref<Sound> Sound::Create()
	{
		return CreateRef<Sound>();
	}

	std::string Sound::Kind() const
	{
		return "Sound";
	}

	uint64_t Sound::Bytes() const
	{
		return Data.size();
	}

	Ref<Bake> Bake::Create()
	{
		return CreateRef<Bake>();
	}

	std::string Bake::Kind() const
	{
		return "Bake";
	}

	uint64_t Bake::Bytes() const
	{
		return Colors.size() * sizeof(uint32_t);
	}

	Ref<Attachment> Attachment::Create()
	{
		return CreateRef<Attachment>();
	}

	std::string Attachment::Kind() const
	{
		return "Attachment";
	}

	uint64_t Attachment::Bytes() const
	{
		return 0;
	}
}
