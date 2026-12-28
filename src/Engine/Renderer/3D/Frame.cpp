#include "Frame.hpp"

#include "Passes/Passes.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Plugins/Registry.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"

namespace IzEngine::Render
{
	using namespace RHI;

	Frame::Frame(RHI::Device& device)
		: Device(device), Assets(device), Shared(CreateRef<InstanceSet>()), Scratch(CreateRef<InstanceSet>())
	{
		// The engine's own are added when they are first asked for, which must not be halfway through a frame.
		Pipelines::Find(Pipelines::Usual);
		Assets::ShaderParts::Names(Assets::PartSlot::Lighting);
		CreateFixed();
	}

	Frame::~Frame()
	{
		StopPreparing();
	}

	const RenderSettings& Frame::Settings() const
	{
		return Setup->Settings;
	}

	// One that will not compile with a game's own shaders in it is made without them.
	Program* Frame::Program(const ProgramDesc& desc)
	{
		std::string key =
			std::format("{}|{}|{}|{}|{}", desc.File, desc.Vertex, desc.Pixel, desc.Compute, desc.Layout.size());
		for (const ShaderMacro& macro : desc.Macros)
			key += '|' + macro.Name;
		for (const ShaderText& swap : desc.Swaps)
			key += std::format("|{:x}", std::hash<std::string>()(swap.Text));

		const auto [it, fresh] = Programs.try_emplace(key);
		if (!fresh)
			return it->second.get();

		Ref<RHI::Program> made = Device.CreateProgram(desc);
		if (!made && !desc.Swaps.empty())
		{
			Assets::ShaderParts::Blame(desc, Device.Api);
			ProgramDesc plain = desc;
			plain.Swaps.clear();
			std::erase_if(plain.Macros, [](const ShaderMacro& macro)
				{ return macro.Name.starts_with("PART_") || macro.Name == "LIGHT_MODELS"; });
			made = Device.CreateProgram(plain);
		}
		it->second = made;
		return made.get();
	}

	ProgramDesc Frame::ScreenDesc(const char* file, const char* pass)
	{
		ProgramDesc desc = { .File = file, .Vertex = "ScreenVS", .Pixel = "PS" };
		if (pass)
			desc.Macros.push_back({ pass });

		desc.Layout = { { "POSITION", 0, Format::RG32F, 0 } };
		return desc;
	}

	Program* Frame::Screen(const char* file, const char* pass)
	{
		const auto [it, fresh] = Screens.try_emplace({ file, pass });
		if (fresh)
			it->second = Program(ScreenDesc(file, pass));
		return it->second;
	}

	Ref<RHI::Texture> Frame::CreateTarget(const char* name, Format format, uint32_t width, uint32_t height,
		uint32_t mips, uint32_t use, TextureKind kind, uint32_t layers)
	{
		return Device.CreateTexture({ .Name = name,
			.Kind = kind,
			.Format = format,
			.Width = std::max(width, 1u),
			.Height = std::max(height, 1u),
			.Layers = layers,
			.Mips = mips,
			.Use = use });
	}

	// A picture of a pass's own, which stays with the view from frame to frame.
	RHI::Texture* Frame::Keep(const std::string& name, Format format, uint32_t width, uint32_t height)
	{
		Ref<RHI::Texture>& kept = View->Kept[name];
		if (!kept || kept->Desc.Format != format || kept->Desc.Width != std::max(width, 1u)
			|| kept->Desc.Height != std::max(height, 1u))
			kept = CreateTarget(name.c_str(), format, width, height);
		return kept.get();
	}

	// Hands a picture to the passes after this one, for the rest of the frame.
	void Frame::Give(std::string_view name, RHI::Texture* picture)
	{
		const auto it = std::ranges::find(Given, name, &std::pair<std::string_view, RHI::Texture*>::first);
		if (it != Given.end())
			it->second = picture;
		else
			Given.emplace_back(name, picture);
	}

	RHI::Texture* Frame::Get(std::string_view name, RHI::Texture* otherwise) const
	{
		const auto it = std::ranges::find(Given, name, &std::pair<std::string_view, RHI::Texture*>::first);
		return it != Given.end() && it->second ? it->second : otherwise;
	}

	// Where the frame's colours go: the picture that is shown, or the one to draw it anew into.
	RHI::Texture* Frame::Colors(bool next)
	{
		if (next)
			View->OutputAt = 1 - View->OutputAt;
		return View->Output();
	}

	// A texture of the scene, or nothing while it is still loading.
	RHI::Texture* Frame::Find(const std::string& texture)
	{
		if (texture.empty())
			return nullptr;

		const Ref<Assets::Texture> known = Scene->Library.FindTexture(texture);
		RHI::Texture* found = Assets.Find(known);

		Missing |= known && !found;
		return found;
	}

	void Frame::SetTarget(RHI::Texture* color, RHI::Texture* depth)
	{
		const TargetView target = { color };
		Device.SetTargets({ &target, color ? 1u : 0u }, { depth });
	}

	RenderState Frame::ScreenState(BlendMode blend)
	{
		return { .Cull = CullMode::None, .Blend = blend, .DepthTest = false, .DepthWrite = false };
	}

	void Frame::DrawScreen(RHI::Program* program, const RenderState& state)
	{
		if (!program)
			return;

		Device.SetProgram(program);
		Device.SetState(state);
		Device.SetTopology(Topology::Triangles);
		Device.SetVertexBuffer(1, nullptr);
		Device.SetVertexBuffer(2, nullptr);
		Device.SetVertexBuffer(0, Triangle.get());
		Device.Draw(3);
	}

	void Frame::SendConstants()
	{
		if (HasSent && std::memcmp(&Sent, &Constants, sizeof(Sent)) == 0)
			return;

		Device.SetConstants(0, &Constants, sizeof(Constants));
		Sent = Constants;
		HasSent = true;
	}

	// What is drawn at any time, whatever the pipeline, and what the pipelines draw.
	std::vector<ProgramDesc> Frame::Expected()
	{
		std::vector<ProgramDesc> all;
		for (const char* pass : { "PASS_RADIANCE", "PASS_IRRADIANCE" })
			all.push_back(ScreenDesc("Probe.hlsl", pass));

		all.push_back(ScreenDesc("Sky.hlsl"));
		all.push_back(ScreenDesc("Post.hlsl", "PASS_MIRROR"));
		if (Device.Caps.Compute)
			all.push_back({ .File = "Cluster.hlsl", .Compute = "CS" });

		for (const MeshPass pass : { MeshPass::Depth, MeshPass::Id, MeshPass::Flat })
			MeshPrograms(pass, all);
		const auto pipeline = [&](const std::string& name)
		{
			PassList list;
			if (const Pipeline* found = Pipelines::Find(name); found && found->Build)
				found->Build(list);
			for (const Scope<Pass>& pass : list.Passes)
				pass->Programs(*this, all);
		};
		pipeline(LookFrom ? LookFrom->Name : Pipelines::Usual);
		pipeline("Inspect");

		// The device compares the text, so what two passes share is only compiled once.
		return all;
	}

	// All of them hear of it before the first is waited for.
	void Frame::StopPreparing()
	{
		for (std::jthread& thread : Preparing)
			thread.request_stop();
		Preparing.clear();
	}

	void Frame::FinishPreparing()
	{
		for (std::jthread& thread : Preparing)
			thread.join();
		Preparing.clear();
	}

	// Learns how a scene is to look without drawing it.
	void Frame::LookAt(World::Scene& scene)
	{
		static const ViewSetup usual;
		Enter(scene);
		Setup = &usual;
		const Plan& plan = PlanFor(usual);
		Layout.Sync(scene);
		ResolveLook(*plan.From);
	}

	void Frame::Prepare()
	{
		ForgetOld();
		const auto wanted = CreateRef<const std::vector<ProgramDesc>>(Expected());
		const auto next = CreateRef<std::atomic<size_t>>(0);

		for (uint32_t i = 0; i < std::clamp(std::thread::hardware_concurrency() / 4, 1u, 4u); i++)
		{
			Preparing.emplace_back(
				[wanted, next, api = Device.Api](const std::stop_token& stop)
				{
					for (size_t at = (*next)++; at < wanted->size() && !stop.stop_requested(); at = (*next)++)
						Shaders::Prepare((*wanted)[at], api);
				});
		}
	}

	void Frame::CreateFixed()
	{
		const vec2 triangle[] = { { -1.0f, 1.0f }, { -1.0f, -3.0f }, { 3.0f, 1.0f } };
		Triangle =
			Device.CreateBuffer({ .Name = "Triangle", .Size = sizeof(triangle), .Stride = sizeof(vec2) }, triangle);

		SunShadow = CreateTarget("Sun shadows", Format::Depth32F, ShadowSize, ShadowSize, 1,
			TextureUse_Sampled | TextureUse_Depth);
		const bool compute = Device.Caps.Compute;
		if (compute)
		{
			LocalShadow = CreateTarget("Lamp shadows", Format::Depth32F, LocalShadowSize, LocalShadowSize, 1,
				TextureUse_Sampled | TextureUse_Depth);
			LightBuffer = Device.CreateBuffer({ .Name = "Lights",
				.Kind = BufferKind::Structured,
				.Size = MaxLights * sizeof(GpuLight),
				.Stride = sizeof(vec4),
				.Dynamic = true });
			ClusterBuffer = Device.CreateBuffer({ .Name = "Clusters",
				.Kind = BufferKind::Structured,
				.Size = ClustersX * ClustersY * ClustersZ * (LightsPerCluster + 1) * 4,
				.Stride = 4,
				.Storage = true });
			ShadowBuffer = Device.CreateBuffer({ .Name = "Lamp shadows",
				.Kind = BufferKind::Structured,
				.Size = MaxShadowTiles * sizeof(ShadowTile),
				.Stride = sizeof(vec4),
				.Dynamic = true });
			ProbeBuffer = Device.CreateBuffer({ .Name = "Probes",
				.Kind = BufferKind::Structured,
				.Size = MaxProbes * 3 * sizeof(vec4),
				.Stride = sizeof(vec4),
				.Dynamic = true });
		}
		constexpr uint32_t use = TextureUse_Sampled | TextureUse_Target;
		Captured = CreateTarget("Captured", Format::RGBA16F, ProbeSize, ProbeSize,
			FormatInfo::MipCount(ProbeSize, ProbeSize), use | TextureUse_AutoMips, TextureKind::Cube);
		Radiance = CreateTarget("Radiance", Format::RGBA16F, ProbeSize, ProbeSize, ProbeMips, use,
			compute ? TextureKind::CubeArray : TextureKind::Cube, compute ? MaxProbes + 1 : 1);
		Irradiance = CreateTarget("Irradiance", Format::RGBA16F, IrradianceSize, IrradianceSize, 1, use,
			compute ? TextureKind::CubeArray : TextureKind::Cube, compute ? MaxProbes + 1 : 1);
	}

	// A DX9 card that was taken away has forgotten every picture drawn into a texture.
	void Frame::Restore()
	{
		if (Generation == Device.Generation)
			return;

		Generation = Device.Generation;
		SkyKey.clear();
		ProbesStale = true;
		SunDrawn.Whole = false;
		LampsDrawn.Whole = false;
	}

	enum PictureBits : uint32_t
	{
		Picture_Color = 1,
		Picture_Normal = 2,
		Picture_Surface = 4,
		Picture_Light = 8,
		Picture_Velocity = 16,
		Picture_Depth = 32,
		Picture_Scene = 64,
	};

	static uint32_t PictureBit(const std::string& name)
	{
		static constexpr std::pair<std::string_view, uint32_t> bits[] = { { "Color", Picture_Color },
			{ "Normal", Picture_Normal }, { "Surface", Picture_Surface }, { "Light", Picture_Light },
			{ "Velocity", Picture_Velocity }, { "Depth", Picture_Depth }, { "Scene", Picture_Scene } };
		const auto it = std::ranges::find(bits, name, &std::pair<std::string_view, uint32_t>::first);
		return it != std::end(bits) ? it->second : 0;
	}

	void Frame::Resize(ViewTargets& view, uint32_t width, uint32_t height, uint32_t pictures)
	{
		if (view.Width != width || view.Height != height)
		{
			view = {};
			view.Width = width;
			view.Height = height;
		}
		else if (view.Generation != Device.Generation)
		{
			view.HasHistory = view.HasAdapted = false;
			view.Behind.clear();
			view.Coming.clear();
		}
		view.Generation = Device.Generation;

		// Cards that insist on equally deep targets get the deepest format for all four.
		const bool mixed = Device.Caps.MixedTargets;
		const auto need = [&](uint32_t bit, Ref<RHI::Texture>& picture, const char* name, Format format,
							  uint32_t use = TextureUse_Sampled | TextureUse_Target)
		{
			if ((pictures & bit) && !picture)
				picture = CreateTarget(name, format, width, height, 1, use);
		};
		need(Picture_Color, view.Color, "Color", mixed ? Format::RGBA8 : Format::RGBA16F);
		need(Picture_Normal, view.Normal, "Normal", mixed ? Format::RGB10A2 : Format::RGBA16F);
		need(Picture_Surface, view.Surface, "Surface", mixed ? Format::RGBA8 : Format::RGBA16F);
		need(Picture_Light, view.Light, "Light", Format::RGBA16F);

		if (Device.Caps.Compute)
			need(Picture_Velocity, view.Velocity, "Velocity", Format::RG16F);

		need(Picture_Depth, view.Depth, "Depth", Format::Depth32F, TextureUse_Sampled | TextureUse_Depth);
		need(Picture_Scene, view.Scene, "Scene", Format::RGBA16F);

		for (Ref<RHI::Texture>& flat : view.Flat)
		{
			if (!flat)
				flat = CreateTarget("Picture", Format::RGBA8, width, height);
		}
	}

	static float Halton(uint32_t index, uint32_t base)
	{
		float result = 0.0f;
		for (float part = 1.0f / static_cast<float>(base); index; index /= base, part /= static_cast<float>(base))
			result += part * static_cast<float>(index % base);
		return result;
	}

	vec3 Frame::SafeDirection(const vec3& direction)
	{
		const float length = glm::length(direction);
		return length > 1e-6f && std::isfinite(length) ? direction / length : vec3(0.0f, 1.0f, 0.0f);
	}

	void Frame::Enter(World::Scene& scene)
	{
		static const World::EnvironmentComponent plain;
		const World::EnvironmentComponent* found = scene.Environment();

		Scene = &scene;
		Environment = found && found->Enabled ? found : &plain;
	}

	void Frame::Fill(World::Scene& scene, ViewTargets& view, const ViewSetup& setup, bool shakes)
	{
		Enter(scene);
		View = &view;
		Setup = &setup;
		const World::EnvironmentComponent& env = *Environment;
		const Camera& camera = setup.Camera;
		const auto width = static_cast<float>(view.Width);
		const auto height = static_cast<float>(view.Height);

		const bool temporal = shakes && setup.Settings.Smooth == AntiAliasing::TAA && view.Velocity && !setup.Capture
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

		FrameConstants& f = Constants;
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
		f.Jitter = vec4(view.Jitter, view.Jitter == vec2(0.0f) ? 0.0f : static_cast<float>(view.Frame % 32),
			setup.Time - setup.Delta);
		f.Shadow =
			vec4(1.0f / static_cast<float>(ShadowSize), 0.0f, env.Clouds ? 1.0f : 0.0f, static_cast<float>(ProbeMips));
		f.Clusters = vec4(ClustersX, ClustersY, ClustersZ, 0.0f);

		const float scale = static_cast<float>(ClustersZ) / std::log(ClusterFar / 0.5f);
		f.ClusterShape = vec4(scale, -std::log(0.5f) * scale, env.AmbientIntensity, 0.0f);
	}

	static std::pair<std::string, bool> NameOf(const std::string& read)
	{
		return read.ends_with('?') ? std::pair(read.substr(0, read.size() - 1), true) : std::pair(read, false);
	}

	// Which passes the end of the frame needs, going back from it.
	static void MarkNeeded(std::vector<PlannedPass>& passes, const std::string& goal, bool PlannedPass::*mark)
	{
		std::set<std::string> wanted = { goal };
		for (PlannedPass& pass : passes | std::views::reverse)
		{
			const Pass& step = *pass.Step;
			if (!step.Writes.empty()
				&& std::ranges::none_of(step.Writes, [&](const std::string& name) { return wanted.contains(name); }))
				continue;

			pass.*mark = true;
			for (const std::string& read : step.Reads)
				wanted.insert(NameOf(read).first);
		}
	}

	Plan Frame::MakePlan(const Pipeline& pipeline)
	{
		PassList list;
		if (pipeline.Build)
			pipeline.Build(list);

		std::map<const Pass*, const PassAddition*> added;
		for (const Registered<PassAddition>& entry : Registry::All<PassAddition>())
		{
			const PassAddition& addition = *entry.Item;
			if (!addition.Make
				|| (addition.Pipeline.empty() ? !list.Find(addition.Of) : addition.Pipeline != pipeline.Name))
				continue;

			Scope<Pass> pass = addition.Make();
			if (!pass)
				continue;
			if (pass->Name.empty())
				pass->Name = addition.Name;

			added[pass.get()] = &addition;
			if (addition.Of.empty())
				list.Add(std::move(pass));
			else if (addition.Place == PassPlace::Before)
				list.Before(addition.Of, std::move(pass));
			else if (addition.Place == PassPlace::After)
				list.After(addition.Of, std::move(pass));
			else
				list.Replace(addition.Of, std::move(pass));
		}
		Plan plan;
		plan.From = &pipeline;
		std::set<std::string> written;

		for (Scope<Pass>& pass : list.Passes)
		{
			const auto absent = std::ranges::find_if(pass->Reads,
				[&](const std::string& read)
				{
					const auto [name, optional] = NameOf(read);
					return !optional && !written.contains(name);
				});
			if (absent != pass->Reads.end())
			{
				Log::WriteLine(Channel::Error,
					"Pipeline {}: {} reads {}, which nothing before it writes, and is left out", pipeline.Name,
					pass->Name, *absent);
				continue;
			}
			written.insert(pass->Writes.begin(), pass->Writes.end());
			const auto from = added.find(pass.get());
			plan.Passes.push_back({ std::move(pass), from != added.end() ? from->second : nullptr });
		}
		MarkNeeded(plan.Passes, "Scene", &PlannedPass::ForLight);
		MarkNeeded(plan.Passes, "Output", &PlannedPass::ForColors);

		for (const PlannedPass& pass : plan.Passes)
		{
			if (!pass.ForColors && !pass.ForLight)
				continue;
			for (const std::string& name : pass.Step->Writes)
				plan.Pictures |= PictureBit(name);

			plan.Shakes |= pass.Step->Shakes;
			plan.LampShadows |= std::ranges::contains(pass.Step->Writes, "Lamp shadows");
		}
		return plan;
	}

	// Lets go of every pass and shader part, some of which may be a plugin's.
	void Frame::ForgetLook()
	{
		Plans.clear();
		PlansFor = 0;
		LookFrom = nullptr;
		LookVersion = 0;
		SurfaceShown = nullptr;
		ToneShown = {};
		EffectsShown.clear();
		Models.clear();
		LightingText.clear();
		LightingValues.clear();
		SurfaceTexts.clear();
		for (Batch& batch : Layout.Batches)
			batch.Shader = nullptr;
	}

	void Frame::ForgetOld()
	{
		if (PlansFor == Registry::Version())
			return;

		ForgetLook();
		PlansFor = Registry::Version();
	}

	Plan& Frame::PlanFor(const ViewSetup& setup)
	{
		ForgetOld();
		const World::EnvironmentComponent* env = Scene->Environment();
		const ViewMode mode = setup.Settings.Mode;
		std::string name = mode == ViewMode::Wireframe			   ? "Wireframe"
			: mode != ViewMode::Lit && mode != ViewMode::Collision ? "Inspect"
			: env && env->Enabled && !env->Pipeline.empty()		   ? env->Pipeline
																   : Pipelines::Usual;
		const auto known = Plans.find(name);
		if (known != Plans.end())
			return known->second;

		const Pipeline* pipeline = Pipelines::Find(name);
		if (!pipeline)
		{
			Log::WriteLine(Channel::Warning, "There is no pipeline {}, so {} is used", name, Pipelines::Usual);
			pipeline = Pipelines::Find(Pipelines::Usual);
		}
		// Finding it may have registered the engine's own.
		PlansFor = Registry::Version();
		return Plans.emplace(name, MakePlan(*pipeline)).first->second;
	}

	void Frame::Run(Plan& plan)
	{
		const bool light = Setup->Capture || Settings().Raw;
		for (PlannedPass& pass : plan.Passes)
		{
			if (!(light ? pass.ForLight : pass.ForColors) || (pass.From && !pass.From->Enabled)
				|| (Setup->Capture && !pass.Step->InReflections) || !pass.Step->Wanted(*this))
				continue;

			SendConstants();
			Device.BeginTimer(pass.Step->Name);
			pass.Step->Draw(*this);
			Device.EndTimer();

			// One from outside may have left anything there.
			HasSent &= !pass.From;
		}
	}

	void Frame::SendBent()
	{
		for (Drawable& drawable : Layout.Drawables)
		{
			if (drawable.Bent.empty())
				continue;

			const auto size = static_cast<uint32_t>(drawable.Bent.size() * sizeof(Assets::Vertex));
			if (!drawable.BentBuffer)
				drawable.BentBuffer = Device.CreateBuffer({ .Name = drawable.Mesh->Name,
					.Kind = BufferKind::Vertex,
					.Size = size,
					.Stride = sizeof(Assets::Vertex),
					.Dynamic = true });
			if (drawable.BentBuffer)
				Device.UpdateBuffer(*drawable.BentBuffer, drawable.Bent.data(), size);
		}
	}

	void Frame::Render(World::Scene& scene, ViewTargets& view, const ViewSetup& setup)
	{
		Scene = &scene;
		Restore();
		Plan& plan = PlanFor(setup);
		Resize(view, std::max(setup.Width, 1u), std::max(setup.Height, 1u), plan.Pictures);
		Layout.Sync(scene);
		SendBent();
		HasSent = false;
		Fill(scene, view, setup, plan.Shakes);
		ResolveLook(*plan.From);
		CaptureProbes(scene, setup);
		SendConstants();
		UpdateSky();
		Cull(view, setup);
		GatherLights(plan.LampShadows);

		HasLists = false;
		Given.clear();
		Picture = view.Scene.get();
		view.OutputAt = 0;

		for (const auto& [name, picture] : { std::pair("Color", &view.Color), std::pair("Normal", &view.Normal),
				 std::pair("Surface", &view.Surface), std::pair("Light", &view.Light),
				 std::pair("Velocity", &view.Velocity), std::pair("Depth", &view.Depth) })
			Give(name, picture->get());

		Run(plan);
		view.HasHistory |= setup.Settings.Mode == ViewMode::Lit || setup.Settings.Mode == ViewMode::Collision;
		view.Frame++;
	}

	// Needed before the scene goes away, or a plugin's assets do.
	void Frame::Forget()
	{
		Layout.Clear();
		ForgetLook();
		Screens.clear();
		Lists = {};
		HasLists = false;
		Scene = nullptr;
		Environment = nullptr;
		SkyKey.clear();
		ProbeSlots.clear();
		ProbesStale = true;
		SunDrawn.Whole = false;
		LampsDrawn.Whole = false;
	}
}
