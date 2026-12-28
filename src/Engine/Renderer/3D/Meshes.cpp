#include "Frame.hpp"

namespace IzEngine::Render
{
	using namespace RHI;

	Address Frame::AddressOf(int wrap)
	{
		return wrap == static_cast<int>(Assets::Wrap::Clamp) ? Address::Clamp
			: wrap == static_cast<int>(Assets::Wrap::Mirror) ? Address::Mirror
															 : Address::Wrap;
	}

	static bool IsShaded(MeshPass pass)
	{
		return pass != MeshPass::Depth && pass != MeshPass::Id && pass != MeshPass::Flat;
	}

	ProgramDesc Frame::MeshDesc(MeshPass pass, bool terrain, bool cutout, bool baked) const
	{
		static constexpr const char* names[] = { "PASS_GBUFFER", "PASS_FORWARD", "PASS_DEPTH", "PASS_ID", "PASS_FLAT",
			"PASS_FORWARD", "PASS_FORWARD" };
		ProgramDesc desc = { .File = "Surface.hlsl", .Vertex = "VS", .Pixel = "PS" };
		desc.Macros = { { names[static_cast<int>(pass)] } };

		if (pass == MeshPass::Sky)
			desc.Macros.push_back({ "SKY" });
		if (terrain)
			desc.Macros.push_back({ "TERRAIN" });
		if (cutout)
			desc.Macros.push_back({ "CUTOUT" });
		if (baked)
			desc.Macros.push_back({ "BAKED_INSTANCE" });

		// Solid surfaces need no pixel shader to leave their depth.
		if (pass == MeshPass::Depth && !cutout && Device.Api == Api::DX11)
			desc.Pixel.clear();

		desc.Layout = {
			{ "POSITION", 0, Format::RGB32F, offsetof(Assets::Vertex, Position) },
			{ "NORMAL", 0, Format::RGB32F, offsetof(Assets::Vertex, Normal) },
			{ "TEXCOORD", 0, Format::RG32F, offsetof(Assets::Vertex, UV) },
			{ "TEXCOORD", 1, Format::RG32F, offsetof(Assets::Vertex, UV2) },
			{ "COLOR", 0, Format::RGBA8, offsetof(Assets::Vertex, Color) },
		};
		for (uint32_t i = 0; i < 7; i++)
			desc.Layout.push_back({ "TEXCOORD", 2 + i, Format::RGBA32F, i * 16, 1, true });
		if (baked)
			desc.Layout.push_back({ "COLOR", 1, Format::RGBA8, 0, 2 });
		return desc;
	}

	ProgramDesc Frame::MeshDesc(const Batch& batch, MeshPass pass, bool baked) const
	{
		ProgramDesc desc = MeshDesc(pass, batch.Terrain, batch.Cutout, baked);
		// One that only changes colours has nothing to say where there are none.
		if (batch.Shader
			&& (IsShaded(pass) || batch.Shader->Part->Has("Move") || batch.Shader->Part->Has("Vertex")
				|| batch.Shader->Part->Has("Cut")))
		{
			const Assets::ShaderPart& part = *batch.Shader->Part;
			desc.Macros.push_back({ "PART_SURFACE" });
			desc.Swaps.push_back({ "SurfacePart.hlsli", SurfaceTexts.at(part.Revision) });

			if (desc.Pixel.empty() && part.Has("Cut"))
				desc.Pixel = "PS";
		}
		if (IsShaded(pass))
			WithLighting(desc);
		return desc;
	}

	// Those of a pass for the usual kinds of material, and for each in the scene that has a shader of its own.
	void Frame::MeshPrograms(MeshPass pass, std::vector<ProgramDesc>& programs) const
	{
		const auto add = [&](bool terrain, bool cutout, bool baked)
		{
			ProgramDesc desc = MeshDesc(pass, terrain, cutout, baked);
			if (IsShaded(pass))
				WithLighting(desc);
			programs.push_back(std::move(desc));
		};
		for (const bool cutout : { false, true })
		{
			add(false, cutout, false);
			if (IsShaded(pass))
				add(false, cutout, true);
		}
		if (pass != MeshPass::Sky)
			add(true, false, false);

		for (const Batch& batch : Layout.Batches)
		{
			if (!batch.Shader)
				continue;
			programs.push_back(MeshDesc(batch, pass, false));
			if (IsShaded(pass))
				programs.push_back(MeshDesc(batch, pass, true));
		}
	}

	void Frame::Bind(Batch& batch, MeshPass pass, const Drawable* alone)
	{
		const bool shaded = IsShaded(pass);
		const Assets::Material& m = *batch.Material;
		const auto find = [&](const std::string& id) { return Find(id); };
		const Sampler look = { m.PointSampled ? Filter::PointMagnify : Filter::Anisotropic, AddressOf(m.WrapU),
			AddressOf(m.WrapV) };
		const float time = Constants.Eye.w;

		MaterialConstants c;
		c.Tint = m.Color;
		c.Emissive = vec4(m.Emissive, m.AlphaCutoff);
		c.Surface = vec4(m.Metallic, m.Roughness, m.Specular, m.NormalScale);
		c.UV = vec4(m.Scale, m.Offset + m.Scroll * time);
		c.Shape.x = m.OcclusionStrength;
		c.Shape.y = m.MaskSoftness;
		c.Shape.w = alone && alone->Bake ? 1.0f : batch.Mesh->Parts[batch.Part].Brightness;
		c.LightMap = vec4(0.0f, m.LightMapOnUV2 ? 1.0f : 0.0f, m.VertexColorIsLight ? 1.0f : 0.0f,
			static_cast<float>(m.Shading));
		c.Layers01 = vec4(m.LayerScales[0], m.LayerScales[1]);
		c.Layers23 = vec4(m.LayerScales[2], m.LayerScales[3]);
		c.More = vec4(m.LightMapScale, m.Classic ? 1.0f : 0.0f, static_cast<float>(m.Blending));
		c.Flat = FlatColor;
		c.FlatOptions.x = FlatHides ? 1.0f : 0.0f;
		c.FlatOptions.y = static_cast<float>(batch.Model);

		if (batch.Terrain && shaded)
		{
			for (uint32_t i = 0; i < 4; i++)
			{
				RHI::Texture* layer = find(m.LayerMaps[i]);
				Device.SetTexture(i, layer ? layer : Assets.White(), { Filter::Anisotropic });
			}
		}
		else if (!batch.Terrain)
		{
			const std::string* color = &m.ColorMap;
			if (!m.Frames.empty() && m.FrameTime > 0.0f)
				color = &m.Frames[static_cast<size_t>(std::max(time / m.FrameTime, 0.0f)) % m.Frames.size()];

			RHI::Texture* picture = find(*color);
			Device.SetTexture(0, picture ? picture : Assets.White(), look);
			if (shaded)
			{
				RHI::Texture* normal = find(m.NormalMap);
				RHI::Texture* surface = find(m.SurfaceMap);
				RHI::Texture* emissive = find(m.EmissiveMap);
				RHI::Texture* second = find(m.SecondMap);
				RHI::Texture* mask = find(m.MaskMap);

				Device.SetTexture(1, normal ? normal : Assets.White(), look);
				Device.SetTexture(2, surface ? surface : Assets.White(), look);
				Device.SetTexture(3, emissive ? emissive : Assets.White(), look);
				Device.SetTexture(4, second ? second : Assets.White(), look);
				Device.SetTexture(5, mask ? mask : Assets.White(), look);
				c.Has = vec4(normal ? 1.0f : 0.0f, surface ? 1.0f : 0.0f, emissive ? 1.0f : 0.0f, second ? 1.0f : 0.0f);
				c.Shape.z = second && mask ? 1.0f : 0.0f;
			}
		}
		if (shaded)
		{
			RHI::Texture* light = find(m.LightMap);
			Device.SetTexture(6, light ? light : Assets.White(),
				{ Filter::Linear, AddressOf(m.LightMapWrapU), AddressOf(m.LightMapWrapV) });
			c.LightMap.x = light ? 1.0f : 0.0f;

			if (alone && alone->Bake)
			{
				c.LightMap.z = 1.0f;
				c.LightMap.w = static_cast<float>(Assets::Shading::Baked);
			}
		}
		Device.SetConstants(1, &c, sizeof(c));

		if (batch.Shader)
			BindPart(*batch.Shader, 12);

		RHI::Buffer* bake = nullptr;
		if (alone && alone->Bake && shaded)
		{
			bake = Assets.Find(alone->Bake);
			Missing |= !bake;
		}
		Device.SetVertexBuffer(2, bake);

		RHI::Program*& program = batch.Programs[static_cast<int>(pass)][bake ? 1 : 0];
		if (!program)
			program = Program(MeshDesc(batch, pass, bake != nullptr));
		Device.SetProgram(program);
	}

	// Empties it, under another number.
	void Frame::StartSet(InstanceSet& set)
	{
		set.Data.clear();
		set.Stamp = ++SetStamps;
	}

	void Frame::Gather(const Drawable& drawable, int node, InstanceSet& set)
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
		Instance& instance = set.Data.emplace_back();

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

	// Lists that are drawn in turn are better off in one set, which goes to the card once.
	MeshList Frame::Collect(const std::function<bool(const Batch&)>& wanted,
		const std::function<bool(const Drawable&)>& seen, const Ref<InstanceSet>& set)
	{
		MeshList list;
		list.Set = set;
		if (!set)
		{
			list.Set = CreateRef<InstanceSet>();
			StartSet(*list.Set);
		}
		for (Batch& batch : Layout.Batches)
		{
			if (!wanted(batch))
				continue;

			const Assets::SubMesh& part = batch.Mesh->Parts[batch.Part];
			MeshRange range = { &batch, static_cast<uint32_t>(list.Set->Data.size()) };

			for (const uint32_t index : batch.Drawables)
			{
				const Drawable& drawable = Layout.Drawables[index];
				if (!seen(drawable))
					continue;

				Gather(drawable, part.Skinned ? -1 : part.Node, *list.Set);
				range.Count++;

				if (drawable.Bake || !drawable.Bent.empty())
					range.Alone = &drawable;
			}
			if (range.Count)
				list.Ranges.push_back(range);
		}
		return list;
	}

	MeshList Frame::CollectSorted(const vec3& eye, const Ref<InstanceSet>& set)
	{
		struct Entry
		{
			int Sort;
			float Distance;
			Batch* Group;
			const Drawable* Shown;
		};
		std::vector<Entry> entries;

		for (Batch& batch : Layout.Batches)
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
		MeshList list;
		list.Set = set;
		for (const Entry& entry : entries)
		{
			const bool alone = entry.Shown->Bake || !entry.Shown->Bent.empty();
			if (list.Ranges.empty() || list.Ranges.back().Group != entry.Group || alone)
				list.Ranges.push_back(
					{ entry.Group, static_cast<uint32_t>(set->Data.size()), 0, alone ? entry.Shown : nullptr });

			const Assets::SubMesh& part = entry.Group->Mesh->Parts[entry.Group->Part];
			Gather(*entry.Shown, part.Skinned ? -1 : part.Node, *set);
			list.Ranges.back().Count++;
		}
		return list;
	}

	// All the view shows, sorted out the first time it is asked for in a frame.
	const MeshLists& Frame::Meshes()
	{
		if (std::exchange(HasLists, true))
			return Lists;

		const auto visible = [](const Drawable& drawable) { return drawable.Visible; };
		StartSet(*Shared);
		Lists.Solid = Collect([](const Batch& batch)
			{ return !batch.Transparent && !batch.Decal && !batch.Sky && !batch.Collision; }, visible, Shared);
		Lists.Flush = Collect([](const Batch& batch)
			{ return !batch.Transparent && batch.Decal && !batch.Sky && !batch.Collision; }, visible, Shared);
		Lists.Skies = Collect([](const Batch& batch) { return batch.Sky; },
			[](const Drawable& drawable) { return drawable.Shown; }, Shared);
		Lists.Clear = CollectSorted(Setup->Camera.Position, Shared);
		return Lists;
	}

	void Frame::DrawMeshes(const MeshList& list, MeshPass pass, const RenderState& base)
	{
		if (list.IsEmpty())
			return;

		if (OnCard != list.Set->Stamp)
		{
			const auto size = static_cast<uint32_t>(list.Set->Data.size() * sizeof(Instance));
			if (!Instances || Instances->Desc.Size < size)
				Instances = Device.CreateBuffer({ .Name = "Instances",
					.Kind = BufferKind::Vertex,
					.Size = std::max(size + size / 2, 1u << 20),
					.Stride = sizeof(Instance),
					.Dynamic = true });
			if (!Instances)
				return;

			Device.UpdateBuffer(*Instances, list.Set->Data.data(), size);
			OnCard = list.Set->Stamp;
		}
		const bool lit = pass == MeshPass::Lit || pass == MeshPass::LitSolid;
		SendConstants();
		Device.SetTopology(Topology::Triangles);

		for (const MeshRange& range : list.Ranges)
		{
			Batch& batch = *range.Group;
			const GpuMesh* mesh = Assets.Find(batch.Mesh);

			if (!mesh)
			{
				Missing = true;
				continue;
			}
			RHI::Buffer* vertices = mesh->Vertices.get();
			if (range.Alone && range.Alone->BentBuffer)
				vertices = range.Alone->BentBuffer.get();

			Bind(batch, pass, range.Alone);
			Device.SetVertexBuffer(0, vertices);
			Device.SetVertexBuffer(1, Instances.get());
			Device.SetIndexBuffer(mesh->Indices.get());

			RenderState state = base;
			const Assets::Material& m = *batch.Material;

			if (pass != MeshPass::Flat && pass != MeshPass::Sky)
				state.Cull = m.TwoSided || batch.Cutout || batch.Decal ? CullMode::None
					: batch.Mirrored								   ? CullMode::Front
																	   : CullMode::Back;
			if (batch.Decal && (pass == MeshPass::Surfaces || lit))
			{
				// Towards the eye, further for each layer of a stack. DX11's float depth takes it as a share of the
				// distance; DX9's whole numbers take it in steps, each of which is wide far away.
				state.DepthBias = (Device.Caps.Compute ? 16 : 2) * (std::min(batch.Layer, 15) + 1);
				state.SlopeBias = 1.0f;

				// A solid one may close a hole with nothing behind it.
				state.DepthWrite = pass != MeshPass::Lit;
			}
			if (pass == MeshPass::Lit)
				state.Blend = m.Blending == static_cast<int>(Assets::Blending::Additive) ? BlendMode::Additive
					: m.Blending == static_cast<int>(Assets::Blending::Multiply)		 ? BlendMode::Multiply
																						 : BlendMode::Alpha;

			Device.SetState(state);
			const Assets::SubMesh& part = batch.Mesh->Parts[batch.Part];
			Device.DrawIndexed(part.IndexCount, part.FirstIndex, range.Count, range.First);
		}
		Device.SetVertexBuffer(1, nullptr);
		Device.SetVertexBuffer(2, nullptr);
	}

	void Frame::Cull(ViewTargets& view, const ViewSetup& setup)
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

		const Frustum frustum = Frustum::FromMatrix(view.ViewProjection);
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
}
