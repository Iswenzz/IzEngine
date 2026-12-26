#include "SceneRendererImpl.hpp"

namespace IzEngine::Render
{
	Address SceneRenderer::Impl::AddressOf(int wrap)
	{
		return wrap == static_cast<int>(Assets::Wrap::Clamp) ? Address::Clamp
			: wrap == static_cast<int>(Assets::Wrap::Mirror) ? Address::Mirror
															 : Address::Wrap;
	}

	std::vector<ShaderMacro> SceneRenderer::Impl::SurfaceMacros(Pass pass, bool terrain, bool cutout)
	{
		static constexpr const char* names[] = { "PASS_GBUFFER", "PASS_FORWARD", "PASS_DEPTH", "PASS_ID", "PASS_FLAT",
			"PASS_FORWARD" };
		std::vector<ShaderMacro> macros = { { names[static_cast<int>(pass)] } };

		if (pass == Pass::Sky)
			macros.push_back({ "SKY" });
		if (terrain)
			macros.push_back({ "TERRAIN" });
		if (cutout)
			macros.push_back({ "CUTOUT" });
		return macros;
	}

	void SceneRenderer::Impl::Bind(const Batch& batch, Pass pass)
	{
		const bool shaded = pass == Pass::GBuffer || pass == Pass::Forward || pass == Pass::Sky;
		const Assets::Material& m = *batch.Material;
		const World::Scene& scene = *CurrentScene;
		const auto find = [&](const std::string& id) -> RHI::Texture*
		{
			if (id.empty())
				return nullptr;

			const Ref<Assets::Texture> texture = scene.Library.FindTexture(id);
			RHI::Texture* found = Assets.Find(texture);

			Missing |= texture && !found;
			return found;
		};
		const Sampler look = { m.PointSampled ? Filter::PointMagnify : Filter::Anisotropic, AddressOf(m.WrapU),
			AddressOf(m.WrapV) };
		const float time = Frame.Eye.w;

		MaterialConstants c;
		c.Tint = m.Color;
		c.Emissive = vec4(m.Emissive, m.AlphaCutoff);
		c.Surface = vec4(m.Metallic, m.Roughness, m.Specular, m.NormalScale);
		c.UV = vec4(m.Scale, m.Offset + m.Scroll * time);
		c.Shape.x = m.OcclusionStrength;
		c.Shape.y = m.MaskSoftness;
		c.Shape.w = Drawing && Drawing->Bake ? 1.0f : batch.Mesh->Parts[batch.Part].Brightness;
		c.LightMap = vec4(0.0f, m.LightMapOnUV2 ? 1.0f : 0.0f, m.VertexColorIsLight ? 1.0f : 0.0f,
			static_cast<float>(m.Shading));
		c.Layers01 = vec4(m.LayerScales[0], m.LayerScales[1]);
		c.Layers23 = vec4(m.LayerScales[2], m.LayerScales[3]);
		c.More = vec4(m.LightMapScale, m.Classic ? 1.0f : 0.0f, static_cast<float>(m.Blending));
		c.Flat = FlatColor;
		c.FlatOptions.x = FlatHides ? 1.0f : 0.0f;

		if (batch.Terrain && pass != Pass::Depth && pass != Pass::Id && pass != Pass::Flat)
		{
			for (uint32_t i = 0; i < 4; i++)
			{
				RHI::Texture* layer = find(m.LayerMaps[i]);
				Card.SetTexture(i, layer ? layer : Assets.White(), { Filter::Anisotropic });
			}
		}
		else if (!batch.Terrain)
		{
			const std::string* color = &m.ColorMap;
			if (!m.Frames.empty() && m.FrameTime > 0.0f)
				color = &m.Frames[static_cast<size_t>(std::max(time / m.FrameTime, 0.0f)) % m.Frames.size()];

			RHI::Texture* picture = find(*color);
			Card.SetTexture(0, picture ? picture : Assets.White(), look);
			if (shaded)
			{
				RHI::Texture* normal = find(m.NormalMap);
				RHI::Texture* surface = find(m.SurfaceMap);
				RHI::Texture* emissive = find(m.EmissiveMap);
				RHI::Texture* second = find(m.SecondMap);
				RHI::Texture* mask = find(m.MaskMap);

				Card.SetTexture(1, normal ? normal : Assets.White(), look);
				Card.SetTexture(2, surface ? surface : Assets.White(), look);
				Card.SetTexture(3, emissive ? emissive : Assets.White(), look);
				Card.SetTexture(4, second ? second : Assets.White(), look);
				Card.SetTexture(5, mask ? mask : Assets.White(), look);
				c.Has = vec4(normal ? 1.0f : 0.0f, surface ? 1.0f : 0.0f, emissive ? 1.0f : 0.0f, second ? 1.0f : 0.0f);
				c.Shape.z = second && mask ? 1.0f : 0.0f;
			}
		}
		if (shaded)
		{
			RHI::Texture* light = find(m.LightMap);
			Card.SetTexture(6, light ? light : Assets.White(),
				{ Filter::Linear, AddressOf(m.LightMapWrapU), AddressOf(m.LightMapWrapV) });
			c.LightMap.x = light ? 1.0f : 0.0f;

			if (Drawing && Drawing->Bake)
			{
				c.LightMap.z = 1.0f;
				c.LightMap.w = static_cast<float>(Assets::Shading::Baked);
			}
		}
		Card.SetConstants(1, &c, sizeof(c));

		std::vector<ShaderMacro> macros = SurfaceMacros(pass, batch.Terrain, batch.Cutout);
		int layout = 3;

		if (Drawing && Drawing->Bake && shaded)
		{
			if (RHI::Buffer* bake = Assets.Find(Drawing->Bake))
			{
				macros.push_back({ "BAKED_INSTANCE" });
				layout = 4;
				Card.SetVertexBuffer(2, bake);
			}
			else
				Missing = true;
		}
		if (layout == 3)
			Card.SetVertexBuffer(2, nullptr);

		// Solid surfaces need no pixel shader to leave their depth.
		const bool bare = pass == Pass::Depth && !batch.Cutout && Card.Api == Api::DX11;
		Card.SetProgram(Get("Surface.hlsl", bare ? "" : "PS", std::move(macros), "VS", layout));
	}

	void SceneRenderer::Impl::Gather(const Drawable& drawable, int node)
	{
		mat4 world = drawable.World;
		mat4 before = drawable.Before;

		if (node >= 0 && !drawable.Pose.empty())
		{
			world = world * drawable.Pose[node];
			before = before * drawable.PoseBefore[node];
		}
		const mat4 rows = glm::transpose(world);
		const mat4 last = glm::transpose(before);
		Instance& instance = InstanceData.emplace_back();

		for (int i = 0; i < 3; i++)
		{
			instance.World[i] = rows[i];
			instance.Before[i] = last[i];
		}
		const uint32_t id = static_cast<uint32_t>(&drawable - Layout.Drawables.data()) + 1;
		instance.Extra = vec4(static_cast<float>(id & 255), static_cast<float>(id >> 8 & 255),
							 static_cast<float>(id >> 16 & 255), 255.0f)
			/ 255.0f;
	}

	std::vector<Range> SceneRenderer::Impl::Collect(const std::function<bool(const Batch&)>& wanted,
		const std::function<bool(const Drawable&)>& seen)
	{
		std::vector<Range> ranges;
		for (const Batch& batch : Layout.Batches)
		{
			if (!wanted(batch))
				continue;

			const Assets::SubMesh& part = batch.Mesh->Parts[batch.Part];
			Range range = { &batch, static_cast<uint32_t>(InstanceData.size()) };

			for (const uint32_t index : batch.Drawables)
			{
				const Drawable& drawable = Layout.Drawables[index];
				if (!seen(drawable))
					continue;

				Gather(drawable, part.Skinned ? -1 : part.Node);
				range.Count++;

				if (drawable.Bake || !drawable.Bent.empty())
					range.Alone = &drawable;
			}
			if (range.Count)
				ranges.push_back(range);
		}
		return ranges;
	}

	std::vector<Range> SceneRenderer::Impl::CollectSorted(const vec3& eye)
	{
		struct Entry
		{
			int Sort;
			float Distance;
			const Batch* Group;
			const Drawable* Shown;
		};
		std::vector<Entry> entries;

		for (const Batch& batch : Layout.Batches)
		{
			if (!batch.Transparent || batch.Sky || batch.Collision)
				continue;

			for (const uint32_t index : batch.Drawables)
			{
				const Drawable& drawable = Layout.Drawables[index];
				if (!drawable.Visible)
					continue;

				const vec3 out = glm::max(glm::max(drawable.Box.Min - eye, eye - drawable.Box.Max), vec3(0.0f));

				// Whatever surrounds the eye is the level itself, behind all that stands in it.
				const float distance =
					out == vec3(0.0f) ? FLT_MAX : glm::distance(eye, Assets::BoundsMath::Center(drawable.Box));
				entries.push_back({ batch.Material->Sort, distance, &batch, &drawable });
			}
		}
		std::ranges::sort(entries,
			[](const Entry& a, const Entry& b)
			{
				return std::tuple(a.Sort, -a.Distance, a.Group->Order, a.Shown)
					< std::tuple(b.Sort, -b.Distance, b.Group->Order, b.Shown);
			});
		std::vector<Range> ranges;
		for (const Entry& entry : entries)
		{
			const bool alone = entry.Shown->Bake || !entry.Shown->Bent.empty();
			if (ranges.empty() || ranges.back().Group != entry.Group || alone)
				ranges.push_back(
					{ entry.Group, static_cast<uint32_t>(InstanceData.size()), 0, alone ? entry.Shown : nullptr });

			const Assets::SubMesh& part = entry.Group->Mesh->Parts[entry.Group->Part];
			Gather(*entry.Shown, part.Skinned ? -1 : part.Node);
			ranges.back().Count++;
		}
		return ranges;
	}

	void SceneRenderer::Impl::SendInstances()
	{
		if (InstanceData.empty())
			return;

		const auto size = static_cast<uint32_t>(InstanceData.size() * sizeof(Instance));
		if (!Instances || Instances->Desc.Size < size)
			Instances = Card.CreateBuffer({ .Name = "Instances",
				.Kind = BufferKind::Vertex,
				.Size = std::max(size + size / 2, 1u << 20),
				.Stride = sizeof(Instance),
				.Dynamic = true });
		if (Instances)
			Card.UpdateBuffer(*Instances, InstanceData.data(), size);
	}

	void SceneRenderer::Impl::DrawRanges(const std::vector<Range>& ranges, Pass pass, const RenderState& base)
	{
		Card.SetTopology(Topology::Triangles);
		for (const Range& range : ranges)
		{
			const Batch& batch = *range.Group;
			const GpuMesh* mesh = Assets.Find(batch.Mesh);

			if (!mesh)
			{
				Missing = true;
				continue;
			}
			RHI::Buffer* vertices = mesh->Vertices.get();
			if (range.Alone && range.Alone->BentBuffer)
				vertices = range.Alone->BentBuffer.get();

			Drawing = range.Alone;
			Bind(batch, pass);
			Card.SetVertexBuffer(0, vertices);
			Card.SetVertexBuffer(1, Instances.get());
			Card.SetIndexBuffer(mesh->Indices.get());

			RenderState state = base;
			const Assets::Material& m = *batch.Material;

			if (pass != Pass::Flat && pass != Pass::Sky)
				state.Cull = m.TwoSided || batch.Cutout || batch.Decal ? CullMode::None
					: batch.Mirrored								   ? CullMode::Front
																	   : CullMode::Back;
			if (batch.Decal && (pass == Pass::GBuffer || pass == Pass::Forward))
			{
				// Towards the eye, further for each layer of a stack. DX11's float depth takes it as a share of the
				// distance; DX9's whole numbers take it in steps, each of which is wide far away.
				state.DepthBias = (Card.Caps.Compute ? 16 : 2) * (std::min(batch.Layer, 15) + 1);
				state.SlopeBias = 1.0f;

				// A solid one may close a hole with nothing behind it.
				state.DepthWrite = pass == Pass::GBuffer;
			}
			if (pass == Pass::Forward)
				state.Blend = m.Blending == static_cast<int>(Assets::Blending::Additive) ? BlendMode::Additive
					: m.Blending == static_cast<int>(Assets::Blending::Multiply)		 ? BlendMode::Multiply
																						 : BlendMode::Alpha;

			Card.SetState(state);
			const Assets::SubMesh& part = batch.Mesh->Parts[batch.Part];
			Card.DrawIndexed(part.IndexCount, part.FirstIndex, range.Count, range.First);
		}
		Drawing = nullptr;
		Card.SetVertexBuffer(1, nullptr);
		Card.SetVertexBuffer(2, nullptr);
	}

	void SceneRenderer::Impl::Cull(ViewTargets& view, const ViewSetup& setup, const mat4& viewProjection)
	{
		while (!view.Coming.empty())
		{
			std::vector<uint8_t> bytes;
			SeenDepth& seen = view.Coming.front();

			if (!seen.Data->Read(bytes, false))
				break;

			view.BehindWidth = seen.Data->Width;
			view.BehindHeight = seen.Data->Height;
			view.BehindViewProjection = seen.ViewProjection;
			view.Behind.resize(bytes.size() / 4);
			std::memcpy(view.Behind.data(), bytes.data(), view.Behind.size() * 4);
			view.Coming.pop_front();
		}
		const bool behind = setup.Settings.HideBehind && !setup.Capture && !view.Behind.empty()
			&& setup.Settings.Mode != ViewMode::Wireframe;

		const auto hidden = [&](const Assets::Bounds& box)
		{
			vec2 low(1.0f);
			vec2 high(-1.0f);
			float nearest = 0.0f;

			for (int i = 0; i < 8; i++)
			{
				const vec4 clip = view.BehindViewProjection
					* vec4(i & 1 ? box.Max.x : box.Min.x, i & 2 ? box.Max.y : box.Min.y, i & 4 ? box.Max.z : box.Min.z,
						1.0f);
				if (clip.w <= 0.01f)
					return false;

				const vec3 at = vec3(clip) / clip.w;
				low = glm::min(low, vec2(at));
				high = glm::max(high, vec2(at));
				nearest = std::max(nearest, at.z);
			}
			if (low.x < -1.0f || low.y < -1.0f || high.x > 1.0f || high.y > 1.0f)
				return false;

			const auto width = static_cast<float>(view.BehindWidth);
			const auto height = static_cast<float>(view.BehindHeight);
			const int x0 = std::max(static_cast<int>((low.x * 0.5f + 0.5f) * width) - 1, 0);
			const int x1 =
				std::min(static_cast<int>((high.x * 0.5f + 0.5f) * width) + 1, static_cast<int>(view.BehindWidth) - 1);
			const int y0 = std::max(static_cast<int>((0.5f - high.y * 0.5f) * height) - 1, 0);
			const int y1 =
				std::min(static_cast<int>((0.5f - low.y * 0.5f) * height) + 1, static_cast<int>(view.BehindHeight) - 1);

			for (int y = y0; y <= y1; y++)
			{
				for (int x = x0; x <= x1; x++)
				{
					if (view.Behind[static_cast<size_t>(y) * view.BehindWidth + x] <= nearest)
						return false;
				}
			}
			return true;
		};

		const Frustum frustum = Frustum::FromMatrix(viewProjection);
		Stats->Drawables = static_cast<uint32_t>(Layout.Drawables.size());
		Stats->Visible = 0;
		Stats->Hidden = 0;

		for (Drawable& drawable : Layout.Drawables)
		{
			drawable.Visible = drawable.Shown && !drawable.Sky && frustum.Holds(drawable.Box);
			if (drawable.Visible && behind && !drawable.Collision && hidden(drawable.Box))
			{
				drawable.Visible = false;
				Stats->Hidden++;
			}
			Stats->Visible += drawable.Visible;
		}
	}

	void SceneRenderer::Impl::KeepDepth(ViewTargets& view)
	{
		if (view.Coming.size() > 3)
			return;

		uint32_t width = view.Width;
		uint32_t height = view.Height;
		RHI::Texture* source = view.Depth.get();
		size_t used = 0;

		for (; used < std::size(view.Farthest) && width > 240; used++)
		{
			const uint32_t half = (width + 1) / 2;
			const uint32_t halfHeight = (height + 1) / 2;

			if (!view.Farthest[used])
				view.Farthest[used] = Target("Farthest", Format::R32F, half, halfHeight);

			const TargetView target = { view.Farthest[used].get() };
			Card.SetTexture(0, nullptr);
			Card.SetTargets({ &target, 1 });

			PassConstants options;
			options.Option[0] = vec4(1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height), 0.0f, 0.0f);
			Card.SetConstants(1, &options, sizeof(options));
			Card.SetTexture(0, source, { Filter::Point, Address::Clamp, Address::Clamp });
			DrawScreen(Screen("Post.hlsl", "PASS_FARTHEST"), ScreenState());
			source = view.Farthest[used].get();
			width = half;
			height = halfHeight;
		}
		if (const Ref<RHI::Readback> read = used ? Card.Read(*source) : nullptr)
			view.Coming.push_back({ read, view.ViewProjection });
	}
}
