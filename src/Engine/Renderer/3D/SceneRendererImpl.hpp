#pragma once
#include "Constants.hpp"
#include "SceneRenderer.hpp"

#include "Engine/Plugins/Registry.hpp"
#include "Engine/Plugins/Scene.hpp"

#include <unordered_set>

namespace IzEngine::Render
{
	using namespace RHI;

	constexpr uint32_t ShadowSize = 4096;
	constexpr uint32_t LocalShadowSize = 4096;
	constexpr uint32_t LocalTiles = 8;
	constexpr uint32_t MaxShadowTiles = LocalTiles * LocalTiles;
	constexpr uint32_t MaxLights = 1024;
	constexpr uint32_t MaxLamps = 96;
	constexpr uint32_t MaxProbes = 8;
	constexpr uint32_t ProbeSize = 128;
	constexpr uint32_t ProbeMips = 6;
	constexpr uint32_t IrradianceSize = 16;
	constexpr uint32_t ClustersX = 16;
	constexpr uint32_t ClustersY = 9;
	constexpr uint32_t ClustersZ = 24;
	constexpr uint32_t LightsPerCluster = 64;
	constexpr float ClusterFar = 2000.0f;

	struct Range
	{
		const Batch* Group = nullptr;
		uint32_t First = 0;
		uint32_t Count = 0;
		const Drawable* Alone = nullptr;
	};

	enum class Pass : int
	{
		GBuffer,
		Forward,
		Depth,
		Id,
		Flat,
		Sky,
	};

	struct GpuLight
	{
		vec4 Place;
		vec4 Color;
		vec4 Cone;
		vec4 More;
	};

	struct ShadowTile
	{
		mat4 Matrix;
		vec4 Info;
		vec4 Rect;
	};

	struct OverlayVertex
	{
		vec3 Position;
		vec2 Corner;
		uint32_t Color;
	};

	struct SunView
	{
		mat4 Cascades[4] = {};
		uint32_t Revision = 0;
		bool Whole = false;
	};

	struct LampView
	{
		std::vector<mat4> Tiles;
		uint32_t Revision = 0;
		bool Whole = false;
	};

	struct SceneRenderer::Impl
	{
		RHI::Device& Card;
		Render::Resources Assets;
		DrawScene Layout;
		uint32_t Generation = 0;

		std::map<std::string, Ref<Program>> Programs;
		Ref<Buffer> Triangle;
		Ref<Buffer> Quad;
		Ref<Buffer> Cube;
		Ref<Buffer> CubeIndices;
		Ref<Buffer> Instances;
		Ref<Buffer> OverlayBuffer;
		std::vector<Instance> InstanceData;
		std::vector<OverlayVertex> OverlayData;

		Ref<RHI::Texture> SunShadow;
		SunView SunDrawn;
		Ref<RHI::Texture> LocalShadow;
		LampView LampsDrawn;
		Ref<RHI::Texture> NoShadow;
		Ref<Buffer> LightBuffer;
		Ref<Buffer> ClusterBuffer;
		Ref<Buffer> ShadowBuffer;
		Ref<Buffer> ProbeBuffer;
		std::vector<GpuLight> Lamps;
		std::vector<ShadowTile> Tiles;

		Ref<RHI::Texture> Captured;
		Ref<RHI::Texture> Radiance;
		Ref<RHI::Texture> Irradiance;
		std::vector<uint8_t> SkyKey;
		bool ProbesStale = true;
		std::vector<vec4> ProbeBoxes;
		std::unordered_map<World::EntityId, uint32_t> ProbeSlots;
		Scope<ViewTargets> ProbeView;

		FrameConstants Frame;
		bool Missing = false;
		bool SunCasts = true;
		bool InsideProbe = false;
		World::Scene* CurrentScene = nullptr;
		const Drawable* Drawing = nullptr;
		RenderStats* Stats = nullptr;
		vec4 FlatColor = vec4(1.0f);
		bool FlatHides = false;
		std::vector<std::jthread> Preparing;

		explicit Impl(RHI::Device& device) : Card(device), Assets(device) { }

		static std::vector<ShaderMacro> SurfaceMacros(Pass pass, bool terrain, bool cutout);
		std::vector<ProgramDesc> Expected() const;
		void Prepare();

		Program* Get(const std::string& file, const std::string& pixel, std::vector<ShaderMacro> macros,
			const std::string& vertex = "ScreenVS", int layout = 0);
		Program* Screen(const char* file, const char* pass);
		void CreateFixed();
		void Restore();
		void Resize(ViewTargets& view, uint32_t width, uint32_t height);
		Ref<RHI::Texture> Target(const char* name, Format format, uint32_t width, uint32_t height, uint32_t mips = 1,
			uint32_t use = TextureUse_Sampled | TextureUse_Target, TextureKind kind = TextureKind::Flat,
			uint32_t layers = 1);

		void Fill(World::Scene& scene, ViewTargets& view, const ViewSetup& setup);
		void SendFrame();
		void DrawScreen(Program* program, const RenderState& state);
		static RenderState ScreenState(BlendMode blend = BlendMode::Opaque);
		static Address AddressOf(int wrap);
		static vec3 SafeDirection(const vec3& direction);
		void Bind(const Batch& batch, Pass pass);
		std::vector<Range> Collect(const std::function<bool(const Batch&)>& wanted,
			const std::function<bool(const Drawable&)>& seen);
		std::vector<Range> CollectSorted(const vec3& eye);
		void Gather(const Drawable& drawable, int node);
		void SendInstances();
		void DrawRanges(const std::vector<Range>& ranges, Pass pass, const RenderState& base);
		void Cull(ViewTargets& view, const ViewSetup& setup, const mat4& viewProjection);

		void DrawSunShadows(const ViewSetup& setup);
		void DrawCascades(std::span<const mat4, 4> matrices);
		void GatherLights(World::Scene& scene, const ViewSetup& setup);
		void DrawLocalShadows();
		void SortLights();
		void UpdateSky(World::Scene& scene, const ViewSetup& setup);
		void Convolve(uint32_t slot);
		void CaptureProbes(World::Scene& scene, const ViewSetup& setup);
		void BindLighting();

		void Render(World::Scene& scene, ViewTargets& view, const ViewSetup& setup);
		void DrawDecals(World::Scene& scene, ViewTargets& view);
		void DrawOcclusion(ViewTargets& view);
		void DrawLamps(ViewTargets& view);
		void DrawSkyBehind(World::Scene& scene, const TargetView& color, const TargetView& depth, bool map);
		void DrawWater(ViewTargets& view);
		void DrawCollision(ViewTargets& view, float strength);
		void RunPasses(World::Scene& scene, ViewTargets& view, const ViewSetup& setup, PassStage stage,
			RHI::Texture* color);
		void Finish(ViewTargets& view, const ViewSetup& setup, World::Scene& scene);
		void DrawOverlays(ViewTargets& view, const ViewSetup& setup, World::Scene& scene);
		void SendOverlay(const std::vector<OverlayVertex>& vertices, const char* pass, Topology topology, float hidden);
		void KeepDepth(ViewTargets& view);
	};
}
