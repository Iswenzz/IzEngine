#include "Frame.hpp"

#include "Engine/Assets/Shapes.hpp"

namespace IzEngine::Render
{
	using namespace RHI;

	// Alone it is a frame of its own and waits for every mesh; else it is part of the caller's frame.
	std::vector<World::EntityId> SceneRenderer::Pick(World::Scene& scene, const ViewSetup& setup, const Rect& area,
		bool alone)
	{
		Frame& self = *Self;
		ViewTargets view;

		view.Width = std::max(setup.Width, 1u);
		view.Height = std::max(setup.Height, 1u);

		const Ref<RHI::Texture> color = self.CreateTarget("Pick", Format::RGBA8, view.Width, view.Height);
		const Ref<RHI::Texture> depth = self.CreateTarget("Pick", Format::Depth32F, view.Width, view.Height, 1,
			TextureUse_Sampled | TextureUse_Depth);

		if (!color || !depth)
			return {};
		if (alone)
			self.Device.BeginFrame();

		self.Scene = &scene;
		self.Layout.Sync(scene);

		ViewSetup steady = setup;
		steady.Settings.Smooth = AntiAliasing::Off;
		self.HasSent = false;
		self.Fill(scene, view, steady, false);
		self.ResolveLook(*self.PlanFor(steady).From);

		const Frustum frustum = Frustum::FromMatrix(view.ViewProjection);
		const MeshList list = self.Collect([](const Batch& batch) { return !batch.Sky && !batch.Collision; },
			[&](const Drawable& drawable) { return drawable.Shown && frustum.Holds(drawable.Box); });
		const TargetView target = { color.get() };
		const auto draw = [&]
		{
			self.Missing = false;
			self.Device.SetTargets({ &target, 1 }, { depth.get() });
			self.Device.ClearColor(0, vec4(0.0f));
			self.Device.ClearDepth(0.0f);
			self.Device.SetScissor(area);
			self.DrawMeshes(list, MeshPass::Id, { .Scissor = true });
		};
		draw();
		if (alone && self.Missing)
		{
			Finish();
			draw();
		}
		std::vector<uint8_t> pixels;
		const Ref<Readback> back = self.Device.Read(*color);

		if (alone)
			self.Device.EndFrame();
		if (!back || !back->Read(pixels, true))
			return {};

		std::unordered_map<uint32_t, uint32_t> counts;
		for (int y = std::max(area.Y, 0); y < std::min(area.Y + area.Height, static_cast<int>(view.Height)); y++)
		{
			for (int x = std::max(area.X, 0); x < std::min(area.X + area.Width, static_cast<int>(view.Width)); x++)
			{
				const uint8_t* p = &pixels[(static_cast<size_t>(y) * view.Width + static_cast<size_t>(x)) * 4];
				if (const uint32_t id = p[0] | p[1] << 8 | p[2] << 16)
					counts[id]++;
			}
		}
		std::vector<std::pair<uint32_t, uint32_t>> found(counts.begin(), counts.end());
		std::ranges::sort(found,
			[](const auto& a, const auto& b) { return std::tie(b.second, a.first) < std::tie(a.second, b.first); });
		std::vector<World::EntityId> out;
		for (const auto& [id, count] : found)
		{
			if (id <= self.Layout.Drawables.size() && !std::ranges::contains(out, self.Layout.Drawables[id - 1].Id))
				out.push_back(self.Layout.Drawables[id - 1].Id);
		}
		return out;
	}

	// RGBA8, or linear floats when the settings say Raw.
	bool SceneRenderer::Shoot(World::Scene& scene, const ViewSetup& setup, std::vector<uint8_t>& pixels, Format& format)
	{
		Frame& self = *Self;
		ViewTargets view;
		ViewSetup look = setup;

		// Nothing here may depend on how many frames came before.
		look.Settings.HideBehind = false;
		look.Delta = 1000.0f;

		const auto frame = [&]
		{
			self.Device.BeginFrame();
			Render(scene, view, look);
			self.Device.EndFrame();
		};
		for (int i = 0; i < 16; i++)
		{
			frame();
			if (IsReady() && !self.ProbesStale)
				break;

			Finish();
		}
		view.Frame = 0;
		view.HasHistory = view.HasAdapted = false;

		const int frames = look.Settings.Smooth == AntiAliasing::TAA ? 24 : 1;
		for (int i = 0; i < frames; i++)
			frame();

		RHI::Texture* picture = look.Settings.Raw || look.Capture ? view.Scene.get() : view.Output();
		const Ref<Readback> back = picture ? self.Device.Read(*picture) : nullptr;

		format = back ? back->Format : Format::Unknown;
		return back && back->Read(pixels, true);
	}

	bool SceneRenderer::Thumbnail(const Assets::Library& library, const Assets::Asset& asset, uint32_t size,
		std::vector<uint8_t>& pixels)
	{
		World::Scene stage;
		std::string mesh;
		std::string material;
		std::vector<std::string> looks;

		if (const auto* shown = dynamic_cast<const Assets::Mesh*>(&asset))
		{
			mesh = asset.Id;
			stage.Library.Add(library.FindMesh(asset.Id));

			for (const Assets::SubMesh& part : shown->Parts)
				looks.push_back(part.Material);
		}
		else if (dynamic_cast<const Assets::Material*>(&asset))
		{
			const Ref<Assets::Mesh> ball = Assets::Shapes::Sphere("ball", 0.5f, 32);
			stage.Library.Add(ball);
			mesh = ball->Id;
			material = asset.Id;
			looks.push_back(asset.Id);
		}
		else
			return false;

		for (const std::string& id : looks)
		{
			const Ref<Assets::Material> look = library.FindMaterial(id);
			if (!look || stage.Library.Contains(id))
				continue;

			stage.Library.Add(look);
			for (const std::string* map : { &look->ColorMap, &look->NormalMap, &look->SurfaceMap, &look->EmissiveMap,
					 &look->SecondMap, &look->MaskMap, &look->LightMap, &look->LayerMaps[0], &look->LayerMaps[1],
					 &look->LayerMaps[2], &look->LayerMaps[3] })
			{
				if (const Ref<Assets::Texture> texture = map->empty() ? nullptr : library.FindTexture(*map))
					stage.Library.Add(texture);
			}
			for (const nlohmann::json& value : look->Shader.Values)
			{
				if (const Ref<Assets::Texture> texture =
						value.is_string() ? library.FindTexture(value.get<std::string>()) : nullptr)
					stage.Library.Add(texture);
			}
		}
		World::Entity& entity = stage.Create("Shown");
		auto* component = entity.Add<World::MeshComponent>();

		component->Mesh = mesh;
		component->Material = material;

		auto* env = stage.Create("Light").Add<World::EnvironmentComponent>();
		env->Sky = static_cast<int>(World::SkyKind::Color);
		env->HorizonColor = vec3(0.035f, 0.038f, 0.045f);
		env->AmbientColor = vec3(0.45f);
		env->AmbientIntensity = 1.0f;
		env->SkyLight = 0.0f;
		stage.Changed(*entity.Find(World::MeshComponent::TypeName));

		ViewSetup setup;
		setup.Width = setup.Height = size;
		setup.Settings.Smooth = AntiAliasing::FXAA;
		setup.Settings.Occlusion = setup.Settings.Shadows = setup.Settings.Bloom = false;

		const Assets::Bounds box = stage.Bounds();
		const float radius = Assets::BoundsMath::Valid(box) ? std::max(Assets::BoundsMath::Radius(box), 1e-3f) : 1.0f;
		const vec3 center = Assets::BoundsMath::Valid(box) ? Assets::BoundsMath::Center(box) : vec3(0.0f);

		setup.Camera.FieldOfView = 30.0f;
		setup.Camera.Position =
			center + glm::normalize(vec3(0.7f, 0.5f, 0.8f)) * (radius / std::sin(glm::radians(15.0f)));
		setup.Camera.Near = radius * 0.01f;
		setup.Camera.Far = radius * 20.0f;
		setup.Camera.LookAt(center);

		// The open scene's layout and probes wait aside, or the next frame would have to build them anew.
		DrawScene kept;
		std::swap(kept, Self->Layout);
		std::unordered_map<World::EntityId, uint32_t> slots;
		std::swap(slots, Self->ProbeSlots);
		const bool stale = std::exchange(Self->ProbesStale, false);
		const RenderStats stats = Stats;
		Format format;
		const bool good = Shoot(stage, setup, pixels, format);

		std::swap(kept, Self->Layout);
		std::swap(slots, Self->ProbeSlots);
		Self->ProbesStale |= stale;
		Stats = stats;
		return good && format == Format::RGBA8;
	}
}
