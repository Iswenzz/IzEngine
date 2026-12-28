#include "Passes.hpp"

#include <unordered_set>

namespace IzEngine::Render
{
	using namespace RHI;

	struct OverlayVertex
	{
		vec3 Position;
		vec2 Corner;
		uint32_t Color;
	};

	static constexpr vec2 QuadCorners[] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };

	static uint32_t PackColor(const vec4& color)
	{
		const vec4 c = glm::clamp(color, vec4(0.0f), vec4(1.0f)) * 255.0f + 0.5f;
		return static_cast<uint32_t>(c.x) | static_cast<uint32_t>(c.y) << 8 | static_cast<uint32_t>(c.z) << 16
			| static_cast<uint32_t>(c.w) << 24;
	}

	// What an editor draws over the picture: the outline of what is chosen, the grid, lines and marks.
	class OverlaysPass : public Pass
	{
	public:
		OverlaysPass()
		{
			Reads = { "Output", "Depth" };
			Writes = { "Output" };
		}

		void Draw(Frame& frame) override
		{
			// Without the shake that smooths the scene, or lines would shiver.
			frame.Constants.ViewProjection = glm::transpose(frame.View->ViewProjection);
			frame.SendConstants();

			if (!frame.Setup->Selected.empty())
				DrawOutline(frame);

			frame.Device.SetTexture(0, nullptr);
			frame.SetTarget(frame.Colors());
			frame.Device.SetTexture(0, frame.Get("Depth"), Frame::Exact);

			if (frame.Settings().Grid)
				DrawGrid(frame);
			if (!frame.Setup->Lines.empty())
				DrawLines(frame);
			if (frame.Settings().Effects)
				DrawMarks(frame);

			frame.Device.SetTexture(0, nullptr);
		}

		void Programs(Frame&, std::vector<ProgramDesc>& programs) override
		{
			programs.push_back(Frame::ScreenDesc("Post.hlsl", "PASS_OUTLINE"));
			for (const char* pass : { "PASS_GRID", "PASS_LINE", "PASS_POINT" })
				programs.push_back(Desc(pass));
		}

	private:
		Ref<Buffer> Vertices;
		std::vector<OverlayVertex> Data;

		static ProgramDesc Desc(const char* pass)
		{
			return { .File = "Overlay.hlsl",
				.Vertex = "VS",
				.Pixel = "PS",
				.Macros = { { pass } },
				.Layout = { { "POSITION", 0, Format::RGB32F, offsetof(OverlayVertex, Position) },
					{ "TEXCOORD", 0, Format::RG32F, offsetof(OverlayVertex, Corner) },
					{ "COLOR", 0, Format::RGBA8, offsetof(OverlayVertex, Color) } } };
		}

		void Send(Frame& frame, const char* pass, Topology topology, float hidden)
		{
			if (Data.empty())
				return;

			const auto size = static_cast<uint32_t>(Data.size() * sizeof(OverlayVertex));
			if (!Vertices || Vertices->Desc.Size < size)
				Vertices = frame.Device.CreateBuffer({ .Name = "Overlay",
					.Kind = BufferKind::Vertex,
					.Size = std::max(size * 2, 1u << 16),
					.Stride = sizeof(OverlayVertex),
					.Dynamic = true });
			if (!Vertices)
				return;

			frame.Device.UpdateBuffer(*Vertices, Data.data(), size);
			PassConstants options;
			options.Option[0].x = hidden;
			frame.Device.SetConstants(1, &options, sizeof(options));
			frame.Device.SetProgram(frame.Program(Desc(pass)));
			frame.Device.SetState(Frame::ScreenState(BlendMode::Alpha));
			frame.Device.SetTopology(topology);
			frame.Device.SetVertexBuffer(1, nullptr);
			frame.Device.SetVertexBuffer(2, nullptr);
			frame.Device.SetVertexBuffer(0, Vertices.get());
			frame.Device.Draw(static_cast<uint32_t>(Data.size()));
			frame.Device.SetTopology(Topology::Triangles);
			Data.clear();
		}

		static void DrawOutline(Frame& frame)
		{
			const std::span<const World::EntityId> selected = frame.Setup->Selected;
			const std::unordered_set<World::EntityId> chosen(selected.begin(), selected.end());
			const MeshList list = frame.Collect([](const Batch& batch) { return !batch.Collision && !batch.Sky; },
				[&](const Drawable& drawable) { return drawable.Shown && chosen.contains(drawable.Id); });
			if (list.IsEmpty())
				return;

			ViewTargets& view = *frame.View;
			if (!view.Mask)
				view.Mask = frame.CreateTarget("Mask", Format::RGBA8, view.Width, view.Height);

			frame.Device.SetTexture(0, nullptr);
			frame.SetTarget(view.Mask.get());
			frame.Device.ClearColor(0, vec4(0.0f));
			frame.FlatColor = vec4(1.0f);
			frame.FlatHides = false;
			frame.DrawMeshes(list, MeshPass::Flat, { .Cull = CullMode::None, .DepthTest = false, .DepthWrite = false });

			frame.SetTarget(frame.Colors());
			PassConstants options;
			options.Option[0] = vec4(1.0f, 0.62f, 0.12f, 1.0f);
			options.Option[1] = vec4(2.0f, 0.0f, 0.0f, 0.0f);
			frame.Device.SetConstants(1, &options, sizeof(options));
			frame.Device.SetTexture(0, view.Mask.get(), Frame::Smooth);
			frame.DrawScreen(frame.Screen("Post.hlsl", "PASS_OUTLINE"), Frame::ScreenState(BlendMode::Alpha));
		}

		void DrawGrid(Frame& frame)
		{
			const vec3 eye = frame.Setup->Camera.Position;
			for (const vec2& corner : QuadCorners)
				Data.push_back({ { eye.x + corner.x * 2000.0f, 0.0f, eye.z + corner.y * 2000.0f }, corner,
					PackColor(vec4(0.86f, 0.88f, 0.92f, 1.0f)) });
			Send(frame, "PASS_GRID", Topology::Triangles, 0.0f);
		}

		void DrawLines(Frame& frame)
		{
			for (const DebugLine& line : frame.Setup->Lines)
			{
				Data.push_back({ line.From, vec2(0.0f), PackColor(line.Color) });
				Data.push_back({ line.To, vec2(0.0f), PackColor(line.Color) });
			}
			Send(frame, "PASS_LINE", Topology::Lines, 0.3f);
		}

		void DrawMarks(Frame& frame)
		{
			const auto mark = [&](const vec3& at, const vec4& color)
			{
				for (const vec2& corner : QuadCorners)
					Data.push_back({ at, corner, PackColor(color) });
			};
			for (World::Component* component : frame.Scene->Of(World::EffectComponent::TypeName))
			{
				const auto& effect = *static_cast<World::EffectComponent*>(component->Object());
				if (component->Owner->IsShown())
					mark(vec3(component->Owner->World()[3]),
						effect.Kind == static_cast<int>(World::EffectKind::Loop) ? vec4(0.3f, 1.0f, 0.4f, 1.0f)
																				 : vec4(1.0f, 0.9f, 0.3f, 1.0f));
			}
			for (World::Component* component : frame.Scene->Of(World::SoundComponent::TypeName))
			{
				if (component->Owner->IsShown())
					mark(vec3(component->Owner->World()[3]), vec4(0.4f, 0.7f, 1.0f, 1.0f));
			}
			Send(frame, "PASS_POINT", Topology::Triangles, 1.0f);
		}
	};

	std::span<const PassType> OverlayPasses()
	{
		static constexpr PassType passes[] = { { "Overlays", MakePass<OverlaysPass> } };
		return passes;
	}
}
