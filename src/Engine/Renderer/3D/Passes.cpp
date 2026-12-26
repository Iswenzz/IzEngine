#include "SceneRendererImpl.hpp"

namespace IzEngine::Render
{
	using namespace RHI;

	void SceneRenderer::Impl::DrawScreen(Program* program, const RenderState& state)
	{
		if (!program)
			return;

		Card.SetProgram(program);
		Card.SetState(state);
		Card.SetTopology(Topology::Triangles);
		Card.SetVertexBuffer(1, nullptr);
		Card.SetVertexBuffer(2, nullptr);
		Card.SetVertexBuffer(0, Triangle.get());
		Card.Draw(3);
	}

	RenderState SceneRenderer::Impl::ScreenState(BlendMode blend)
	{
		return { .Cull = CullMode::None, .Blend = blend, .DepthTest = false, .DepthWrite = false };
	}

	void SceneRenderer::Impl::RunPasses(World::Scene& scene, ViewTargets& view, const ViewSetup& setup, PassStage stage,
		RHI::Texture* color)
	{
		if (setup.Capture)
			return;

		for (const Registered<RenderPass>& entry : Registry::All<RenderPass>())
		{
			if (!entry.Item->Enabled || entry.Item->Stage != stage)
				continue;

			const PassContext context = {
				.Device = Card,
				.Scene = scene,
				.Color = color,
				.Depth = view.Depth.get(),
				.View = setup.Camera.View(),
				.Projection = setup.Camera.Projection(static_cast<float>(view.Width) / static_cast<float>(view.Height)),
				.Eye = setup.Camera.Position,
				.Width = view.Width,
				.Height = view.Height,
				.Time = setup.Time,
			};
			Card.BeginTimer(entry.Item->Name);
			entry.Item->Draw(context);
			Card.EndTimer();
		}
		SendFrame();
	}

	void SceneRenderer::Impl::DrawDecals(World::Scene& scene, ViewTargets& view)
	{
		std::vector<std::pair<int, World::Component*>> decals;
		const Frustum frustum = Frustum::FromMatrix(view.ViewProjection);

		for (World::Component* component : scene.Of(World::DecalComponent::TypeName))
		{
			const auto& decal = *static_cast<World::DecalComponent*>(component->Object());
			const Assets::Bounds unit = { vec3(-0.5f), vec3(0.5f) };

			if (decal.Enabled && decal.Opacity > 0.0f && component->Owner->IsShown()
				&& frustum.Holds(Assets::BoundsMath::Transform(unit, component->Owner->World())))
				decals.emplace_back(decal.Sort, component);
		}
		if (decals.empty())
			return;

		std::ranges::stable_sort(decals, {}, &std::pair<int, World::Component*>::first);

		const Sampler exact = { Filter::Point, Address::Clamp, Address::Clamp };
		const TargetView target = { view.Color.get() };

		Card.SetTexture(1, nullptr);
		Card.SetTargets({ &target, 1 });
		Card.SetTexture(1, view.Depth.get(), exact);
		Card.SetTexture(2, view.Normal.get(), exact);
		Card.SetProgram(Get("Decal.hlsl", "PS", {}, "VS", 1));

		// The far sides, so it still shows with the camera inside the box.
		Card.SetState({ .Cull = CullMode::Front,
			.Blend = BlendMode::Decal,
			.DepthTest = false,
			.DepthWrite = false,
			.DepthClamp = true });
		Card.SetTopology(Topology::Triangles);
		Card.SetVertexBuffer(1, nullptr);
		Card.SetVertexBuffer(2, nullptr);
		Card.SetVertexBuffer(0, Cube.get());
		Card.SetIndexBuffer(CubeIndices.get());

		for (const auto& [sort, component] : decals)
		{
			const auto& decal = *static_cast<World::DecalComponent*>(component->Object());
			const Ref<Assets::Material> material = scene.Library.FindMaterial(decal.Material);
			const Ref<Assets::Texture> picture = material ? scene.Library.FindTexture(material->ColorMap) : nullptr;
			RHI::Texture* color = Assets.Find(picture);

			Missing |= picture && !color;
			if (!material || (picture && !color))
				continue;

			const mat4& world = component->Owner->World();
			PassConstants options;
			const mat4 rows = glm::transpose(world);
			const mat4 back = glm::transpose(glm::inverse(world));

			for (int i = 0; i < 4; i++)
			{
				options.Option[i] = rows[i];
				options.Option[4 + i] = back[i];
			}
			options.Option[8] = material->Color * vec4(1.0f, 1.0f, 1.0f, decal.Opacity);
			options.Option[9] = vec4(material->Scale, material->Offset);
			Card.SetConstants(1, &options, sizeof(options));
			Card.SetTexture(0, color ? color : Assets.White(),
				{ Filter::Linear, AddressOf(material->WrapU), AddressOf(material->WrapV) });
			Card.DrawIndexed(36);
		}
	}

	void SceneRenderer::Impl::DrawOcclusion(ViewTargets& view)
	{
		const uint32_t width = (view.Width + 1) / 2;
		const uint32_t height = (view.Height + 1) / 2;

		if (!view.Shade)
		{
			view.Shade = Target("Occlusion", Format::R16F, width, height);
			view.ShadeBlur = Target("Occlusion", Format::R16F, width, height);
		}
		PassConstants options;
		const float radius = std::clamp(
			Assets::BoundsMath::Valid(Layout.Box) ? Assets::BoundsMath::Radius(Layout.Box) * 0.01f : 1.0f, 0.5f, 5.0f);

		options.Option[0] = vec4(radius, 0.025f, 1.2f, 0.75f);
		options.Option[1] =
			vec4(1.0f / static_cast<float>(view.Width), 1.0f / static_cast<float>(view.Height), 0.0f, 0.0f);

		for (uint32_t i = 0; i < 16; i++)
		{
			const float up = (static_cast<float>(i) + 0.5f) / 16.0f;
			const float around = static_cast<float>(i) * 2.39996323f;
			const float flat = std::sqrt(1.0f - up * up);
			const float part = static_cast<float>(i * 7 % 16) / 16.0f;
			options.Option[2 + i] = vec4(
				vec3(std::cos(around) * flat, std::sin(around) * flat, up) * glm::mix(0.1f, 1.0f, part * part), 0.0f);
		}
		Card.SetConstants(1, &options, sizeof(options));
		const Sampler exact = { Filter::Point, Address::Clamp, Address::Clamp };
		const TargetView first = { view.ShadeBlur.get() };

		Card.SetTexture(5, nullptr);
		Card.SetTargets({ &first, 1 });
		Card.SetTexture(0, view.Depth.get(), exact);
		DrawScreen(Screen("Occlusion.hlsl", "PASS_GATHER"), ScreenState());

		const TargetView second = { view.Shade.get() };
		Card.SetTargets({ &second, 1 });
		options.Option[1] = vec4(1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height),
			options.Option[1].x, options.Option[1].y);
		Card.SetConstants(1, &options, sizeof(options));
		Card.SetTexture(0, view.Depth.get(), exact);
		Card.SetTexture(1, view.ShadeBlur.get(), exact);
		DrawScreen(Screen("Occlusion.hlsl", "PASS_BLUR"), ScreenState());
		Card.SetTexture(1, nullptr);
	}

	void SceneRenderer::Impl::DrawLamps(ViewTargets& view)
	{
		const mat4 matrix = glm::transpose(Frame.ViewProjection);
		RenderState state = ScreenState(BlendMode::Additive);

		state.Scissor = true;
		for (const GpuLight& lamp : Lamps)
		{
			vec2 low(-1.0f);
			vec2 high(1.0f);

			if (lamp.More.z < 0.5f)
			{
				vec2 least(FLT_MAX);
				vec2 most(-FLT_MAX);
				bool whole = false;

				for (int i = 0; i < 8 && !whole; i++)
				{
					const vec3 corner = vec3(lamp.Place)
						+ vec3(i & 1 ? 1.0f : -1.0f, i & 2 ? 1.0f : -1.0f, i & 4 ? 1.0f : -1.0f) * lamp.Place.w;
					const vec4 clip = matrix * vec4(corner, 1.0f);

					whole = clip.w <= 0.01f;
					least = glm::min(least, vec2(clip) / clip.w);
					most = glm::max(most, vec2(clip) / clip.w);
				}
				if (!whole)
				{
					low = glm::max(least, vec2(-1.0f));
					high = glm::min(most, vec2(1.0f));
				}
			}
			if (low.x >= high.x || low.y >= high.y)
				continue;

			const auto width = static_cast<float>(view.Width);
			const auto height = static_cast<float>(view.Height);
			const int x = static_cast<int>(std::floor((low.x * 0.5f + 0.5f) * width));
			const int y = static_cast<int>(std::floor((0.5f - high.y * 0.5f) * height));

			Card.SetScissor({ x, y, static_cast<int>(std::ceil((high.x * 0.5f + 0.5f) * width)) - x,
				static_cast<int>(std::ceil((0.5f - low.y * 0.5f) * height)) - y });
			Card.SetConstants(3, &lamp, sizeof(lamp));
			DrawScreen(Screen("Deferred.hlsl", "PASS_LAMP"), state);
		}
	}

	void SceneRenderer::Impl::DrawWater(ViewTargets& view)
	{
		if (!view.SceneCopy)
			view.SceneCopy = Target("Scene copy", Format::RGBA16F, view.Width, view.Height);
		if (!view.SceneCopy)
			return;

		Card.Copy(*view.SceneCopy, *view.Scene);
		const TargetView target = { view.Scene.get() };
		Card.SetTargets({ &target, 1 });
		const Sampler smooth = { Filter::Linear, Address::Clamp, Address::Clamp };
		Card.SetTexture(0, view.SceneCopy.get(), smooth);
		Card.SetTexture(1, view.Depth.get(), { Filter::Point, Address::Clamp, Address::Clamp });
		Card.SetTexture(2, Assets.Clouds(), { Filter::Anisotropic });

		PassConstants options;
		const float radius = Assets::BoundsMath::Valid(Layout.Box) ? Assets::BoundsMath::Radius(Layout.Box) : 0.0f;

		options.Option[0] = vec4(Frame.Eye.x, Frame.Eye.z, std::max(radius * 2.0f, 2000.0f), 0.0f);
		Card.SetConstants(1, &options, sizeof(options));
		Card.SetProgram(Get("Water.hlsl", "PS", {}, "VS"));
		Card.SetState(ScreenState());
		Card.SetTopology(Topology::Triangles);
		Card.SetVertexBuffer(1, nullptr);
		Card.SetVertexBuffer(2, nullptr);
		Card.SetVertexBuffer(0, Quad.get());
		Card.Draw(6);
		Card.SetTexture(1, nullptr);
	}

	void SceneRenderer::Impl::DrawCollision(ViewTargets& view, float strength)
	{
		InstanceData.clear();
		const std::vector<Range> ranges = Collect([](const Batch& batch) { return batch.Collision; },
			[](const Drawable& drawable) { return drawable.Visible; });
		if (ranges.empty())
			return;

		SendInstances();
		if (!view.MaskDepth)
			view.MaskDepth = Target("Mask depth", Format::Depth32F, view.Width, view.Height, 1,
				TextureUse_Sampled | TextureUse_Depth);

		const TargetView color = { view.Scene.get() };
		const TargetView depth = { view.MaskDepth.get() };

		FlatColor = vec4(0.12f, 0.50f, 0.70f, strength);
		FlatHides = true;
		Card.SetTexture(7, view.Depth.get(), { Filter::Point, Address::Clamp, Address::Clamp });
		Card.SetTargets({ &color, 1 }, depth);
		Card.ClearDepth(0.0f);
		DrawRanges(ranges, Pass::Flat, { .Cull = CullMode::None, .ColorMask = 0 });
		DrawRanges(ranges, Pass::Flat,
			{ .Cull = CullMode::None, .Depth = Compare::Equal, .Blend = BlendMode::Alpha, .DepthWrite = false });
		Card.SetTexture(7, nullptr);
	}

	static uint32_t Pack(const vec4& color)
	{
		const vec4 c = glm::clamp(color, vec4(0.0f), vec4(1.0f)) * 255.0f + 0.5f;
		return static_cast<uint32_t>(c.x) | static_cast<uint32_t>(c.y) << 8 | static_cast<uint32_t>(c.z) << 16
			| static_cast<uint32_t>(c.w) << 24;
	}

	void SceneRenderer::Impl::SendOverlay(const std::vector<OverlayVertex>& vertices, const char* pass,
		Topology topology, float hidden)
	{
		if (vertices.empty())
			return;

		const auto size = static_cast<uint32_t>(vertices.size() * sizeof(OverlayVertex));
		if (!OverlayBuffer || OverlayBuffer->Desc.Size < size)
			OverlayBuffer = Card.CreateBuffer({ .Name = "Overlay",
				.Kind = BufferKind::Vertex,
				.Size = std::max(size * 2, 1u << 16),
				.Stride = sizeof(OverlayVertex),
				.Dynamic = true });
		if (!OverlayBuffer)
			return;

		Card.UpdateBuffer(*OverlayBuffer, vertices.data(), size);
		PassConstants options;
		options.Option[0].x = hidden;
		Card.SetConstants(1, &options, sizeof(options));
		Card.SetProgram(Get("Overlay.hlsl", "PS", { { pass } }, "VS", 2));
		Card.SetState(ScreenState(BlendMode::Alpha));
		Card.SetTopology(topology);
		Card.SetVertexBuffer(1, nullptr);
		Card.SetVertexBuffer(2, nullptr);
		Card.SetVertexBuffer(0, OverlayBuffer.get());
		Card.Draw(static_cast<uint32_t>(vertices.size()));
		Card.SetTopology(Topology::Triangles);
	}

	void SceneRenderer::Impl::DrawOverlays(ViewTargets& view, const ViewSetup& setup, World::Scene& scene)
	{
		RHI::Texture* output = view.Output();

		// Without the shake that smooths the scene, or lines would shiver.
		Frame.ViewProjection = glm::transpose(view.ViewProjection);
		SendFrame();

		if (!setup.Selected.empty())
		{
			InstanceData.clear();
			const std::unordered_set<World::EntityId> chosen(setup.Selected.begin(), setup.Selected.end());
			const std::vector<Range> ranges = Collect([](const Batch& batch) { return !batch.Collision && !batch.Sky; },
				[&](const Drawable& drawable) { return drawable.Shown && chosen.contains(drawable.Id); });

			if (!ranges.empty())
			{
				SendInstances();
				if (!view.Mask)
					view.Mask = Target("Mask", Format::RGBA8, view.Width, view.Height);

				const TargetView mask = { view.Mask.get() };
				Card.SetTexture(0, nullptr);
				Card.SetTargets({ &mask, 1 });
				Card.ClearColor(0, vec4(0.0f));
				FlatColor = vec4(1.0f);
				FlatHides = false;
				DrawRanges(ranges, Pass::Flat, { .Cull = CullMode::None, .DepthTest = false, .DepthWrite = false });

				const TargetView target = { output };
				Card.SetTargets({ &target, 1 });
				PassConstants options;
				options.Option[0] = vec4(1.0f, 0.62f, 0.12f, 1.0f);
				options.Option[1] = vec4(2.0f, 0.0f, 0.0f, 0.0f);
				Card.SetConstants(1, &options, sizeof(options));
				Card.SetTexture(0, view.Mask.get(), { Filter::Linear, Address::Clamp, Address::Clamp });
				DrawScreen(Screen("Post.hlsl", "PASS_OUTLINE"), ScreenState(BlendMode::Alpha));
			}
		}
		const TargetView target = { output };
		Card.SetTexture(0, nullptr);
		Card.SetTargets({ &target, 1 });
		Card.SetTexture(0, view.Depth.get(), { Filter::Point, Address::Clamp, Address::Clamp });

		if (setup.Settings.Grid)
		{
			OverlayData.clear();
			const vec3 eye = setup.Camera.Position;
			static constexpr vec2 corners[] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };

			for (const vec2& corner : corners)
				OverlayData.push_back({ { eye.x + corner.x * 2000.0f, 0.0f, eye.z + corner.y * 2000.0f }, corner,
					Pack(vec4(0.6f, 0.62f, 0.66f, 1.0f)) });
			SendOverlay(OverlayData, "PASS_GRID", Topology::Triangles, 0.0f);
		}
		if (!setup.Lines.empty())
		{
			OverlayData.clear();
			for (const DebugLine& line : setup.Lines)
			{
				OverlayData.push_back({ line.From, vec2(0.0f), Pack(line.Color) });
				OverlayData.push_back({ line.To, vec2(0.0f), Pack(line.Color) });
			}
			SendOverlay(OverlayData, "PASS_LINE", Topology::Lines, 0.3f);
		}
		if (setup.Settings.Effects)
		{
			OverlayData.clear();
			const auto mark = [&](const vec3& at, const vec4& color)
			{
				static constexpr vec2 corners[] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
				for (const vec2& corner : corners)
					OverlayData.push_back({ at, corner, Pack(color) });
			};
			for (World::Component* component : scene.Of(World::EffectComponent::TypeName))
			{
				const auto& effect = *static_cast<World::EffectComponent*>(component->Object());
				if (component->Owner->IsShown())
					mark(vec3(component->Owner->World()[3]),
						effect.Kind == static_cast<int>(World::EffectKind::Loop) ? vec4(0.3f, 1.0f, 0.4f, 1.0f)
																				 : vec4(1.0f, 0.9f, 0.3f, 1.0f));
			}
			for (World::Component* component : scene.Of(World::SoundComponent::TypeName))
			{
				if (component->Owner->IsShown())
					mark(vec3(component->Owner->World()[3]), vec4(0.4f, 0.7f, 1.0f, 1.0f));
			}
			SendOverlay(OverlayData, "PASS_POINT", Topology::Triangles, 1.0f);
		}
		Card.SetTexture(0, nullptr);
		RunPasses(scene, view, setup, PassStage::AfterPost, output);
	}
}
