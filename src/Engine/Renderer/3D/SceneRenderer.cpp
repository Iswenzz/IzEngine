#include "Frame.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"

namespace IzEngine::RHI
{
	extern const EmbeddedShader Embedded3DShaders[];
	extern const size_t Embedded3DShaderCount;
}

namespace IzEngine::Render
{
	using namespace RHI;

	static const bool ShadersAdded = Shaders::Embed(Embedded3DShaders, Embedded3DShaderCount);

	RHI::Texture* ViewTargets::Output() const
	{
		return Flat[OutputAt].get();
	}

	std::span<const Property> RenderSettings::Describe()
	{
		using S = RenderSettings;
		static const std::vector<Property> properties = {
			{ .Name = "Mode",
				.Group = "View",
				.Type = PropertyType::Choice,
				.Access = [](void* object) -> void* { return &static_cast<S*>(object)->Mode; },
				.Options = { "Lit", "Unlit", "Wireframe", "Baked light", "Color", "Normal", "Roughness", "Metallic",
					"Occlusion", "Reflectance", "Depth", "Collision" } },
			{ .Name = "Smooth",
				.Group = "View",
				.Type = PropertyType::Choice,
				.Access = [](void* object) -> void* { return &static_cast<S*>(object)->Smooth; },
				.Options = { "Off", "FXAA", "TAA" } },
			{ .Name = "Shadows", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::Shadows> },
			{ .Name = "Occlusion", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::Occlusion> },
			{ .Name = "Bloom", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::Bloom> },
			{ .Name = "Fog", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::Fog> },
			{ .Name = "Water", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::Water> },
			{ .Name = "Decals", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::Decals> },
			{ .Name = "SkyMap", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::SkyMap> },
			{ .Name = "Collision", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::Collision> },
			{ .Name = "Effects", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::Effects> },
			{ .Name = "Grid", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::Grid> },
			{ .Name = "IgnoreBake",
				.Group = "View",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&S::IgnoreBake>,
				.Help = "Lights every surface here instead of showing the game's own light" },
			{ .Name = "Raw",
				.Group = "View",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&S::Raw>,
				.Help = "The light as it is, before any curve, grade or glow" },
			{ .Name = "ToneMap", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::ToneMap> },
			{ .Name = "Dither", .Group = "View", .Type = PropertyType::Bool, .Access = AccessMember<&S::Dither> },
			{ .Name = "ShadowDistance",
				.Group = "Quality",
				.Access = AccessMember<&S::ShadowDistance>,
				.Min = 10.0f,
				.Max = 5000.0f },
			{ .Name = "BloomIntensity", .Group = "Quality", .Access = AccessMember<&S::BloomIntensity>, .Max = 2.0f },
			{ .Name = "BloomThreshold", .Group = "Quality", .Access = AccessMember<&S::BloomThreshold>, .Max = 20.0f },
			{ .Name = "HideBehind",
				.Group = "Quality",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&S::HideBehind>,
				.Help = "Skips what stands behind something else" },
		};
		return properties;
	}

	SceneRenderer::SceneRenderer(RHI::Device& device) : Self(CreateScope<Frame>(device))
	{
		Self->Stats = &Stats;
	}

	SceneRenderer::~SceneRenderer() = default;

	// Compiles aside what most scenes are drawn with, so that nothing waits for it later.
	void SceneRenderer::Prepare(bool wait)
	{
		if (Self->Preparing.empty())
			Self->Prepare();
		if (wait)
			Self->FinishPreparing();
	}

	// The same with all this scene asks for: its pipeline, its lighting and its materials' own shaders.
	void SceneRenderer::Prepare(World::Scene& scene, bool wait)
	{
		Self->StopPreparing();
		Self->LookAt(scene);
		Self->Prepare();
		if (wait)
			Self->FinishPreparing();
	}

	RHI::Device& SceneRenderer::Device()
	{
		return Self->Device;
	}

	Render::Resources& SceneRenderer::Resources()
	{
		return Self->Assets;
	}

	const DrawScene& SceneRenderer::Layout() const
	{
		return Self->Layout;
	}

	// The caller brackets it with the device's frame.
	void SceneRenderer::Render(World::Scene& scene, ViewTargets& view, const ViewSetup& setup)
	{
		Self->Missing = false;
		Self->Assets.Pump();
		Self->Render(scene, view, setup);
		if (RHI::Texture* picture = view.Output(); picture && setup.Finish && !setup.Capture && !setup.Settings.Raw)
			setup.Finish(*picture);
		Stats.DrawCalls = Self->Device.Stats.DrawCalls;
		Stats.Triangles = Self->Device.Stats.Triangles;
	}

	bool SceneRenderer::IsReady() const
	{
		return !Self->Missing && Self->Assets.IsIdle();
	}

	void SceneRenderer::Finish()
	{
		Self->Assets.Finish();
	}

	void SceneRenderer::Forget()
	{
		Self->Forget();
	}

	void SceneRenderer::RefreshProbes()
	{
		Self->ProbesStale = true;
	}
}
