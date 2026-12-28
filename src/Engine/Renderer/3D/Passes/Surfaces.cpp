#include "Passes.hpp"

namespace IzEngine::Render
{
	using namespace RHI;

	// What every solid surface is made of, for the lighting to read.
	class SurfacesPass : public Pass
	{
	public:
		SurfacesPass()
		{
			Writes = { "Color", "Normal", "Surface", "Light", "Velocity", "Depth" };
			InReflections = true;
		}

		void Draw(Frame& frame) override
		{
			std::vector<TargetView> targets;
			for (const char* name : { "Color", "Normal", "Surface", "Light", "Velocity" })
			{
				if (RHI::Texture* picture = frame.Get(name))
					targets.push_back({ picture });
			}
			frame.Device.SetTargets(targets, { frame.Get("Depth") });
			frame.Device.ClearDepth(0.0f);

			if (frame.Get("Velocity"))
				frame.Device.ClearColor(4, vec4(0.0f));

			frame.DrawMeshes(frame.Meshes().Solid, MeshPass::Surfaces);
			frame.DrawMeshes(frame.Meshes().Flush, MeshPass::Surfaces);
		}

		void Programs(Frame& frame, std::vector<ProgramDesc>& programs) override
		{
			frame.MeshPrograms(MeshPass::Surfaces, programs);
		}
	};

	// Solid surfaces with their light, straight into the scene.
	class LitSurfacesPass : public Pass
	{
	public:
		LitSurfacesPass()
		{
			Reads = { "Sun shadows?", "Lamp shadows?", "Lights?" };
			Writes = { "Scene", "Depth" };
			InReflections = true;
		}

		void Draw(Frame& frame) override
		{
			frame.SetTarget(frame.Picture, frame.Get("Depth"));
			frame.Device.ClearColor(0, vec4(0.0f, 0.0f, 0.0f, 1.0f));
			frame.Device.ClearDepth(0.0f);
			frame.BindLighting();
			frame.DrawMeshes(frame.Meshes().Solid, MeshPass::LitSolid);
			frame.DrawMeshes(frame.Meshes().Flush, MeshPass::LitSolid);
		}

		void Programs(Frame& frame, std::vector<ProgramDesc>& programs) override
		{
			frame.MeshPrograms(MeshPass::LitSolid, programs);
		}
	};

	// Reads back how far away things are, so that the next frames skip what stands behind them.
	class KeepDepthPass : public Pass
	{
	public:
		KeepDepthPass()
		{
			Reads = { "Depth" };
		}

		bool Wanted(Frame& frame) override
		{
			return frame.Settings().HideBehind && frame.View->Coming.size() <= 3;
		}

		void Draw(Frame& frame) override
		{
			ViewTargets& view = *frame.View;
			uint32_t width = view.Width;
			uint32_t height = view.Height;
			RHI::Texture* source = frame.Get("Depth");
			size_t used = 0;

			for (; used < std::size(view.Farthest) && width > 240; used++)
			{
				const uint32_t half = (width + 1) / 2;
				const uint32_t halfHeight = (height + 1) / 2;

				if (!view.Farthest[used])
					view.Farthest[used] = frame.CreateTarget("Farthest", Format::R32F, half, halfHeight);

				frame.Device.SetTexture(0, nullptr);
				frame.SetTarget(view.Farthest[used].get());

				PassConstants options;
				options.Option[0] =
					vec4(1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height), 0.0f, 0.0f);
				frame.Device.SetConstants(1, &options, sizeof(options));
				frame.Device.SetTexture(0, source, Frame::Exact);
				frame.DrawScreen(frame.Screen("Post.hlsl", "PASS_FARTHEST"));
				source = view.Farthest[used].get();
				width = half;
				height = halfHeight;
			}
			if (const Ref<Readback> read = used ? frame.Device.Read(*source) : nullptr)
				view.Coming.push_back({ read, view.ViewProjection });
		}

		void Programs(Frame&, std::vector<ProgramDesc>& programs) override
		{
			programs.push_back(Frame::ScreenDesc("Post.hlsl", "PASS_FARTHEST"));
		}
	};

	class DecalsPass : public Pass
	{
	public:
		DecalsPass()
		{
			Reads = { "Depth", "Normal", "Color" };
			Writes = { "Color" };
			InReflections = true;
		}

		bool Wanted(Frame& frame) override
		{
			return frame.Settings().Decals && !frame.Scene->Of(World::DecalComponent::TypeName).empty();
		}

		void Draw(Frame& frame) override
		{
			std::vector<std::pair<int, World::Component*>> decals;
			const Frustum frustum = Frustum::FromMatrix(frame.View->ViewProjection);

			for (World::Component* component : frame.Scene->Of(World::DecalComponent::TypeName))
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

			if (!Cube)
				CreateCube(frame);

			frame.Device.SetTexture(1, nullptr);
			frame.SetTarget(frame.Get("Color"));
			frame.Device.SetTexture(1, frame.Get("Depth"), Frame::Exact);
			frame.Device.SetTexture(2, frame.Get("Normal"), Frame::Exact);
			frame.Device.SetProgram(frame.Program(Desc()));

			// The far sides, so it still shows with the camera inside the box.
			frame.Device.SetState({ .Cull = CullMode::Front,
				.Blend = BlendMode::Decal,
				.DepthTest = false,
				.DepthWrite = false,
				.DepthClamp = true });
			frame.Device.SetTopology(Topology::Triangles);
			frame.Device.SetVertexBuffer(1, nullptr);
			frame.Device.SetVertexBuffer(2, nullptr);
			frame.Device.SetVertexBuffer(0, Cube.get());
			frame.Device.SetIndexBuffer(CubeIndices.get());

			for (const auto& [sort, component] : decals)
				DrawOne(frame, *component);
		}

		void Programs(Frame&, std::vector<ProgramDesc>& programs) override
		{
			programs.push_back(Desc());
		}

	private:
		Ref<Buffer> Cube;
		Ref<Buffer> CubeIndices;

		static const ProgramDesc& Desc()
		{
			static const ProgramDesc desc = { .File = "Decal.hlsl",
				.Vertex = "VS",
				.Pixel = "PS",
				.Layout = { { "POSITION", 0, Format::RGB32F, 0 } } };
			return desc;
		}

		void CreateCube(Frame& frame)
		{
			std::vector<vec3> corners;
			for (int i = 0; i < 8; i++)
				corners.emplace_back(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f);

			const uint32_t sides[] = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2,
				2, 4, 6, 1, 3, 5, 3, 7, 5 };
			Cube = frame.Device.CreateBuffer({ .Name = "Cube", .Size = 8 * sizeof(vec3), .Stride = sizeof(vec3) },
				corners.data());
			CubeIndices = frame.Device.CreateBuffer(
				{ .Name = "Cube", .Kind = BufferKind::Index, .Size = sizeof(sides), .Stride = 4 }, sides);
		}

		static void DrawOne(Frame& frame, World::Component& component)
		{
			const auto& decal = *static_cast<World::DecalComponent*>(component.Object());
			const Ref<Assets::Material> material = frame.Scene->Library.FindMaterial(decal.Material);
			const Ref<Assets::Texture> picture =
				material ? frame.Scene->Library.FindTexture(material->ColorMap) : nullptr;
			RHI::Texture* color = frame.Assets.Find(picture);

			frame.Missing |= picture && !color;
			if (!material || (picture && !color))
				return;

			const mat4& world = component.Owner->World();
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
			frame.Device.SetConstants(1, &options, sizeof(options));
			frame.Device.SetTexture(0, color ? color : frame.Assets.White(),
				{ Filter::Linear, Frame::AddressOf(material->WrapU), Frame::AddressOf(material->WrapV) });
			frame.Device.DrawIndexed(36);
		}
	};

	class SkyPass : public Pass
	{
	public:
		SkyPass()
		{
			Reads = { "Scene", "Depth" };
			Writes = { "Scene" };
			InReflections = true;
		}

		void Draw(Frame& frame) override
		{
			frame.DrawSky({ frame.Picture }, { frame.Get("Depth") });
			if (frame.Meshes().Skies.IsEmpty())
				return;

			frame.BindLighting();
			frame.DrawMeshes(frame.Meshes().Skies, MeshPass::Sky, { .Cull = CullMode::None, .DepthWrite = false });
		}

		void Programs(Frame& frame, std::vector<ProgramDesc>& programs) override
		{
			frame.MeshPrograms(MeshPass::Sky, programs);
		}
	};

	class WaterPass : public Pass
	{
	public:
		WaterPass()
		{
			Reads = { "Scene", "Depth" };
			Writes = { "Scene" };
			InReflections = true;
		}

		bool Wanted(Frame& frame) override
		{
			return frame.Environment->Water && frame.Settings().Water;
		}

		void Draw(Frame& frame) override
		{
			ViewTargets& view = *frame.View;
			if (!view.SceneCopy)
				view.SceneCopy = frame.CreateTarget("Scene copy", Format::RGBA16F, view.Width, view.Height);
			if (!view.SceneCopy)
				return;
			if (!Quad)
			{
				const vec2 quad[] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, -1.0f },
					{ 1.0f, 1.0f }, { -1.0f, 1.0f } };
				Quad =
					frame.Device.CreateBuffer({ .Name = "Quad", .Size = sizeof(quad), .Stride = sizeof(vec2) }, quad);
			}
			frame.Device.Copy(*view.SceneCopy, *frame.Picture);
			frame.SetTarget(frame.Picture);
			frame.Device.SetTexture(0, view.SceneCopy.get(), Frame::Smooth);
			frame.Device.SetTexture(1, frame.Get("Depth"), Frame::Exact);
			frame.Device.SetTexture(2, frame.Assets.Clouds(), { Filter::Anisotropic });

			PassConstants options;
			const Assets::Bounds& box = frame.Layout.Box;
			const float radius = Assets::BoundsMath::Valid(box) ? Assets::BoundsMath::Radius(box) : 0.0f;

			options.Option[0] =
				vec4(frame.Constants.Eye.x, frame.Constants.Eye.z, std::max(radius * 2.0f, 2000.0f), 0.0f);
			frame.Device.SetConstants(1, &options, sizeof(options));
			frame.Device.SetProgram(frame.Program(Desc()));
			frame.Device.SetState(Frame::ScreenState());
			frame.Device.SetTopology(Topology::Triangles);
			frame.Device.SetVertexBuffer(1, nullptr);
			frame.Device.SetVertexBuffer(2, nullptr);
			frame.Device.SetVertexBuffer(0, Quad.get());
			frame.Device.Draw(6);
			frame.Device.SetTexture(1, nullptr);
		}

		void Programs(Frame&, std::vector<ProgramDesc>& programs) override
		{
			programs.push_back(Desc());
		}

	private:
		Ref<Buffer> Quad;

		static const ProgramDesc& Desc()
		{
			static const ProgramDesc desc = { .File = "Water.hlsl",
				.Vertex = "VS",
				.Pixel = "PS",
				.Layout = { { "POSITION", 0, Format::RG32F, 0 } } };
			return desc;
		}
	};

	class TransparentPass : public Pass
	{
	public:
		TransparentPass()
		{
			Reads = { "Scene", "Depth", "Sun shadows?", "Lamp shadows?", "Lights?" };
			Writes = { "Scene" };
			InReflections = true;
		}

		bool Wanted(Frame& frame) override
		{
			return !frame.Meshes().Clear.IsEmpty();
		}

		void Draw(Frame& frame) override
		{
			frame.Device.SetTexture(4, nullptr);
			frame.SetTarget(frame.Picture, frame.Get("Depth"));
			frame.BindLighting();
			frame.DrawMeshes(frame.Meshes().Clear, MeshPass::Lit, { .DepthWrite = false });
		}

		void Programs(Frame& frame, std::vector<ProgramDesc>& programs) override
		{
			frame.MeshPrograms(MeshPass::Lit, programs);
		}
	};

	// The shapes things collide with, laid over the scene.
	class CollisionPass : public Pass
	{
	public:
		CollisionPass()
		{
			Reads = { "Scene", "Depth" };
			Writes = { "Scene" };
			InReflections = true;
		}

		bool Wanted(Frame& frame) override
		{
			return frame.Settings().Collision || frame.Settings().Mode == ViewMode::Collision;
		}

		void Draw(Frame& frame) override
		{
			const MeshList list = frame.Collect([](const Batch& batch) { return batch.Collision; },
				[](const Drawable& drawable) { return drawable.Visible; });
			if (list.IsEmpty())
				return;

			ViewTargets& view = *frame.View;
			if (!view.MaskDepth)
				view.MaskDepth = frame.CreateTarget("Mask depth", Format::Depth32F, view.Width, view.Height, 1,
					TextureUse_Sampled | TextureUse_Depth);

			const float strength = frame.Settings().Mode == ViewMode::Collision ? 0.75f : 0.22f;
			frame.FlatColor = vec4(0.12f, 0.50f, 0.70f, strength);
			frame.FlatHides = true;
			frame.Device.SetTexture(4, nullptr);
			frame.Device.SetTexture(7, frame.Get("Depth"), Frame::Exact);
			frame.SetTarget(frame.Picture, view.MaskDepth.get());
			frame.Device.ClearDepth(0.0f);
			frame.DrawMeshes(list, MeshPass::Flat, { .Cull = CullMode::None, .ColorMask = 0 });
			frame.DrawMeshes(list, MeshPass::Flat,
				{ .Cull = CullMode::None, .Depth = Compare::Equal, .Blend = BlendMode::Alpha, .DepthWrite = false });
			frame.Device.SetTexture(7, nullptr);
		}
	};

	class WireframePass : public Pass
	{
	public:
		WireframePass()
		{
			Writes = { "Output", "Depth" };
		}

		void Draw(Frame& frame) override
		{
			frame.SetTarget(frame.Colors(), frame.Get("Depth"));
			frame.Device.ClearColor(0, vec4(0.05f, 0.055f, 0.065f, 1.0f));
			frame.Device.ClearDepth(0.0f);
			frame.FlatColor = vec4(0.62f, 0.72f, 0.82f, 1.0f);
			frame.FlatHides = false;
			frame.DrawMeshes(frame.Collect([](const Batch& batch) { return !batch.Sky && !batch.Collision; },
								 [](const Drawable& drawable) { return drawable.Visible; }),
				MeshPass::Flat, { .Cull = CullMode::None, .Wireframe = true });
			frame.Picture = frame.Colors();
		}
	};

	std::span<const PassType> SurfacePasses()
	{
		static constexpr PassType passes[] = { { "Surfaces", MakePass<SurfacesPass> },
			{ "Lit surfaces", MakePass<LitSurfacesPass> }, { "Keep depth", MakePass<KeepDepthPass> },
			{ "Decals", MakePass<DecalsPass> }, { "Sky", MakePass<SkyPass> }, { "Water", MakePass<WaterPass> },
			{ "Transparent", MakePass<TransparentPass> }, { "Collision", MakePass<CollisionPass> },
			{ "Wireframe", MakePass<WireframePass> } };
		return passes;
	}
}
