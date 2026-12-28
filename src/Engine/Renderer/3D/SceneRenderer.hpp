#pragma once
#include "DrawScene.hpp"

#include "Engine/Renderer/Camera/Camera.hpp"

namespace IzEngine::Render
{
	enum class ViewMode : int
	{
		Lit,
		Unlit,
		Wireframe,
		BakedLight,
		Color,
		Normal,
		Roughness,
		Metallic,
		Occlusion,
		Reflectance,
		Depth,
		Collision,
	};

	enum class AntiAliasing : int
	{
		Off,
		FXAA,
		TAA,
	};

	struct API RenderSettings
	{
		ViewMode Mode = ViewMode::Lit;
		AntiAliasing Smooth = AntiAliasing::TAA;
		bool Shadows = true;
		bool Occlusion = true;
		bool Bloom = true;
		bool Fog = true;
		bool Water = true;
		bool Decals = true;
		bool SkyMap = true;
		bool Collision = false;
		bool Effects = false;
		bool Grid = false;
		bool IgnoreBake = false;
		bool Raw = false;
		bool ToneMap = true;
		bool Dither = true;
		bool HideBehind = true;
		float ShadowDistance = 400.0f;
		float BloomIntensity = 0.12f;
		float BloomThreshold = 1.25f;

		static std::span<const Property> Describe();
	};

	struct DebugLine
	{
		vec3 From;
		vec3 To;
		vec4 Color = vec4(1.0f);
	};

	struct ViewSetup
	{
		IzEngine::Camera Camera;
		RenderSettings Settings;
		uint32_t Width = 0;
		uint32_t Height = 0;
		float Time = 0.0f; // Seconds, for what moves by itself: clouds, water, scrolling textures.
		float Delta = 0.0f;
		std::span<const World::EntityId> Selected;
		std::span<const DebugLine> Lines;
		bool Capture = false;
		std::function<void(RHI::Texture& picture)> Finish; // Draws over the picture, before it is shown or read.
	};

	struct RenderStats
	{
		uint32_t Drawables = 0;
		uint32_t Visible = 0;
		uint32_t Hidden = 0;
		uint32_t Lights = 0;
		uint32_t DrawCalls = 0;
		uint32_t Triangles = 0;
	};

	struct SeenDepth
	{
		Ref<RHI::Readback> Data;
		mat4 ViewProjection = mat4(1.0f);
	};

	struct API ViewTargets
	{
		uint32_t Width = 0;
		uint32_t Height = 0;
		uint32_t Generation = 0;
		Ref<RHI::Texture> Color, Normal, Surface, Light, Velocity, Depth;
		Ref<RHI::Texture> Scene, SceneCopy, Shade, ShadeBlur;
		Ref<RHI::Texture> History[2];
		Ref<RHI::Texture> Bright[6];
		Ref<RHI::Texture> LogLuminance, Adapted[2];
		Ref<RHI::Texture> Flat[2];
		Ref<RHI::Texture> Mask, MaskDepth;
		Ref<RHI::Texture> Farthest[5];
		std::map<std::string, Ref<RHI::Texture>> Kept; // Those of passes from outside.
		int HistoryAt = 0;
		int AdaptedAt = 0;
		bool HasHistory = false;
		bool HasAdapted = false;
		uint32_t Frame = 0;
		mat4 ViewProjection = mat4(1.0f);
		mat4 PreviousViewProjection = mat4(1.0f);
		vec2 Jitter = vec2(0.0f);

		std::deque<SeenDepth> Coming;
		std::vector<float> Behind;
		uint32_t BehindWidth = 0;
		uint32_t BehindHeight = 0;
		mat4 BehindViewProjection = mat4(1.0f);

		RHI::Texture* Output() const;
		int OutputAt = 0;
	};

	class Frame;

	class API SceneRenderer
	{
	public:
		RenderStats Stats;

		explicit SceneRenderer(RHI::Device& device);
		~SceneRenderer();
		SceneRenderer(const SceneRenderer&) = delete;
		SceneRenderer& operator=(const SceneRenderer&) = delete;

		void Render(World::Scene& scene, ViewTargets& view, const ViewSetup& setup);
		void Prepare(bool wait = false);
		void Prepare(World::Scene& scene, bool wait = false);
		bool IsReady() const;
		void Finish();
		void Forget();
		void RefreshProbes();

		std::vector<World::EntityId> Pick(World::Scene& scene, const ViewSetup& setup, const RHI::Rect& area,
			bool alone = false);
		bool Shoot(World::Scene& scene, const ViewSetup& setup, std::vector<uint8_t>& pixels, RHI::Format& format);
		bool Thumbnail(const Assets::Library& library, const Assets::Asset& asset, uint32_t size,
			std::vector<uint8_t>& pixels);

		RHI::Device& Device();
		Render::Resources& Resources();
		const DrawScene& Layout() const;

	private:
		Scope<Frame> Self;
	};
}
