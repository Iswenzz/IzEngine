#include "SceneRendererImpl.hpp"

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

	static std::vector<VertexElement> LayoutOf(int kind)
	{
		if (kind == 0)
			return { { "POSITION", 0, Format::RG32F, 0 } };
		if (kind == 1)
			return { { "POSITION", 0, Format::RGB32F, 0 } };
		if (kind == 2)
			return { { "POSITION", 0, Format::RGB32F, offsetof(OverlayVertex, Position) },
				{ "TEXCOORD", 0, Format::RG32F, offsetof(OverlayVertex, Corner) },
				{ "COLOR", 0, Format::RGBA8, offsetof(OverlayVertex, Color) } };

		std::vector<VertexElement> layout = {
			{ "POSITION", 0, Format::RGB32F, offsetof(Assets::Vertex, Position) },
			{ "NORMAL", 0, Format::RGB32F, offsetof(Assets::Vertex, Normal) },
			{ "TEXCOORD", 0, Format::RG32F, offsetof(Assets::Vertex, UV) },
			{ "TEXCOORD", 1, Format::RG32F, offsetof(Assets::Vertex, UV2) },
			{ "COLOR", 0, Format::RGBA8, offsetof(Assets::Vertex, Color) },
		};
		for (uint32_t i = 0; i < 7; i++)
			layout.push_back({ "TEXCOORD", 2 + i, Format::RGBA32F, i * 16, 1, true });
		if (kind == 4)
			layout.push_back({ "COLOR", 1, Format::RGBA8, 0, 2 });
		return layout;
	}

	Program* SceneRenderer::Impl::Get(const std::string& file, const std::string& pixel,
		std::vector<ShaderMacro> macros, const std::string& vertex, int layout)
	{
		std::string key = std::format("{}|{}|{}|{}", file, vertex, pixel, layout);
		for (const ShaderMacro& macro : macros)
			key += '|' + macro.Name;

		const auto [it, fresh] = Programs.try_emplace(key);
		if (fresh)
		{
			ProgramDesc desc;
			desc.File = file;
			desc.Macros = std::move(macros);

			if (vertex.empty())
				desc.Compute = pixel;
			else
			{
				desc.Vertex = vertex;
				desc.Pixel = pixel;
				desc.Layout = LayoutOf(layout);
			}
			it->second = Card.CreateProgram(desc);
		}
		return it->second.get();
	}

	std::vector<ProgramDesc> SceneRenderer::Impl::Expected() const
	{
		std::vector<ProgramDesc> all;
		const auto add = [&](const char* file, std::vector<ShaderMacro> macros, const char* vertex, const char* pixel)
		{ all.push_back({ .File = file, .Vertex = vertex, .Pixel = pixel, .Macros = std::move(macros) }); };
		const auto screen = [&](const char* file, std::initializer_list<const char*> passes)
		{
			for (const char* pass : passes)
				add(file, { { pass } }, "ScreenVS", "PS");
		};
		if (Card.Caps.Compute)
			all.push_back({ .File = "Cluster.hlsl", .Compute = "CS" });
		else
			screen("Deferred.hlsl", { "PASS_LAMP" });

		screen("Deferred.hlsl", { "PASS_SCREEN" });
		add("Sky.hlsl", {}, "ScreenVS", "PS");
		screen("Occlusion.hlsl", { "PASS_GATHER", "PASS_BLUR" });
		screen("Probe.hlsl", { "PASS_RADIANCE", "PASS_IRRADIANCE" });
		screen("Post.hlsl",
			{ "PASS_COMPOSITE", "PASS_TAA", "PASS_BRIGHT", "PASS_DOWN", "PASS_UP", "PASS_LOGLUM", "PASS_ADAPT",
				"PASS_FARTHEST", "PASS_FXAA", "PASS_MIRROR", "PASS_OUTLINE" });

		for (const char* pass : { "PASS_GRID", "PASS_POINT" })
			add("Overlay.hlsl", { { pass } }, "VS", "PS");

		for (const Pass pass : { Pass::GBuffer, Pass::Forward, Pass::Depth, Pass::Id, Pass::Sky, Pass::Flat })
		{
			const bool shaded = pass == Pass::GBuffer || pass == Pass::Forward || pass == Pass::Sky;
			for (const bool cutout : { false, true })
			{
				const bool bare = pass == Pass::Depth && !cutout && Card.Api == Api::DX11;
				add("Surface.hlsl", SurfaceMacros(pass, false, cutout), "VS", bare ? "" : "PS");
				if (!shaded)
					continue;

				std::vector<ShaderMacro> baked = SurfaceMacros(pass, false, cutout);
				baked.push_back({ "BAKED_INSTANCE" });
				add("Surface.hlsl", std::move(baked), "VS", "PS");
			}
			if (pass != Pass::Sky)
				add("Surface.hlsl", SurfaceMacros(pass, true, false), "VS",
					pass == Pass::Depth && Card.Api == Api::DX11 ? "" : "PS");
		}
		add("Water.hlsl", {}, "VS", "PS");
		add("Decal.hlsl", {}, "VS", "PS");
		screen("Deferred.hlsl", { "PASS_VIEW" });
		return all;
	}

	void SceneRenderer::Impl::Prepare()
	{
		const auto wanted = CreateRef<const std::vector<ProgramDesc>>(Expected());
		const auto next = CreateRef<std::atomic<size_t>>(0);

		for (uint32_t i = 0; i < std::clamp(std::thread::hardware_concurrency() / 4, 1u, 4u); i++)
		{
			Preparing.emplace_back(
				[wanted, next, api = Card.Api](const std::stop_token& stop)
				{
					for (size_t at = (*next)++; at < wanted->size() && !stop.stop_requested(); at = (*next)++)
						Shaders::Prepare((*wanted)[at], api);
				});
		}
	}

	Program* SceneRenderer::Impl::Screen(const char* file, const char* pass)
	{
		return Get(file, "PS", { { pass } });
	}

	Ref<RHI::Texture> SceneRenderer::Impl::Target(const char* name, Format format, uint32_t width, uint32_t height,
		uint32_t mips, uint32_t use, TextureKind kind, uint32_t layers)
	{
		return Card.CreateTexture({ .Name = name,
			.Kind = kind,
			.Format = format,
			.Width = std::max(width, 1u),
			.Height = std::max(height, 1u),
			.Layers = layers,
			.Mips = mips,
			.Use = use });
	}

	void SceneRenderer::Impl::CreateFixed()
	{
		const vec2 triangle[] = { { -1.0f, 1.0f }, { -1.0f, -3.0f }, { 3.0f, 1.0f } };
		Triangle =
			Card.CreateBuffer({ .Name = "Triangle", .Size = sizeof(triangle), .Stride = sizeof(vec2) }, triangle);
		const vec2 quad[] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, -1.0f }, { 1.0f, 1.0f },
			{ -1.0f, 1.0f } };
		Quad = Card.CreateBuffer({ .Name = "Quad", .Size = sizeof(quad), .Stride = sizeof(vec2) }, quad);

		std::vector<vec3> corners;
		for (int i = 0; i < 8; i++)
			corners.emplace_back(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f);

		const uint32_t sides[] = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2,
			4, 6, 1, 3, 5, 3, 7, 5 };
		Cube = Card.CreateBuffer({ .Name = "Cube", .Size = 8 * sizeof(vec3), .Stride = sizeof(vec3) }, corners.data());
		CubeIndices =
			Card.CreateBuffer({ .Name = "Cube", .Kind = BufferKind::Index, .Size = sizeof(sides), .Stride = 4 }, sides);

		SunShadow =
			Target("Sun shadows", Format::Depth32F, ShadowSize, ShadowSize, 1, TextureUse_Sampled | TextureUse_Depth);
		const bool compute = Card.Caps.Compute;
		if (compute)
		{
			LocalShadow = Target("Lamp shadows", Format::Depth32F, LocalShadowSize, LocalShadowSize, 1,
				TextureUse_Sampled | TextureUse_Depth);
			LightBuffer = Card.CreateBuffer({ .Name = "Lights",
				.Kind = BufferKind::Structured,
				.Size = MaxLights * sizeof(GpuLight),
				.Stride = sizeof(vec4),
				.Dynamic = true });
			ClusterBuffer = Card.CreateBuffer({ .Name = "Clusters",
				.Kind = BufferKind::Structured,
				.Size = ClustersX * ClustersY * ClustersZ * (LightsPerCluster + 1) * 4,
				.Stride = 4,
				.Storage = true });
			ShadowBuffer = Card.CreateBuffer({ .Name = "Lamp shadows",
				.Kind = BufferKind::Structured,
				.Size = MaxShadowTiles * sizeof(ShadowTile),
				.Stride = sizeof(vec4),
				.Dynamic = true });
			ProbeBuffer = Card.CreateBuffer({ .Name = "Probes",
				.Kind = BufferKind::Structured,
				.Size = MaxProbes * 3 * sizeof(vec4),
				.Stride = sizeof(vec4),
				.Dynamic = true });
		}
		constexpr uint32_t use = TextureUse_Sampled | TextureUse_Target;
		Captured = Target("Captured", Format::RGBA16F, ProbeSize, ProbeSize, FormatInfo::MipCount(ProbeSize, ProbeSize),
			use | TextureUse_AutoMips, TextureKind::Cube);
		Radiance = Target("Radiance", Format::RGBA16F, ProbeSize, ProbeSize, ProbeMips, use,
			compute ? TextureKind::CubeArray : TextureKind::Cube, compute ? MaxProbes + 1 : 1);
		Irradiance = Target("Irradiance", Format::RGBA16F, IrradianceSize, IrradianceSize, 1, use,
			compute ? TextureKind::CubeArray : TextureKind::Cube, compute ? MaxProbes + 1 : 1);
	}

	// A DX9 card that was taken away has forgotten every picture drawn into a texture.
	void SceneRenderer::Impl::Restore()
	{
		if (Generation == Card.Generation)
			return;

		Generation = Card.Generation;
		SkyKey.clear();
		ProbesStale = true;
		SunDrawn.Whole = false;
		LampsDrawn.Whole = false;
	}

	void SceneRenderer::Impl::Resize(ViewTargets& view, uint32_t width, uint32_t height)
	{
		if (view.Width == width && view.Height == height && view.Color)
		{
			if (view.Generation != Card.Generation)
			{
				view.HasHistory = view.HasAdapted = false;
				view.Behind.clear();
				view.Coming.clear();
			}
			view.Generation = Card.Generation;
			return;
		}
		view = {};
		view.Width = width;
		view.Height = height;
		view.Generation = Card.Generation;

		// Cards that insist on equally deep targets get the deepest format for all four.
		const bool mixed = Card.Caps.MixedTargets;
		view.Color = Target("Color", mixed ? Format::RGBA8 : Format::RGBA16F, width, height);
		view.Normal = Target("Normal", mixed ? Format::RGB10A2 : Format::RGBA16F, width, height);
		view.Surface = Target("Surface", mixed ? Format::RGBA8 : Format::RGBA16F, width, height);
		view.Light = Target("Light", Format::RGBA16F, width, height);

		if (Card.Caps.Compute)
			view.Velocity = Target("Velocity", Format::RG16F, width, height);

		view.Depth = Target("Depth", Format::Depth32F, width, height, 1, TextureUse_Sampled | TextureUse_Depth);
		view.Scene = Target("Scene", Format::RGBA16F, width, height);
		view.Flat[0] = Target("Picture", Format::RGBA8, width, height);
		view.Flat[1] = Target("Picture", Format::RGBA8, width, height);
	}

	static float Halton(uint32_t index, uint32_t base)
	{
		float result = 0.0f;
		for (float part = 1.0f / static_cast<float>(base); index; index /= base, part /= static_cast<float>(base))
			result += part * static_cast<float>(index % base);
		return result;
	}

	vec3 SceneRenderer::Impl::SafeDirection(const vec3& direction)
	{
		const float length = glm::length(direction);
		return length > 1e-6f && std::isfinite(length) ? direction / length : vec3(0.0f, 1.0f, 0.0f);
	}

	void SceneRenderer::Impl::Fill(World::Scene& scene, ViewTargets& view, const ViewSetup& setup)
	{
		static const World::EnvironmentComponent plain;
		const World::EnvironmentComponent* found = scene.Environment();
		const World::EnvironmentComponent& env = found && found->Enabled ? *found : plain;

		SunCasts = env.SunShadows;
		const Camera& camera = setup.Camera;
		const auto width = static_cast<float>(view.Width);
		const auto height = static_cast<float>(view.Height);

		const bool temporal = setup.Settings.Smooth == AntiAliasing::TAA && view.Velocity && !setup.Capture
			&& setup.Settings.Mode == ViewMode::Lit;
		view.Jitter = vec2(0.0f);
		if (temporal)
			view.Jitter = (vec2(Halton(view.Frame % 8 + 1, 2), Halton(view.Frame % 8 + 1, 3)) - 0.5f) * 2.0f
				/ vec2(width, height);

		const mat4 viewMatrix = camera.View();
		mat4 projection = camera.Projection(width / height);
		const mat4 steady = projection * viewMatrix;

		view.PreviousViewProjection = view.HasHistory ? view.ViewProjection : steady;
		view.ViewProjection = steady;
		projection[2][0] -= view.Jitter.x;
		projection[2][1] -= view.Jitter.y;

		const mat4 jittered = projection * viewMatrix;

		FrameConstants& f = Frame;
		f = {};
		f.ViewProjection = glm::transpose(jittered);
		f.InverseViewProjection = glm::transpose(glm::inverse(jittered));
		f.PreviousViewProjection = glm::transpose(view.PreviousViewProjection);
		f.View = glm::transpose(viewMatrix);
		f.Projection = glm::transpose(projection);
		f.Eye = vec4(camera.Position, setup.Time);
		f.Resolution = vec4(width, height, 1.0f / width, 1.0f / height);
		f.Options = vec4(camera.Near, camera.Far, setup.Settings.IgnoreBake ? 1.0f : 0.0f, setup.Capture ? 1.0f : 0.0f);
		f.Sun = vec4(SafeDirection(env.SunDirection), env.SunIntensity);
		f.SunColor = vec4(env.SunColor, 0.0f);
		f.AmbientSky = vec4(env.AmbientColor * env.AmbientIntensity, env.SkyLight);
		f.AmbientGround = vec4(env.AmbientColor * env.AmbientIntensity, 0.0f);
		f.FogColor = vec4(env.FogColor, 1.6f / std::max(env.FogEnd - env.FogStart, 1.0f));
		f.FogTop = vec4(env.FogTopColor, env.FogStart);
		f.FogShape = vec4(env.FogHeight, env.FogFalloff, env.Fog && setup.Settings.Fog ? 1.0f : 0.0f, 0.0f);

		const bool cube = env.Sky == static_cast<int>(World::SkyKind::Cube) && setup.Settings.SkyMap;
		f.Horizon = vec4(env.HorizonColor,
			cube													 ? 1.0f
				: env.Sky == static_cast<int>(World::SkyKind::Color) ? 2.0f
																	 : 0.0f);
		f.Zenith = vec4(env.ZenithColor, env.SkyIntensity);
		f.SkyTint = vec4(env.SkyTint, glm::radians(env.SkyRotation));
		f.Water = vec4(env.WaterColor, env.WaterLevel);
		f.Jitter = vec4(view.Jitter, view.Jitter == vec2(0.0f) ? 0.0f : static_cast<float>(view.Frame % 32), 0.0f);
		f.Shadow =
			vec4(1.0f / static_cast<float>(ShadowSize), 0.0f, env.Clouds ? 1.0f : 0.0f, static_cast<float>(ProbeMips));
		f.Clusters = vec4(ClustersX, ClustersY, ClustersZ, 0.0f);

		const float scale = static_cast<float>(ClustersZ) / std::log(ClusterFar / 0.5f);
		f.ClusterShape = vec4(scale, -std::log(0.5f) * scale, env.AmbientIntensity, 0.0f);
	}

	void SceneRenderer::Impl::SendFrame()
	{
		Card.SetConstants(0, &Frame, sizeof(Frame));
	}

	void SceneRenderer::Impl::Render(World::Scene& scene, ViewTargets& view, const ViewSetup& setup)
	{
		CurrentScene = &scene;
		Restore();
		Resize(view, std::max(setup.Width, 1u), std::max(setup.Height, 1u));
		Layout.Sync(scene);

		for (Drawable& drawable : Layout.Drawables)
		{
			if (drawable.Bent.empty())
				continue;

			const auto size = static_cast<uint32_t>(drawable.Bent.size() * sizeof(Assets::Vertex));
			if (!drawable.BentBuffer)
				drawable.BentBuffer = Card.CreateBuffer({ .Name = drawable.Mesh->Name,
					.Kind = BufferKind::Vertex,
					.Size = size,
					.Stride = sizeof(Assets::Vertex),
					.Dynamic = true });
			if (drawable.BentBuffer)
				Card.UpdateBuffer(*drawable.BentBuffer, drawable.Bent.data(), size);
		}
		Fill(scene, view, setup);
		CaptureProbes(scene, setup);
		SendFrame();
		UpdateSky(scene, setup);

		const RenderSettings& settings = setup.Settings;
		Cull(view, setup, view.ViewProjection);

		if (settings.Mode == ViewMode::Wireframe)
		{
			const TargetView target = { view.Flat[0].get() };
			const TargetView depth = { view.Depth.get() };

			Card.SetTargets({ &target, 1 }, depth);
			Card.ClearColor(0, vec4(0.05f, 0.055f, 0.065f, 1.0f));
			Card.ClearDepth(0.0f);
			InstanceData.clear();

			const std::vector<Range> ranges = Collect([](const Batch& batch) { return !batch.Sky && !batch.Collision; },
				[](const Drawable& drawable) { return drawable.Visible; });
			SendInstances();
			FlatColor = vec4(0.62f, 0.72f, 0.82f, 1.0f);
			FlatHides = false;
			DrawRanges(ranges, Pass::Flat, { .Cull = CullMode::None, .Wireframe = true });
			view.OutputAt = 0;
			DrawOverlays(view, setup, scene);
			view.Frame++;
			return;
		}
		Card.BeginTimer("Sun shadows");
		DrawSunShadows(setup);
		Card.EndTimer();
		GatherLights(scene, setup);
		Card.BeginTimer("Lamp shadows");
		DrawLocalShadows();
		Card.EndTimer();
		SendFrame();
		Card.BeginTimer("Sort lights");
		SortLights();
		Card.EndTimer();

		InstanceData.clear();
		const auto visible = [](const Drawable& drawable) { return drawable.Visible; };
		const std::vector<Range> solid = Collect([](const Batch& batch)
			{ return !batch.Transparent && !batch.Decal && !batch.Sky && !batch.Collision; }, visible);
		const std::vector<Range> flush = Collect([](const Batch& batch)
			{ return !batch.Transparent && batch.Decal && !batch.Sky && !batch.Collision; }, visible);
		const std::vector<Range> skies = Collect([](const Batch& batch) { return batch.Sky; },
			[](const Drawable& drawable) { return drawable.Shown; });
		const std::vector<Range> clear = CollectSorted(setup.Camera.Position);

		SendInstances();

		Card.BeginTimer("Surfaces");
		std::vector<TargetView> targets = { { view.Color.get() }, { view.Normal.get() }, { view.Surface.get() },
			{ view.Light.get() } };
		if (view.Velocity)
			targets.push_back({ view.Velocity.get() });

		Card.SetTargets(targets, { view.Depth.get() });
		Card.ClearDepth(0.0f);

		if (view.Velocity)
			Card.ClearColor(4, vec4(0.0f));

		DrawRanges(solid, Pass::GBuffer, {});
		DrawRanges(flush, Pass::GBuffer, {});
		Card.EndTimer();

		if (settings.HideBehind && !setup.Capture)
			KeepDepth(view);
		if (settings.Decals)
			DrawDecals(scene, view);

		const bool occlusion = settings.Occlusion && !setup.Capture;
		if (occlusion)
		{
			Card.BeginTimer("Occlusion");
			DrawOcclusion(view);
			Card.EndTimer();
			Frame.FogShape.w = 2.0f;
			SendFrame();
		}
		const Sampler exact = { Filter::Point, Address::Clamp, Address::Clamp };
		const auto stored = [&]
		{
			Card.SetTexture(0, view.Color.get(), exact);
			Card.SetTexture(1, view.Normal.get(), exact);
			Card.SetTexture(2, view.Surface.get(), exact);
			Card.SetTexture(3, view.Light.get(), exact);
			Card.SetTexture(4, view.Depth.get(), exact);
			Card.SetTexture(5, occlusion ? view.Shade.get() : Assets.White(),
				{ Filter::Linear, Address::Clamp, Address::Clamp });
		};

		if (settings.Mode != ViewMode::Lit && settings.Mode != ViewMode::Collision)
		{
			const TargetView target = { view.Flat[0].get() };
			Card.SetTargets({ &target, 1 });
			stored();

			PassConstants options;
			static constexpr float kinds[] = { 0.0f, 0.0f, 0.0f, 5.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 7.0f, 6.0f, 0.0f };

			options.Option[0].x = kinds[static_cast<int>(settings.Mode)];
			Card.SetConstants(1, &options, sizeof(options));
			DrawScreen(Screen("Deferred.hlsl", "PASS_VIEW"), ScreenState());
			view.OutputAt = 0;
			DrawOverlays(view, setup, scene);
			view.Frame++;
			return;
		}
		Card.BeginTimer("Lighting");
		const TargetView lit = { view.Scene.get() };
		Card.SetTargets({ &lit, 1 });
		stored();
		BindLighting();
		DrawScreen(Screen("Deferred.hlsl", "PASS_SCREEN"), ScreenState());

		if (!Card.Caps.Compute)
			DrawLamps(view);

		Card.EndTimer();

		Card.BeginTimer("Sky");
		DrawSkyBehind(scene, lit, { view.Depth.get() }, true);

		if (!skies.empty())
		{
			BindLighting();
			DrawRanges(skies, Pass::Sky, { .Cull = CullMode::None, .DepthWrite = false });
		}
		Card.EndTimer();
		RunPasses(scene, view, setup, PassStage::AfterOpaque, view.Scene.get());

		const World::EnvironmentComponent* env = scene.Environment();
		if (env && env->Enabled && env->Water && settings.Water)
		{
			Card.BeginTimer("Water");
			DrawWater(view);
			Card.EndTimer();
		}
		if (!clear.empty())
		{
			Card.BeginTimer("Transparent");
			Card.SetTexture(4, nullptr);
			Card.SetTargets({ &lit, 1 }, { view.Depth.get() });
			BindLighting();
			DrawRanges(clear, Pass::Forward, { .DepthWrite = false });
			Card.EndTimer();
		}
		if (settings.Collision || settings.Mode == ViewMode::Collision)
			DrawCollision(view, settings.Mode == ViewMode::Collision ? 0.75f : 0.22f);

		RunPasses(scene, view, setup, PassStage::AfterTransparent, view.Scene.get());

		if (!setup.Capture && !settings.Raw)
		{
			Finish(view, setup, scene);
			DrawOverlays(view, setup, scene);
		}
		view.HasHistory = true;
		view.Frame++;
	}

	void SceneRenderer::Impl::Finish(ViewTargets& view, const ViewSetup& setup, World::Scene& scene)
	{
		static const World::EnvironmentComponent plain;
		const World::EnvironmentComponent* found = scene.Environment();
		const World::EnvironmentComponent& env = found && found->Enabled ? *found : plain;
		const RenderSettings& settings = setup.Settings;
		const Sampler exact = { Filter::Point, Address::Clamp, Address::Clamp };
		const Sampler smooth = { Filter::Linear, Address::Clamp, Address::Clamp };
		PassConstants options;
		const auto pass =
			[&](RHI::Texture* target, const char* name, BlendMode blend = BlendMode::Opaque, uint32_t mip = 0)
		{
			const TargetView view = { target, mip };
			Card.SetTargets({ &view, 1 });
			Card.SetConstants(1, &options, sizeof(options));
			DrawScreen(Screen("Post.hlsl", name), ScreenState(blend));
		};
		for (uint32_t i = 0; i < 4; i++)
			Card.SetTexture(i, nullptr);

		RHI::Texture* picture = view.Scene.get();
		if (settings.Smooth == AntiAliasing::TAA && view.Velocity)
		{
			Card.BeginTimer("Smoothing");
			if (!view.History[0])
			{
				view.History[0] = Target("History", Format::RGBA16F, view.Width, view.Height);
				view.History[1] = Target("History", Format::RGBA16F, view.Width, view.Height);
				view.HasHistory = false;
			}
			const int next = 1 - view.HistoryAt;
			options.Option[0] = vec4(view.HasHistory ? 1.0f : 0.0f, view.HasHistory ? 0.0f : 1.0f, 0.0f, 0.0f);
			Card.SetTexture(0, picture, exact);
			Card.SetTexture(1, view.History[view.HistoryAt].get(), smooth);
			Card.SetTexture(2, view.Velocity.get(), exact);
			Card.SetTexture(3, view.Depth.get(), exact);
			pass(view.History[next].get(), "PASS_TAA");
			view.HistoryAt = next;
			picture = view.History[next].get();
			Card.EndTimer();
		}
		Card.BeginTimer("Post");
		if (env.AutoExposure)
		{
			if (!view.LogLuminance)
			{
				view.LogLuminance = Target("Luminance", Format::R16F, 256, 256, 9,
					TextureUse_Sampled | TextureUse_Target | TextureUse_AutoMips);
				view.Adapted[0] = Target("Adapted", Format::R16F, 1, 1);
				view.Adapted[1] = Target("Adapted", Format::R16F, 1, 1);
			}
			Card.SetTexture(0, picture, smooth);
			pass(view.LogLuminance.get(), "PASS_LOGLUM");
			Card.SetTargets({});
			Card.GenerateMips(*view.LogLuminance);

			const int next = 1 - view.AdaptedAt;
			options.Option[0] = vec4(setup.Delta, 8.0f, view.HasAdapted ? 1.0f : 0.0f, 0.0f);
			Card.SetTexture(0, view.LogLuminance.get(), smooth);
			Card.SetTexture(1, view.Adapted[view.AdaptedAt].get(), exact);
			pass(view.Adapted[next].get(), "PASS_ADAPT");
			view.AdaptedAt = next;
			view.HasAdapted = true;
		}
		RHI::Texture* bloom = Assets.Black();
		if (settings.Bloom && settings.BloomIntensity > 0.0f)
		{
			uint32_t width = view.Width;
			uint32_t height = view.Height;
			RHI::Texture* source = picture;
			size_t used = 0;

			for (; used < std::size(view.Bright) && std::min(width, height) > 8; used++)
			{
				const vec2 texel = 1.0f / vec2(static_cast<float>(width), static_cast<float>(height));
				width = std::max(width / 2, 1u);
				height = std::max(height / 2, 1u);

				if (!view.Bright[used])
					view.Bright[used] = Target("Bloom", Format::RGBA16F, width, height);

				Card.SetTexture(0, nullptr);
				options.Option[0] = used ? vec4(texel, 0.0f, 0.0f) : vec4(settings.BloomThreshold, texel, 0.0f);

				const TargetView target = { view.Bright[used].get() };
				Card.SetTargets({ &target, 1 });
				Card.SetTexture(0, source, smooth);
				pass(view.Bright[used].get(), used ? "PASS_DOWN" : "PASS_BRIGHT");
				source = view.Bright[used].get();
			}
			for (size_t i = used; i-- > 1;)
			{
				const TextureDesc& from = view.Bright[i]->Desc;
				options.Option[0] =
					vec4(1.0f / static_cast<float>(from.Width), 1.0f / static_cast<float>(from.Height), 0.0f, 0.0f);
				Card.SetTexture(0, nullptr);

				const TargetView target = { view.Bright[i - 1].get() };
				Card.SetTargets({ &target, 1 });
				Card.SetTexture(0, view.Bright[i].get(), smooth);
				pass(view.Bright[i - 1].get(), "PASS_UP", BlendMode::Additive);
			}
			if (used)
				bloom = view.Bright[0].get();
		}
		options.Option[0] = vec4(settings.BloomIntensity, env.Exposure, env.Vignette, settings.ToneMap ? 1.0f : 0.0f);
		options.Option[1] = vec4(env.Tint, env.AutoExposure ? 1.0f : 0.0f);
		options.Option[2] = vec4(env.Brightness, env.Contrast, env.Saturation, env.Hue);
		options.Option[3] = vec4(settings.Dither ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
		Card.SetTexture(0, picture, exact);
		Card.SetTexture(1, bloom, smooth);
		Card.SetTexture(2, env.AutoExposure ? view.Adapted[view.AdaptedAt].get() : Assets.White(), exact);
		pass(view.Flat[0].get(), "PASS_COMPOSITE");
		view.OutputAt = 0;

		if (settings.Smooth == AntiAliasing::FXAA || (settings.Smooth == AntiAliasing::TAA && !view.Velocity))
		{
			Card.SetTexture(0, view.Flat[0].get(), smooth);
			pass(view.Flat[1].get(), "PASS_FXAA");
			view.OutputAt = 1;
		}
		Card.SetTexture(0, nullptr);
		Card.SetTexture(1, nullptr);
		Card.EndTimer();
	}

	SceneRenderer::SceneRenderer(RHI::Device& device) : Self(CreateScope<Impl>(device))
	{
		Self->Stats = &Stats;
		Self->CreateFixed();
	}

	SceneRenderer::~SceneRenderer()
	{
		for (std::jthread& thread : Self->Preparing)
			thread.request_stop();
	}

	void SceneRenderer::Prepare(bool wait)
	{
		if (Self->Preparing.empty())
			Self->Prepare();
		if (!wait)
			return;

		for (std::jthread& thread : Self->Preparing)
		{
			if (thread.joinable())
				thread.join();
		}
		Self->Preparing.clear();
	}

	RHI::Device& SceneRenderer::Device()
	{
		return Self->Card;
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
		Stats.DrawCalls = Self->Card.Stats.DrawCalls;
		Stats.Triangles = Self->Card.Stats.Triangles;
	}

	bool SceneRenderer::IsReady() const
	{
		return !Self->Missing && Self->Assets.IsIdle();
	}

	void SceneRenderer::Finish()
	{
		Self->Assets.Finish();
	}

	// Needed before the scene goes away, or a plugin's assets do.
	void SceneRenderer::Forget()
	{
		Self->Layout.Clear();
		Self->CurrentScene = nullptr;
		Self->SkyKey.clear();
		Self->ProbeSlots.clear();
		Self->ProbesStale = true;
		Self->SunDrawn.Whole = false;
		Self->LampsDrawn.Whole = false;
	}

	void SceneRenderer::RefreshProbes()
	{
		Self->ProbesStale = true;
	}
}
