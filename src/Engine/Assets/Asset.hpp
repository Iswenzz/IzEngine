#pragma once
#include "Engine/Core/Base/Ref.hpp"
#include "Engine/Core/Reflection/Property.hpp"
#include "Engine/Renderer/Device/Types.hpp"

namespace IzEngine::Assets
{
	struct Bounds
	{
		vec3 Min = vec3(FLT_MAX);
		vec3 Max = vec3(-FLT_MAX);
	};

	class API BoundsMath
	{
	public:
		static bool Valid(const Bounds& bounds);
		static void Add(Bounds& bounds, const vec3& point);
		static void Add(Bounds& bounds, const Bounds& other);
		static Bounds Transform(const Bounds& bounds, const mat4& matrix);
		static vec3 Center(const Bounds& bounds);
		static float Radius(const Bounds& bounds);
	};

	// Made by the engine's own Create functions only: a shared pointer made inside a plugin would keep
	// code of its DLL alive past the unload.
	class API Asset
	{
	public:
		std::string Id;
		std::string Name;
		std::string Source;
		uint32_t Version = 1; // Raised by whoever changes the contents, so copies on the card are renewed.

		virtual ~Asset() = default;
		virtual std::string Kind() const = 0;
		virtual uint64_t Bytes() const = 0;
	};

	class API Texture : public Asset
	{
	public:
		RHI::TextureKind Shape = RHI::TextureKind::Flat;
		RHI::Format Format = RHI::Format::RGBA8;
		uint32_t Width = 0;
		uint32_t Height = 0;
		uint32_t Mips = 1;
		bool HasAlpha = false;
		bool Linear = false;	   // Light, which may be brighter than white, instead of colours for a screen.
		std::vector<uint8_t> Data; // Every face, each with its mips from the largest down, rows packed tightly.

		static Ref<Texture> Create();
		bool Validate(std::string& error) const;
		std::string Kind() const override;
		uint64_t Bytes() const override;
	};

	enum class Shading : int
	{
		Standard,
		Baked, // The colour already holds its light: a game's own bake.
		Foliage,
		Unlit,
		Terrain,
	};

	enum class Blending : int
	{
		Opaque,
		Alpha,
		Additive,
		Multiply,
	};

	enum class Wrap : int
	{
		Repeat,
		Mirror,
		Clamp,
	};

	class API Material : public Asset
	{
	public:
		int Shading = 0;
		int Blending = 0;
		vec4 Color = vec4(1.0f);
		vec3 Emissive = vec3(0.0f);
		float Metallic = 0.0f;
		float Roughness = 0.8f;
		float Specular = 0.5f;
		float NormalScale = 1.0f;
		float OcclusionStrength = 1.0f;
		float AlphaCutoff = 0.0f;
		Pick Shader;
		std::string Lighting;
		bool TwoSided = false;
		bool Decal = false;
		bool CastShadow = true;
		bool Classic = false; // Roughness and reflectance are guessed from the colour and its specular map.
		bool PointSampled = false;
		int WrapU = 0;
		int WrapV = 0;
		int Sort = 0;
		vec2 Scroll = vec2(0.0f);
		vec2 Scale = vec2(1.0f);
		vec2 Offset = vec2(0.0f);

		std::string ColorMap;
		std::string NormalMap;
		std::string SurfaceMap; // Red occlusion, green roughness, blue metal; a specular map when Classic is set.
		std::string EmissiveMap;
		std::string SecondMap;
		std::string MaskMap;
		float MaskSoftness = 0.0f;
		std::string LightMap;
		bool LightMapOnUV2 = true; // The bake multiplies the colour before both turn linear, as the older games do it.
		int LightMapWrapU = static_cast<int>(Wrap::Clamp);
		int LightMapWrapV = static_cast<int>(Wrap::Clamp);
		bool VertexColorIsLight = false;
		std::vector<std::string> Frames;
		float FrameTime = 0.0f;
		std::string LayerMaps[4];
		vec2 LayerScales[4] = { vec2(1.0f), vec2(1.0f), vec2(1.0f), vec2(1.0f) }; // Repeats per metre of each layer.
		vec2 LightMapScale = vec2(0.0f);

		static Ref<Material> Create();
		static std::span<const Property> Describe();
		std::string Kind() const override;
		uint64_t Bytes() const override;
	};

	struct Vertex
	{
		vec3 Position = vec3(0.0f);
		vec3 Normal = vec3(0.0f, 1.0f, 0.0f);
		vec2 UV = vec2(0.0f);
		vec2 UV2 = vec2(0.0f);
		uint32_t Color = 0xFFFFFFFF; // Colour, or a bake, as RGBA8.
	};

	struct VertexSkin
	{
		std::array<uint16_t, 4> Nodes = {};
		std::array<float, 4> Weights = {};
	};

	struct SubMesh
	{
		uint32_t FirstIndex = 0;
		uint32_t IndexCount = 0;
		uint32_t FirstVertex = 0;
		uint32_t VertexCount = 0;
		std::string Material;
		int Node = -1; // Drawn at this node's pose, or at the mesh's own origin for -1.
		bool Skinned = false;
		float Brightness = 1.0f; // What its vertices' light is times, for a bake brighter than eight bits can say.
		Bounds Box;
		bool Solid = true; // Stops what moves, unless its material says that it cannot.
	};

	struct Pose
	{
		vec3 Position = vec3(0.0f);
		glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		vec3 Scale = vec3(1.0f);
	};

	struct Node
	{
		std::string Name;
		int Parent = -1;
		Pose Bind;				   // Relative to the parent.
		mat4 Inverse = mat4(1.0f); // From model space into the node's at rest; what skinning needs.
	};

	enum class Track : uint8_t
	{
		Position,
		Rotation,
		Scale,
	};

	struct Channel
	{
		int Node = 0;
		Assets::Track Track = Track::Position;
		bool Step = false;
		std::vector<float> Times;
		std::vector<vec4> Values;
	};

	struct Animation
	{
		std::string Name;
		float Duration = 0.0f;
		bool Loop = true;
		std::vector<Channel> Channels;
	};

	class API Mesh : public Asset
	{
	public:
		std::vector<Vertex> Vertices;
		std::vector<uint32_t> Indices;
		std::vector<VertexSkin> Skin; // As long as Vertices, or empty for a mesh nothing bends.
		std::vector<SubMesh> Parts;
		std::vector<Node> Nodes;
		std::vector<Animation> Animations;
		Bounds Box;

		static Ref<Mesh> Create();
		bool Validate(std::string& error) const;
		void ComputeBounds();
		std::string Kind() const override;
		uint64_t Bytes() const override;
	};

	class API Sound : public Asset
	{
	public:
		std::string Format; // "wav", "mp3" or "ogg".
		std::vector<uint8_t> Data;

		static Ref<Sound> Create();
		std::string Kind() const override;
		uint64_t Bytes() const override;
	};

	// One light value per vertex, in the order of its mesh's vertices.
	class API Bake : public Asset
	{
	public:
		std::vector<uint32_t> Colors;

		static Ref<Bake> Create();
		std::string Kind() const override;
		uint64_t Bytes() const override;
	};

	class API Attachment : public Asset
	{
	public:
		std::string Type;
		nlohmann::json Info;

		static Ref<Attachment> Create();
		std::string Kind() const override;
		uint64_t Bytes() const override;
	};
}
