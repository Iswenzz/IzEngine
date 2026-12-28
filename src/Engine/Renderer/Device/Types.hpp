#pragma once
#include "Engine/Core/Base.hpp"
#include "Engine/Core/Base/Ref.hpp"
#include "Engine/Core/Math/Math.hpp"

namespace IzEngine::RHI
{
	enum class Api
	{
		DX11,
		DX9,
	};

	enum class Format : uint8_t
	{
		Unknown,
		R8,
		RG8,
		RGBA8,
		BGRA8,
		RGB10A2,
		RG11B10F,
		R16F,
		RG16F,
		RGBA16F,
		R32F,
		RG32F,
		RGB32F,
		RGBA32F,
		R32U,
		RGBA8U,
		RGBA16U,
		BC1,
		BC2,
		BC3,
		BC4,
		BC5,
		BC6H,
		BC7,
		Depth32F,
		Depth24,
		Count,
	};

	enum class TextureKind : uint8_t
	{
		Flat,
		Cube,
		Array,
		CubeArray,
		Volume,
	};

	enum TextureUse : uint32_t
	{
		TextureUse_Sampled = 1 << 0,
		TextureUse_Target = 1 << 1,
		TextureUse_Depth = 1 << 2,
		TextureUse_Storage = 1 << 3,
		TextureUse_AutoMips = 1 << 4,
		TextureUse_Dynamic = 1 << 5, // Written again every few frames, as a video is. A DX9 reset loses it.
	};

	struct TextureDesc
	{
		std::string Name;
		TextureKind Kind = TextureKind::Flat;
		RHI::Format Format = Format::RGBA8;
		uint32_t Width = 1;
		uint32_t Height = 1;
		uint32_t Layers = 1; // Layers of an array, cubes of a cube array, depth of a volume.
		uint32_t Mips = 1;
		uint32_t Use = TextureUse_Sampled;
	};

	// Data holds rows, or rows of blocks, Pitch bytes apart.
	struct TextureData
	{
		const void* Data = nullptr;
		uint32_t Pitch = 0;
		uint32_t Size = 0;
	};

	enum class BufferKind : uint8_t
	{
		Vertex,
		Index,
		Structured,
	};

	struct BufferDesc
	{
		std::string Name;
		BufferKind Kind = BufferKind::Vertex;
		uint32_t Size = 0;
		uint32_t Stride = 0;
		bool Dynamic = false;
		bool Storage = false; // Written by compute shaders; DX11 only.
	};

	struct VertexElement
	{
		const char* Semantic = "";
		uint32_t Index = 0;
		RHI::Format Format = Format::Unknown;
		uint32_t Offset = 0;
		uint32_t Slot = 0;
		bool PerInstance = false;

		bool operator==(const VertexElement&) const = default;
	};

	struct ShaderMacro
	{
		std::string Name;
		std::string Value = "1";
	};

	struct ShaderText
	{
		std::string File;
		std::string Text;
	};

	struct ProgramDesc
	{
		std::string File;
		std::string Vertex;
		std::string Pixel;
		std::string Compute;
		std::vector<ShaderMacro> Macros;
		std::vector<VertexElement> Layout;
		std::vector<ShaderText> Swaps; // Read in place of files of these names, for this program alone.
	};

	enum class CullMode : uint8_t
	{
		None,
		Back,
		Front,
	};

	enum class Compare : uint8_t
	{
		Always,
		Less,
		LessEqual,
		Equal,
		GreaterEqual,
		Greater,
	};

	enum class BlendMode : uint8_t
	{
		Opaque,
		Alpha,
		Premultiplied,
		Additive,
		Multiply,
		Decal,	 // Only the first target blends, and only colour: decals over a G-buffer.
		Overlay, // Alpha that also adds up in the target, for pictures laid over something else later.
	};

	struct RenderState
	{
		CullMode Cull = CullMode::Back;
		Compare Depth = Compare::GreaterEqual;
		BlendMode Blend = BlendMode::Opaque;
		bool DepthTest = true;
		bool DepthWrite = true;
		bool Wireframe = false;
		bool Scissor = false;
		bool DepthClamp = false;
		uint8_t ColorMask = 0xF;
		int DepthBias = 0;
		float SlopeBias = 0.0f;

		bool operator==(const RenderState&) const = default;
	};

	enum class Filter : uint8_t
	{
		Point,
		Linear,
		Anisotropic,
		PointMagnify, // Bilinear magnification only for the texels: nearest up close, filtered far away.
		Shadow,
	};

	enum class Address : uint8_t
	{
		Wrap,
		Mirror,
		Clamp,
		Border,
	};

	struct Sampler
	{
		RHI::Filter Filter = Filter::Linear;
		Address U = Address::Wrap;
		Address V = Address::Wrap;

		bool operator==(const Sampler&) const = default;
	};

	enum class Topology : uint8_t
	{
		Triangles,
		TriangleStrip,
		Lines,
		Points,
	};

	struct Rect
	{
		int X = 0;
		int Y = 0;
		int Width = 0;
		int Height = 0;
	};

	struct Caps
	{
		std::string Adapter;
		std::string Driver;
		bool Compute = false;
		bool Software = false;
		bool Validated = false;
		bool MixedTargets = false; // Targets of different bit depths side by side.
		bool BlockHDR = false;
		bool ReadableDepth = true;
		uint32_t MaxTargets = 4;
		uint32_t MaxTextureSize = 4096;
	};

	struct DeviceDesc
	{
#ifdef GRAPHICS_API_DX11
		RHI::Api Api = Api::DX11;
#else
		RHI::Api Api = Api::DX9;
#endif
		bool Software = false;	// Microsoft's software renderer.
		bool Debug = false;		// Needs the SDK layers to be installed.
		void* Window = nullptr; // Null to draw into textures alone.
		void* Native = nullptr; // A device made elsewhere, such as a game's own. Its owner presents and resets it.
		bool VSync = false;
		bool ReadableDepth = false; // Refuses a card whose depth buffer cannot be read, which drawing a scene needs.
		bool Threaded = false;
		uint32_t Width = 0;
		uint32_t Height = 0;
	};

	struct DeviceStats
	{
		uint32_t DrawCalls = 0;
		uint32_t Triangles = 0;
		uint32_t Instances = 0;
		uint32_t Dispatches = 0;
		uint32_t Textures = 0;
		uint32_t Buffers = 0;
		uint32_t Programs = 0;
		uint64_t TextureBytes = 0;
		uint64_t BufferBytes = 0;
	};

	struct TimerResult
	{
		std::string Name;
		float Milliseconds = 0.0f;
	};

	class API FormatInfo
	{
	public:
		static bool IsBlock(Format format);
		static bool IsDepth(Format format);
		static uint32_t Bytes(Format format);
		static uint32_t Pitch(Format format, uint32_t width);
		static uint32_t Rows(Format format, uint32_t height);
		static uint64_t Size(Format format, uint32_t width, uint32_t height);
		static uint32_t MipCount(uint32_t width, uint32_t height);
	};
}
