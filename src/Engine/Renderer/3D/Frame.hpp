#pragma once
#include "Constants.hpp"
#include "Look.hpp"
#include "Pass.hpp"
#include "SceneRenderer.hpp"

namespace IzEngine::Render
{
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

	enum class MeshPass : int
	{
		Surfaces, // What they are made of, into the four or five pictures the lighting reads.
		Lit,	  // Their light, blended into the scene.
		Depth,
		Id,
		Flat, // FlatColor, everywhere the same.
		Sky,
		LitSolid, // Their light and their depth.
	};

	// Some of the parts of one group of meshes, drawn at once.
	struct MeshRange
	{
		Batch* Group = nullptr;
		uint32_t First = 0;
		uint32_t Count = 0;
		const Drawable* Alone = nullptr;
	};

	struct InstanceSet
	{
		std::vector<Instance> Data;
		uint64_t Stamp = 0; // Another number for all there has ever been in it.
	};

	struct MeshList
	{
		std::vector<MeshRange> Ranges;
		Ref<InstanceSet> Set;

		bool IsEmpty() const
		{
			return Ranges.empty();
		}
	};

	struct MeshLists
	{
		MeshList Solid;
		MeshList Flush; // Solid ones that lie on others.
		MeshList Clear; // From back to front.
		MeshList Skies;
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

	struct PlannedPass
	{
		Scope<Pass> Step;
		const PassAddition* From = nullptr;
		bool ForLight = false; // Needed when the frame ends with its light, and when it ends with its colours.
		bool ForColors = false;
	};

	struct KeptProgram
	{
		RHI::Program* Program = nullptr;
		uint32_t Stamp = 0;
	};

	struct Plan
	{
		const Pipeline* From = nullptr;
		std::vector<PlannedPass> Passes;
		uint32_t Pictures = 0;
		bool Shakes = false;
		bool LampShadows = false;
	};

	// The frame being drawn, and all a pass needs to draw its part of it.
	class API Frame
	{
	public:
		RHI::Device& Device;
		Render::Resources Assets;
		DrawScene Layout;
		FrameConstants Constants; // Sent before the next pass, or by SendConstants.

		World::Scene* Scene = nullptr;
		const World::EnvironmentComponent* Environment = nullptr;
		const ViewSetup* Setup = nullptr;
		ViewTargets* View = nullptr;
		RHI::Texture* Picture = nullptr; // As far as it has come: light until the tone curve, colours after it.
		RenderStats* Stats = nullptr;
		vec4 FlatColor = vec4(1.0f);
		bool FlatHides = false;
		bool Missing = false; // Something is still loading, so this is not yet how it will look.

		static constexpr RHI::Sampler Exact = { RHI::Filter::Point, RHI::Address::Clamp, RHI::Address::Clamp };
		static constexpr RHI::Sampler Smooth = { RHI::Filter::Linear, RHI::Address::Clamp, RHI::Address::Clamp };

		explicit Frame(RHI::Device& device);
		~Frame();
		Frame(const Frame&) = delete;
		Frame& operator=(const Frame&) = delete;

		const RenderSettings& Settings() const;
		void SendConstants();
		void Give(std::string_view name, RHI::Texture* picture);
		RHI::Texture* Get(std::string_view name, RHI::Texture* otherwise = nullptr) const;
		RHI::Texture* Keep(const std::string& name, RHI::Format format, uint32_t width, uint32_t height);
		RHI::Texture* Colors(bool next = false);
		RHI::Texture* Find(const std::string& texture);
		Ref<RHI::Texture> CreateTarget(const char* name, RHI::Format format, uint32_t width, uint32_t height,
			uint32_t mips = 1, uint32_t use = RHI::TextureUse_Sampled | RHI::TextureUse_Target,
			RHI::TextureKind kind = RHI::TextureKind::Flat, uint32_t layers = 1);
		void SetTarget(RHI::Texture* color, RHI::Texture* depth = nullptr);

		RHI::Program* Program(const RHI::ProgramDesc& desc);
		RHI::Program* Screen(const char* file, const char* pass = nullptr);
		RHI::Program* LitScreen(const char* pass);
		RHI::ProgramDesc LitDesc(const char* pass) const;
		RHI::ProgramDesc MeshDesc(const Batch& batch, MeshPass pass, bool baked) const;
		void MeshPrograms(MeshPass pass, std::vector<RHI::ProgramDesc>& programs) const;
		RHI::ProgramDesc MeshDesc(MeshPass pass, bool terrain, bool cutout, bool baked) const;
		static RHI::ProgramDesc ScreenDesc(const char* file, const char* pass = nullptr);
		static RHI::RenderState ScreenState(RHI::BlendMode blend = RHI::BlendMode::Opaque);
		static RHI::Address AddressOf(int wrap);
		void DrawScreen(RHI::Program* program, const RHI::RenderState& state = ScreenState());

		const MeshLists& Meshes();
		MeshList Collect(const std::function<bool(const Batch&)>& wanted,
			const std::function<bool(const Drawable&)>& seen, const Ref<InstanceSet>& set = nullptr);
		void DrawMeshes(const MeshList& list, MeshPass pass, const RHI::RenderState& state = {});

		std::span<const GpuLight> Lamps() const;
		void DrawSunShadows();
		void DrawLampShadows();
		void SortLights();
		void BindLighting(const GpuLight* lamp = nullptr);
		void DrawSky(const RHI::TargetView& color, const RHI::TargetView& depth);

		const ShownPart& Tone() const;
		std::span<const ShownPart> Effects() const;
		uint32_t LookStamp() const;
		void BindPart(const ShownPart& part, uint32_t slot);

	private:
		friend class SceneRenderer;

		uint32_t Generation = 0;
		std::map<std::string, Ref<RHI::Program>> Programs;
		std::map<std::pair<const char*, const char*>, RHI::Program*> Screens;
		std::map<const char*, KeptProgram> LitScreens;
		std::map<std::string, Plan> Plans;
		uint32_t PlansFor = 0;
		uint32_t Stamp = 1;
		uint64_t SetStamps = 0;
		uint64_t OnCard = 0;
		std::vector<std::pair<std::string_view, RHI::Texture*>> Given;
		FrameConstants Sent;
		bool HasSent = false;

		Ref<RHI::Buffer> Triangle;
		Ref<RHI::Buffer> Instances;
		Ref<InstanceSet> Shared;
		Ref<InstanceSet> Scratch;
		MeshLists Lists;
		bool HasLists = false;

		Ref<RHI::Texture> SunShadow;
		SunView SunDrawn;
		Ref<RHI::Texture> LocalShadow;
		LampView LampsDrawn;
		Ref<RHI::Buffer> LightBuffer;
		Ref<RHI::Buffer> ClusterBuffer;
		Ref<RHI::Buffer> ShadowBuffer;
		Ref<RHI::Buffer> ProbeBuffer;
		std::vector<GpuLight> Lights;
		std::vector<ShadowTile> Tiles;

		Ref<RHI::Texture> Captured;
		Ref<RHI::Texture> Radiance;
		Ref<RHI::Texture> Irradiance;
		std::vector<uint8_t> SkyKey;
		bool ProbesStale = true;
		bool InsideProbe = false;
		std::vector<vec4> ProbeBoxes;
		std::unordered_map<World::EntityId, uint32_t> ProbeSlots;
		Scope<ViewTargets> ProbeView;

		const Pipeline* LookFrom = nullptr;
		Pick LookPicks[3];
		std::vector<Pick> EffectPicks;
		uint32_t LookVersion = 0;
		uint32_t LookEdition = 0;
		size_t LookKey = 0; // Of the names picked for what probes see, and of the texts of the shaders.
		size_t ProbesLook = 0;
		Ref<ShownPart> SurfaceShown; // Shared by every batch that has none of its own.
		ShownPart ToneShown;
		std::vector<ShownPart> EffectsShown;
		std::vector<ShownPart> Models; // The scene's lighting, then those of materials that have their own.
		std::string LightingText;
		std::vector<vec4> LightingValues;
		std::map<uint32_t, std::string> SurfaceTexts;

		std::vector<std::jthread> Preparing;

		void Render(World::Scene& scene, ViewTargets& view, const ViewSetup& setup);
		void Run(Plan& plan);
		Plan& PlanFor(const ViewSetup& setup);
		Plan MakePlan(const Pipeline& pipeline);
		void ResolveLook(const Pipeline& pipeline);
		void TakeValues();
		void JoinLightingValues();
		void Forget();
		void ForgetLook();
		void ForgetOld();
		void LookAt(World::Scene& scene);
		void Prepare();
		void StopPreparing();
		void FinishPreparing();
		std::vector<RHI::ProgramDesc> Expected();

		void CreateFixed();
		void Restore();
		void Resize(ViewTargets& view, uint32_t width, uint32_t height, uint32_t pictures);
		void SendBent();
		void Enter(World::Scene& scene);
		void Fill(World::Scene& scene, ViewTargets& view, const ViewSetup& setup, bool shakes);
		static vec3 SafeDirection(const vec3& direction);

		void WithLighting(RHI::ProgramDesc& desc) const;
		int ModelOf(const std::string& lighting);
		void Bind(Batch& batch, MeshPass pass, const Drawable* alone);
		void Gather(const Drawable& drawable, int node, InstanceSet& set);
		MeshList CollectSorted(const vec3& eye, const Ref<InstanceSet>& set);
		void StartSet(InstanceSet& set);
		void Cull(ViewTargets& view, const ViewSetup& setup);

		void DrawCascades(std::span<const mat4, 4> matrices);
		void GatherLights(bool shadows);
		void UpdateSky();
		void Convolve(uint32_t slot);
		void CaptureProbes(World::Scene& scene, const ViewSetup& setup);
	};
}
