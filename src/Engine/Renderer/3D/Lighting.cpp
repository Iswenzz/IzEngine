#include "Frame.hpp"

namespace IzEngine::Render
{
	using namespace RHI;

	// Draws those that are out of date, and tells the lighting of them.
	void Frame::DrawSunShadows()
	{
		const ViewSetup& setup = *Setup;
		const vec3 sun = vec3(Constants.Sun);
		if (!setup.Settings.Shadows || !Environment->SunShadows || Constants.Sun.w <= 0.0f
			|| !(Layout.AnyLit || setup.Settings.IgnoreBake) || !Assets::BoundsMath::Valid(Layout.Box))
			return;

		const Camera& camera = setup.Camera;
		const float aspect = Constants.Resolution.x / Constants.Resolution.y;
		const float tangent = std::tan(glm::radians(camera.FieldOfView) * 0.5f);
		const float reach = std::min(setup.Settings.ShadowDistance, camera.Far);
		const int count = 4;
		const float nearest = std::max(camera.Near, 0.5f);

		vec3 side =
			std::abs(sun.y) < 0.99f ? glm::normalize(glm::cross(vec3(0.0f, 1.0f, 0.0f), sun)) : vec3(1.0f, 0.0f, 0.0f);
		const vec3 up = glm::cross(sun, side);
		const mat3 turn = glm::transpose(mat3(side, up, sun));

		// Along the sun the box holds the whole scene, so nothing that could cast is left out.
		float low = FLT_MAX;
		float high = -FLT_MAX;

		for (int i = 0; i < 8; i++)
		{
			const vec3 corner(i & 1 ? Layout.Box.Max.x : Layout.Box.Min.x, i & 2 ? Layout.Box.Max.y : Layout.Box.Min.y,
				i & 4 ? Layout.Box.Max.z : Layout.Box.Min.z);
			const float depth = glm::dot(sun, corner);

			low = std::min(low, depth);
			high = std::max(high, depth);
		}
		const float range = std::max(high - low, 1.0f) * 1.02f;

		mat4 matrices[4];
		vec4 sizes[4];
		float begin = 0.0f;

		for (int i = 0; i < count; i++)
		{
			const float part = static_cast<float>(i + 1) / static_cast<float>(count);
			const float even = nearest + (reach - nearest) * part;
			const float grown = nearest * std::pow(reach / nearest, part);
			const float end = glm::mix(even, grown, 0.8f);

			// A ball around this piece of the view: its size never changes, so edges do not crawl when turning.
			const float spread = tangent * tangent * (1.0f + aspect * aspect);
			float middle = 0.5f * (begin + end) * (1.0f + spread);

			middle = std::min(middle, end);
			const float radius = std::sqrt(std::max((end - middle) * (end - middle) + end * end * spread,
				(middle - begin) * (middle - begin) + begin * begin * spread));
			const vec3 center = camera.Position + camera.Forward() * middle;

			const float texel = radius * 2.0f / (static_cast<float>(ShadowSize) * 0.5f);
			vec3 local = turn * center;

			local.x = std::floor(local.x / texel) * texel;
			local.y = std::floor(local.y / texel) * texel;

			// To the unit box: right, down, and one where the sun is.
			mat4 matrix(0.0f);
			for (int column = 0; column < 3; column++)
			{
				matrix[column][0] = turn[column][0] / (radius * 2.0f);
				matrix[column][1] = -turn[column][1] / (radius * 2.0f);
				matrix[column][2] = turn[column][2] / range;
			}
			matrix[3] = vec4(0.5f - local.x / (radius * 2.0f), 0.5f + local.y / (radius * 2.0f),
				(range * 0.01f - low) / range, 1.0f);
			matrices[i] = matrix;

			// The sun's half degree blurs an edge by five centimetres ten metres on, never sharper than the map can show.
			const float soft =
				std::clamp(0.05f / (radius * 2.0f), 1.5f / (ShadowSize * 0.5f), 8.0f / (ShadowSize * 0.5f));
			sizes[i] = vec4(texel, soft, radius, 0.0f);
			begin = end * 0.95f;
		}
		if (!SunDrawn.Whole || SunDrawn.Revision != Layout.Revision || !std::ranges::equal(matrices, SunDrawn.Cascades))
			DrawCascades(matrices);

		Constants.SunColor.w = 1.0f;
		Constants.Shadow.y = static_cast<float>(count);

		for (int i = 0; i < count; i++)
		{
			Constants.Cascades[i] = glm::transpose(matrices[i]);
			Constants.CascadeSizes[i] = sizes[i];
		}
	}

	static bool IsAnimated(const MeshRange& range)
	{
		const Assets::Material& look = *range.Group->Material;
		if (range.Group->Shader && range.Group->Shader->Part->Moving)
			return true;
		return range.Group->Cutout && (look.Scroll != vec2(0.0f) || (look.Frames.size() > 1 && look.FrameTime > 0.0f));
	}

	void Frame::DrawCascades(std::span<const mat4, 4> matrices)
	{
		const TargetView depth = { SunShadow.get() };
		Device.SetTexture(8, nullptr);
		Device.SetTargets({}, depth);
		Device.ClearDepth(0.0f);

		const FrameConstants kept = Constants;
		const bool missing = std::exchange(Missing, false);
		bool animated = false;

		for (int i = 0; i < 4; i++)
		{
			mat4 toClip(1.0f);
			toClip[0][0] = 2.0f;
			toClip[1][1] = -2.0f;
			toClip[3] = vec4(-1.0f, 1.0f, 0.0f, 1.0f);

			const mat4 draw = toClip * matrices[i];
			Constants.ViewProjection = glm::transpose(draw);
			SendConstants();

			Frustum frustum = Frustum::FromMatrix(draw);

			// What stands nearer the sun than the box still casts into it.
			frustum.Count = 4;
			StartSet(*Scratch);

			const MeshList list = Collect([](const Batch& batch)
				{ return !batch.Transparent && !batch.Decal && !batch.Collision && !batch.Sky && batch.CastShadow; },
				[&](const Drawable& drawable)
				{ return drawable.Shown && drawable.CastShadow && !drawable.Collision && frustum.Holds(drawable.Box); },
				Scratch);
			animated |= std::ranges::any_of(list.Ranges, IsAnimated);

			const int half = static_cast<int>(ShadowSize) / 2;
			Device.SetViewport({ i % 2 * half, i / 2 * half, half, half });
			Device.SetScissor({ i % 2 * half, i / 2 * half, half, half });
			DrawMeshes(list, MeshPass::Depth,
				{ .Scissor = true, .DepthClamp = true, .DepthBias = -2, .SlopeBias = -1.5f });
		}
		Constants = kept;
		std::ranges::copy(matrices, SunDrawn.Cascades);
		SunDrawn.Revision = Layout.Revision;
		SunDrawn.Whole = !Missing && !animated && Assets.IsIdle();
		Missing |= missing;
	}

	// The lamps that light something in view, the ones that matter most first.
	void Frame::GatherLights(bool shadows)
	{
		const ViewSetup& setup = *Setup;
		Lights.clear();
		Tiles.clear();

		if (!Layout.AnyLit && !setup.Settings.IgnoreBake)
			return;

		struct Choice
		{
			float Weight;
			GpuLight Light;
			bool Casts;
			bool Spot;
		};
		std::vector<Choice> choices;
		const Frustum frustum = Frustum::FromMatrix(glm::transpose(Constants.ViewProjection));

		for (World::Component* component : Scene->Of(World::LightComponent::TypeName))
		{
			const auto& light = *static_cast<World::LightComponent*>(component->Object());
			if (!light.Enabled || light.Intensity <= 0.0f || !component->Owner->IsShown())
				continue;

			const mat4& world = component->Owner->World();
			const vec3 position = vec3(world[3]);
			const float range = std::max(light.Range, 0.01f);
			const bool sun = light.Kind == static_cast<int>(World::LightKind::Directional);

			if (!sun && !frustum.Holds({ position - range, position + range }))
				continue;

			const vec3 direction = SafeDirection(-vec3(world[2]));
			const vec3 toEye = position - setup.Camera.Position;
			Choice choice;

			choice.Weight = sun ? FLT_MAX : light.Intensity / std::max(glm::dot(toEye, toEye), 0.04f);
			choice.Spot = light.Kind == static_cast<int>(World::LightKind::Spot);
			choice.Casts = light.CastShadow && !sun;
			choice.Light.Place = vec4(position, range);
			choice.Light.Color = vec4(glm::pow(glm::max(light.Color, vec3(0.0f)), vec3(2.2f)) * light.Intensity, 0.0f);

			const float outer =
				choice.Spot ? std::cos(glm::radians(std::clamp(light.OuterAngle, 0.1f, 179.0f) * 0.5f)) : 0.0f;
			const float inner = choice.Spot
				? std::cos(glm::radians(std::clamp(light.InnerAngle, 0.0f, light.OuterAngle - 0.05f) * 0.5f))
				: 0.0f;

			choice.Light.Cone = vec4(direction, outer);
			choice.Light.More = vec4(inner, light.Windowed ? 1.0f : 0.0f, sun ? 1.0f : 0.0f, -1.0f);
			choices.push_back(choice);
		}
		const size_t most = Device.Caps.Compute ? MaxLights : MaxLamps;
		std::ranges::stable_sort(choices, std::greater<>(), &Choice::Weight);
		choices.resize(std::min(choices.size(), most));

		for (Choice& choice : choices)
		{
			const uint32_t faces = choice.Spot ? 1 : 6;
			if (shadows && choice.Casts && setup.Settings.Shadows && LocalShadow && !InsideProbe
				&& Tiles.size() + faces <= MaxShadowTiles)
			{
				choice.Light.More.w = static_cast<float>(Tiles.size());
				const vec3 position = vec3(choice.Light.Place);
				const float range = choice.Light.Place.w;
				static constexpr vec3 forwards[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 },
					{ 0, 0, -1 } };

				for (uint32_t face = 0; face < faces; face++)
				{
					Camera camera;
					camera.Position = position;
					camera.LookAt(position + (choice.Spot ? vec3(choice.Light.Cone) : forwards[face]));

					// A little wider than needed, so soft edges find neighbours across a face's border.
					camera.FieldOfView = choice.Spot
						? std::min(glm::degrees(std::acos(choice.Light.Cone.w)) * 2.0f + 2.0f, 170.0f)
						: 92.0f;
					camera.Near = std::clamp(range * 0.002f, 0.02f, 0.5f);
					camera.Far = range;

					ShadowTile tile;
					tile.Matrix = glm::transpose(camera.Projection(1.0f) * camera.View());
					const float tangent = std::tan(glm::radians(camera.FieldOfView) * 0.5f);
					const float pixels = static_cast<float>(LocalShadowSize / LocalTiles);

					tile.Info = vec4(tangent * 2.0f / pixels, 2.0f / pixels, 1e-5f, choice.Spot ? 0.0f : 1.0f);
					const auto index = static_cast<uint32_t>(Tiles.size());
					tile.Rect =
						vec4(static_cast<float>(index % LocalTiles), static_cast<float>(index / LocalTiles), 1.0f, 1.0f)
						/ static_cast<float>(LocalTiles);
					Tiles.push_back(tile);
				}
			}
			Lights.push_back(choice.Light);
		}
		Stats->Lights = static_cast<uint32_t>(Lights.size());
		Constants.Clusters.w = static_cast<float>(Lights.size());
	}

	std::span<const GpuLight> Frame::Lamps() const
	{
		return Lights;
	}

	void Frame::DrawLampShadows()
	{
		if (Tiles.empty()
			|| (LampsDrawn.Whole && LampsDrawn.Revision == Layout.Revision
				&& std::ranges::equal(Tiles, LampsDrawn.Tiles, {}, &ShadowTile::Matrix)))
			return;

		const TargetView depth = { LocalShadow.get() };
		Device.SetTexture(9, nullptr, { Filter::Shadow });
		Device.SetTargets({}, depth);
		Device.ClearDepth(0.0f);

		const FrameConstants kept = Constants;
		const bool missing = std::exchange(Missing, false);
		bool animated = false;

		LampsDrawn.Tiles.clear();
		for (size_t i = 0; i < Tiles.size(); i++)
		{
			LampsDrawn.Tiles.push_back(Tiles[i].Matrix);
			Constants.ViewProjection = Tiles[i].Matrix;
			SendConstants();

			const Frustum frustum = Frustum::FromMatrix(glm::transpose(Tiles[i].Matrix));
			StartSet(*Scratch);
			const MeshList list = Collect([](const Batch& batch)
				{ return !batch.Transparent && !batch.Decal && !batch.Collision && !batch.Sky && batch.CastShadow; },
				[&](const Drawable& drawable)
				{ return drawable.Shown && drawable.CastShadow && !drawable.Collision && frustum.Holds(drawable.Box); },
				Scratch);
			animated |= std::ranges::any_of(list.Ranges, IsAnimated);

			constexpr int size = LocalShadowSize / LocalTiles;
			const Rect rect = { static_cast<int>(i % LocalTiles) * size, static_cast<int>(i / LocalTiles) * size, size,
				size };

			Device.SetViewport(rect);
			Device.SetScissor(rect);
			DrawMeshes(list, MeshPass::Depth, { .Scissor = true, .DepthBias = -4, .SlopeBias = -2.0f });
		}
		Constants = kept;
		Device.UpdateBuffer(*ShadowBuffer, Tiles.data(), static_cast<uint32_t>(Tiles.size() * sizeof(ShadowTile)));
		LampsDrawn.Revision = Layout.Revision;
		LampsDrawn.Whole = !Missing && !animated && Assets.IsIdle();
		Missing |= missing;
	}

	// Into the blocks the view is cut into, so that a pixel only looks at the lamps near it.
	void Frame::SortLights()
	{
		if (!Device.Caps.Compute || Lights.empty())
			return;

		static const ProgramDesc sort = { .File = "Cluster.hlsl", .Compute = "CS" };
		Device.UpdateBuffer(*LightBuffer, Lights.data(), static_cast<uint32_t>(Lights.size() * sizeof(GpuLight)));
		Device.SetProgram(Program(sort));
		Device.SetBuffer(0, LightBuffer.get());
		Device.SetStorage(0, ClusterBuffer.get());
		Device.Dispatch(ClustersX / 8, (ClustersY + 7) / 8, ClustersZ / 4);
		Device.SetStorage(0, static_cast<RHI::Buffer*>(nullptr));
		Device.SetBuffer(0, nullptr);
	}

	// Everywhere, or with a depth where nothing stands before it.
	void Frame::DrawSky(const TargetView& color, const TargetView& depth)
	{
		RHI::Texture* cube = nullptr;
		if (Constants.Horizon.w == 1.0f)
		{
			const Ref<Assets::Texture> texture = Scene->Library.FindTexture(Environment->SkyMap);
			cube = texture && texture->Shape == TextureKind::Cube ? Assets.Find(texture) : nullptr;
			Missing |= texture && !cube;

			if (!cube)
			{
				Constants.Horizon.w = 0.0f;
				SendConstants();
			}
			else
			{
				// A probe's picture is far smaller than the sky's, and would miss most of what is in it.
				const float level = std::log2(static_cast<float>(texture->Width) / static_cast<float>(ProbeSize));
				PassConstants options;
				options.Option[0] = vec4(texture->Linear ? 1.0f : 0.0f,
					Constants.Options.w > 0.0f && texture->Linear ? std::max(level, 0.0f) : 0.0f, 0.0f, 0.0f);
				Device.SetConstants(1, &options, sizeof(options));
			}
		}
		Device.SetTargets({ &color, 1 }, depth);
		Device.SetTexture(0, cube, { Filter::Linear, Address::Clamp, Address::Clamp });
		Device.SetTexture(1, Assets.Clouds(), { Filter::Linear });

		RenderState state = ScreenState();
		state.DepthTest = depth.Texture != nullptr;
		DrawScreen(Screen("Sky.hlsl"), state);
	}

	static Camera FaceCamera(const vec3& position, uint32_t face)
	{
		// Cube space is left handed: its axes as the world sees them, x mirrored.
		static constexpr vec3 forwards[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 },
			{ 0, 0, -1 } };
		static constexpr vec3 ups[6] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 }, { 0, 1, 0 },
			{ 0, 1, 0 } };
		Camera camera;

		camera.Position = position;
		camera.FieldOfView = 90.0f;
		camera.LookAt(position + forwards[face], ups[face]);
		return camera;
	}

	static mat4 MirrorX(mat4 projection)
	{
		projection[0][0] = -projection[0][0];
		return projection;
	}

	void Frame::Convolve(uint32_t slot)
	{
		Device.SetTexture(0, nullptr);
		Device.GenerateMips(*Captured);

		for (uint32_t mip = 0; mip <= ProbeMips; mip++)
		{
			const bool matt = mip == ProbeMips;
			for (uint32_t face = 0; face < 6; face++)
			{
				const TargetView target = { matt ? Irradiance.get() : Radiance.get(), matt ? 0 : mip, slot * 6 + face };
				Device.SetTargets({ &target, 1 });
				PassConstants options;
				options.Option[0] =
					vec4(static_cast<float>(face), std::max(static_cast<float>(mip) / (ProbeMips - 1), 0.03f),
						static_cast<float>(ProbeSize), static_cast<float>(FormatInfo::MipCount(ProbeSize, ProbeSize)));
				Device.SetConstants(1, &options, sizeof(options));
				Device.SetTexture(0, Captured.get(), { Filter::Linear, Address::Clamp, Address::Clamp });
				DrawScreen(Screen("Probe.hlsl", matt ? "PASS_IRRADIANCE" : "PASS_RADIANCE"), ScreenState());
			}
		}
		Device.SetTexture(0, nullptr);
	}

	void Frame::UpdateSky()
	{
		if (Constants.AmbientSky.w <= 0.0f || InsideProbe)
			return;

		FrameConstants look = Constants;
		struct Key
		{
			vec4 Values[7];
			const void* Map;
			uint32_t Version;
		};
		Key key = { { look.Sun, look.SunColor, look.Horizon, look.Zenith, look.SkyTint, look.Shadow, vec4(0.0f) },
			nullptr, 0 };

		key.Values[0].w = key.Values[1].w = 0.0f;
		key.Values[5] = vec4(look.Shadow.z, 0.0f, 0.0f, 0.0f);

		if (look.Horizon.w == 1.0f)
		{
			const Ref<Assets::Texture> texture = Scene->Library.FindTexture(Environment->SkyMap);
			key.Map = texture ? Assets.Find(texture) : nullptr;
			key.Version = texture ? texture->Version : 0;
		}
		std::vector<uint8_t> bytes(sizeof(key));
		std::memcpy(bytes.data(), &key, sizeof(key));
		if (bytes == SkyKey)
			return;

		SkyKey = std::move(bytes);

		const FrameConstants kept = Constants;
		for (uint32_t face = 0; face < 6; face++)
		{
			const Camera camera = FaceCamera(vec3(0.0f), face);
			const mat4 matrix = MirrorX(camera.Projection(1.0f)) * camera.View();

			Constants = kept;
			Constants.Eye = vec4(0.0f, 0.0f, 0.0f, 0.0f);
			Constants.InverseViewProjection = glm::transpose(glm::inverse(matrix));
			Constants.Options.w = 1.0f;
			SendConstants();
			DrawSky({ Captured.get(), 0, face }, {});
		}
		Constants = kept;
		Convolve(0);
		SendConstants();
	}

	void Frame::CaptureProbes(World::Scene& scene, const ViewSetup& setup)
	{
		if (!Device.Caps.Compute || InsideProbe || setup.Capture)
			return;

		const std::vector<World::Component*>& probes = scene.Of(World::ProbeComponent::TypeName);
		ProbesStale |= !probes.empty() && ProbesLook != LookKey;
		if (ProbesStale && Assets.IsIdle())
		{
			if (!probes.empty())
				ProbesLook = LookKey;
			ProbeSlots.clear();
			const FrameConstants kept = Constants;
			ViewTargets* const view = View;
			InsideProbe = true;
			if (!ProbeView)
				ProbeView = CreateScope<ViewTargets>();

			for (World::Component* component : probes)
			{
				const auto slot = static_cast<uint32_t>(ProbeSlots.size() + 1);
				if (slot > MaxProbes)
					break;

				for (uint32_t face = 0; face < 6; face++)
				{
					ViewSetup look;
					look.Camera = FaceCamera(vec3(component->Owner->World()[3]), face);
					look.Settings = setup.Settings;
					look.Settings.Mode = ViewMode::Lit;
					look.Settings.Smooth = AntiAliasing::Off;
					look.Settings.Occlusion = false;
					look.Settings.HideBehind = false;
					look.Settings.Collision = look.Settings.Effects = look.Settings.Grid = false;
					look.Width = look.Height = ProbeSize;
					look.Time = setup.Time;
					look.Capture = true;
					Render(scene, *ProbeView, look);

					PassConstants options;

					// The rows run the right way already; only the columns have to turn round.
					options.Option[0] = vec4(-1.0f, 1.0f, 0.0f, 0.0f);
					Device.SetConstants(1, &options, sizeof(options));

					const TargetView target = { Captured.get(), 0, face };
					Device.SetTargets({ &target, 1 });
					Device.SetTexture(0, ProbeView->Scene.get(), Exact);
					DrawScreen(Screen("Post.hlsl", "PASS_MIRROR"), ScreenState());
				}
				Convolve(slot);
				ProbeSlots[component->Owner->Id] = slot;
			}
			InsideProbe = false;
			ProbesStale = !Assets.IsIdle();
			Constants = kept;
			View = view;
			Setup = &setup;
			SendConstants();
		}
		ProbeBoxes.clear();
		for (World::Component* component : probes)
		{
			const auto slot = ProbeSlots.find(component->Owner->Id);
			const auto& probe = *static_cast<World::ProbeComponent*>(component->Object());

			if (!probe.Enabled || !component->Owner->IsShown())
				continue;
			if (slot == ProbeSlots.end())
			{
				ProbesStale |= probes.size() <= MaxProbes;
				continue;
			}
			ProbeBoxes.emplace_back(vec3(component->Owner->World()[3]), std::max(probe.Falloff, 0.01f));
			ProbeBoxes.emplace_back(glm::max(probe.Extent, vec3(0.01f)), 0.0f);
			ProbeBoxes.emplace_back(probe.Intensity, static_cast<float>(slot->second), 0.0f, 0.0f);
		}
		Constants.AmbientGround.w = static_cast<float>(ProbeBoxes.size() / 3);
		if (!ProbeBoxes.empty())
			Device.UpdateBuffer(*ProbeBuffer, ProbeBoxes.data(),
				static_cast<uint32_t>(ProbeBoxes.size() * sizeof(vec4)));
	}

	// All that Lighting.hlsli reads, and a lamp for the pass that adds lamps one by one.
	void Frame::BindLighting(const GpuLight* lamp)
	{
		struct LightingConstants
		{
			GpuLight Lamp;
			vec4 Values[ConstantRegisters[3] - 4];
		};
		LightingConstants constants = {};
		if (lamp)
			constants.Lamp = *lamp;

		std::ranges::copy(LightingValues, constants.Values);
		if (lamp || !LightingValues.empty())
			Device.SetConstants(3, &constants,
				static_cast<uint32_t>(sizeof(GpuLight) + LightingValues.size() * sizeof(vec4)));
		if (lamp)
			return;

		Device.SetTexture(8, SunShadow.get(), { Filter::Shadow, Address::Clamp, Address::Clamp });
		if (Device.Caps.Compute)
		{
			Device.SetTexture(9, LocalShadow.get(), { Filter::Shadow, Address::Clamp, Address::Clamp });
			Device.SetBuffer(16, LightBuffer.get());
			Device.SetBuffer(17, ClusterBuffer.get());
			Device.SetBuffer(18, ShadowBuffer.get());
			Device.SetBuffer(19, ProbeBuffer.get());
		}
		Device.SetTexture(10, Radiance.get(), Smooth);
		Device.SetTexture(11, Irradiance.get(), Smooth);

		for (const ShownPart& model : Models)
		{
			if (!model.Textures.empty())
				Device.SetTexture(15, Find(model.Textures.front()), { Filter::Linear });
		}
	}
}
