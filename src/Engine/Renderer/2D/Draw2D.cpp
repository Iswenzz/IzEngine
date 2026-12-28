#include "Draw2D.hpp"

#include "Engine/Renderer/Device/Shaders.hpp"

namespace IzEngine::RHI
{
	// Written by cmake/EmbedShaders.cmake from resources/shaders.
	extern const EmbeddedShader Embedded2DShaders[];
	extern const size_t Embedded2DShaderCount;
}

namespace IzEngine
{
	static const bool ShadersAdded =
		RHI::Shaders::Embed(RHI::Embedded2DShaders, RHI::Embedded2DShaderCount);

	// As many as 16-bit indices reach.
	constexpr size_t MaxVertices = 65536;

	struct Vertex2D
	{
		vec3 Position;
		vec2 UV;
		vec4 Color;
	};

	struct Batch2D
	{
		Ref<RHI::Texture> Texture;
		uint32_t First = 0;
		uint32_t Count = 0;
		bool Lines = false;
		int Clip = -1;
	};

	struct Draw2DData
	{
		RHI::Device* Device = nullptr;
		Ref<RHI::Program> Program;
		Ref<RHI::Buffer> VertexBuffer;
		Ref<RHI::Buffer> QuadIndices;
		Ref<RHI::Texture> White;

		mat4 ViewProjection = mat4(1.0f);
		std::vector<Vertex2D> Vertices;
		std::vector<Batch2D> Batches;
		std::vector<GlyphQuad> Letters;
		std::vector<RHI::Rect> Clips;
		std::vector<int> ClipStack;
		Draw2DStatistics Stats;
		bool Open = false;
	};

	static Draw2DData Data;

	uint32_t Draw2DStatistics::GetTotalVertexCount() const
	{
		return QuadCount * 4 + LineCount * 2;
	}

	uint32_t Draw2DStatistics::GetTotalIndexCount() const
	{
		return QuadCount * 6;
	}

	bool Draw2D::Initialize(RHI::Device& device)
	{
		Shutdown();
		Data.Program = device.CreateProgram({ .File = "Draw2D.hlsl",
			.Vertex = "VS",
			.Pixel = "PS",
			.Layout = { { "POSITION", 0, RHI::Format::RGB32F, offsetof(Vertex2D, Position) },
				{ "TEXCOORD", 0, RHI::Format::RG32F, offsetof(Vertex2D, UV) },
				{ "COLOR", 0, RHI::Format::RGBA32F, offsetof(Vertex2D, Color) } } });
		Data.VertexBuffer = device.CreateBuffer(
			{ .Name = "2D vertices", .Size = MaxVertices * sizeof(Vertex2D), .Stride = sizeof(Vertex2D), .Dynamic = true });

		std::vector<uint16_t> indices;
		for (uint32_t first = 0; first < MaxVertices; first += 4)
		{
			for (const uint32_t corner : { 0, 1, 2, 2, 3, 0 })
				indices.push_back(static_cast<uint16_t>(first + corner));
		}
		Data.QuadIndices = device.CreateBuffer({ .Name = "2D quads",
												   .Kind = RHI::BufferKind::Index,
												   .Size = static_cast<uint32_t>(indices.size() * sizeof(uint16_t)),
												   .Stride = sizeof(uint16_t) },
			indices.data());

		constexpr uint32_t white = 0xFFFFFFFF;
		const RHI::TextureData pixel = { &white, 4, 4 };

		Data.White = device.CreateTexture({ .Name = "2D white" }, { &pixel, 1 });
		if (!Data.Program || !Data.VertexBuffer || !Data.QuadIndices || !Data.White)
		{
			Shutdown();
			return false;
		}
		Data.Device = &device;
		return true;
	}

	// Runs before the device goes.
	void Draw2D::Shutdown()
	{
		Data = {};
		Font::Release();
		Textures::Clear();
	}

	RHI::Device* Draw2D::Device()
	{
		return Data.Device;
	}

	// Pixels from the top left corner. Depth is only the order things are drawn in, so none of it is cut off.
	void Draw2D::Begin(const vec2& size)
	{
		Screen.Size = size;
		mat4 view(1.0f);
		view[0][0] = 2.0f / std::max(size.x, 1.0f);
		view[1][1] = -2.0f / std::max(size.y, 1.0f);
		view[2][2] = 0.0f;
		view[3] = vec4(-1.0f, 1.0f, 0.0f, 1.0f);
		Begin(view);
	}

	void Draw2D::Begin(const Camera& camera, const vec2& size)
	{
		Begin(camera.ViewProjection(size.x / std::max(size.y, 1.0f)));
	}

	void Draw2D::Begin(const mat4& viewProjection)
	{
		IZ_ASSERT(!Data.Open, "Draw2D has already begun.");
		Data.ViewProjection = viewProjection;
		Data.Open = Data.Device != nullptr;
	}

	void Draw2D::End()
	{
		IZ_ASSERT(Data.ClipStack.empty(), "A clip was never popped.");
		Data.ClipStack.clear();
		Flush();
		Data.Open = false;
	}

	// A picture of its own, also while another is being drawn. Whoever draws next has to set targets again.
	void Draw2D::Into(RHI::Texture& target, const std::function<void()>& draw)
	{
		if (!Data.Device)
			return;

		Draw2DData outer = std::exchange(Data, {});
		const Canvas screen = Screen;
		Data.Device = outer.Device;
		Data.Program = outer.Program;
		Data.VertexBuffer = outer.VertexBuffer;
		Data.QuadIndices = outer.QuadIndices;
		Data.White = outer.White;

		const RHI::TargetView view = { &target };
		Data.Device->SetTargets({ &view, 1 });
		Begin(vec2(target.Desc.Width, target.Desc.Height));
		draw();
		End();
		Data = std::move(outer);
		Screen = screen;
	}

	void Draw2D::PushClip(const Rect2D& pixels)
	{
		glm::ivec2 start = glm::max(glm::ivec2(glm::round(pixels.Position)), glm::ivec2(0));
		glm::ivec2 end = glm::round(pixels.Position + pixels.Size);

		if (!Data.ClipStack.empty())
		{
			const RHI::Rect& outer = Data.Clips[Data.ClipStack.back()];
			start = glm::max(start, glm::ivec2(outer.X, outer.Y));
			end = glm::min(end, glm::ivec2(outer.X + outer.Width, outer.Y + outer.Height));
		}
		const glm::ivec2 size = glm::max(end - start, glm::ivec2(0));
		Data.ClipStack.push_back(static_cast<int>(Data.Clips.size()));
		Data.Clips.push_back({ start.x, start.y, size.x, size.y });
	}

	void Draw2D::PopClip()
	{
		IZ_ASSERT(!Data.ClipStack.empty(), "There is no clip to pop.");
		if (!Data.ClipStack.empty())
			Data.ClipStack.pop_back();
		if (Data.ClipStack.empty() && Data.Batches.empty())
			Data.Clips.clear();
	}

	void Draw2D::Flush()
	{
		if (Data.Batches.empty())
			return;

		RHI::Device& device = *Data.Device;
		device.UpdateBuffer(*Data.VertexBuffer, Data.Vertices.data(),
			static_cast<uint32_t>(Data.Vertices.size() * sizeof(Vertex2D)));
		device.SetProgram(Data.Program.get());

		RHI::RenderState state = { .Cull = RHI::CullMode::None,
			.Blend = RHI::BlendMode::Overlay,
			.DepthTest = false,
			.DepthWrite = false };
		device.SetState(state);
		const mat4 rows = glm::transpose(Data.ViewProjection);
		device.SetConstants(0, &rows, sizeof(rows));
		device.SetVertexBuffer(0, Data.VertexBuffer.get());
		device.SetVertexBuffer(1, nullptr);
		device.SetIndexBuffer(Data.QuadIndices.get());

		for (const Batch2D& batch : Data.Batches)
		{
			if (state.Scissor != (batch.Clip >= 0))
			{
				state.Scissor = batch.Clip >= 0;
				device.SetState(state);
			}
			if (state.Scissor)
				device.SetScissor(Data.Clips[batch.Clip]);

			device.SetTexture(0, batch.Texture.get(),
				{ RHI::Filter::Linear, RHI::Address::Clamp, RHI::Address::Clamp });
			device.SetTopology(batch.Lines ? RHI::Topology::Lines : RHI::Topology::Triangles);

			if (batch.Lines)
				device.Draw(batch.Count, batch.First);
			else
				device.DrawIndexed(batch.Count / 4 * 6, batch.First / 4 * 6);
		}
		Data.Stats.DrawCalls += static_cast<uint32_t>(Data.Batches.size());
		Data.Vertices.clear();
		Data.Batches.clear();

		if (Data.ClipStack.empty())
			Data.Clips.clear();
	}

	static Vertex2D* Append(const Ref<RHI::Texture>& texture, bool lines)
	{
		const uint32_t count = lines ? 2 : 4;
		const int clip = Data.ClipStack.empty() ? -1 : Data.ClipStack.back();

		if (Data.Batches.empty() || Data.Batches.back().Lines != lines || Data.Batches.back().Texture != texture
			|| Data.Batches.back().Clip != clip)
		{
			// A quad's indices start at a multiple of four.
			if (!lines)
				Data.Vertices.resize((Data.Vertices.size() + 3) / 4 * 4);
			Data.Batches.push_back({ texture, static_cast<uint32_t>(Data.Vertices.size()), 0, lines, clip });
		}
		Data.Batches.back().Count += count;
		Data.Vertices.resize(Data.Vertices.size() + count);
		return &Data.Vertices[Data.Vertices.size() - count];
	}

	void Draw2D::DrawQuad(const vec3& position, const vec2& size, const vec4& color)
	{
		DrawQuad(position, size, 0.0f, nullptr, color);
	}

	void Draw2D::DrawQuad(const vec3& position, const vec2& size, const Ref<RHI::Texture>& texture, const vec4& color)
	{
		DrawQuad(position, size, 0.0f, texture, color);
	}

	void Draw2D::DrawQuad(const vec3& position, const vec2& size, float rotation, const vec4& color)
	{
		DrawQuad(position, size, rotation, nullptr, color);
	}

	// Rotation is in degrees, about the middle.
	void Draw2D::DrawQuad(const vec3& position, const vec2& size, float rotation, const Ref<RHI::Texture>& texture,
		const vec4& color)
	{
		if (!Data.Open)
			return;
		if (Data.Vertices.size() + 8 > MaxVertices)
			Flush();

		const vec2 half = size * 0.5f;
		const float angle = glm::radians(rotation);
		const vec2 across = rotation != 0.0f ? vec2(std::cos(angle), std::sin(angle)) : vec2(1.0f, 0.0f);
		const vec2 down(-across.y, across.x);
		Vertex2D* corner = Append(texture ? texture : Data.White, false);

		for (const vec2 uv : { vec2(0.0f, 0.0f), vec2(1.0f, 0.0f), vec2(1.0f, 1.0f), vec2(0.0f, 1.0f) })
		{
			const vec2 from = (uv * 2.0f - 1.0f) * half;
			*corner++ = { position + vec3(half + across * from.x + down * from.y, 0.0f), uv, color };
		}
		Data.Stats.QuadCount++;
	}

	void Draw2D::DrawLine(const vec3& start, const vec3& end, const vec4& color)
	{
		if (!Data.Open)
			return;
		if (Data.Vertices.size() + 2 > MaxVertices)
			Flush();

		Vertex2D* ends = Append(Data.White, true);
		ends[0] = { start, vec2(0.0f), color };
		ends[1] = { end, vec2(0.0f), color };
		Data.Stats.LineCount++;
	}

	void Draw2D::DrawRect(const vec3& position, const vec2& size, const vec4& color)
	{
		const vec3 right = position + vec3(size.x, 0.0f, 0.0f);
		const vec3 across = position + vec3(size, 0.0f);
		const vec3 below = position + vec3(0.0f, size.y, 0.0f);

		DrawLine(position, right, color);
		DrawLine(right, across, color);
		DrawLine(across, below, color);
		DrawLine(below, position, color);
	}

	// On whole pixels, where letters are sharp. Skew slants the whole screen: a text further down moves further.
	void Draw2D::DrawText(const std::string& text, const Ref<Font>& font, const vec3& position, const vec4& color,
		const vec2& skew)
	{
		const Ref<Font> shown = font ? font : Font::Default();
		if (!Data.Open || !shown)
			return;

		const Ref<RHI::Texture> picture = shown->Layout(text, Data.Letters);
		if (!picture)
			return;

		const vec2 origin = glm::trunc(vec2(position));
		for (const GlyphQuad& letter : Data.Letters)
		{
			if (Data.Vertices.size() + 8 > MaxVertices)
				Flush();

			Vertex2D* corner = Append(picture, false);
			for (const vec2 side : { vec2(0.0f, 0.0f), vec2(1.0f, 0.0f), vec2(1.0f, 1.0f), vec2(0.0f, 1.0f) })
			{
				const vec2 at = origin + letter.Position + letter.Size * side;
				*corner++ = { vec3(at.x + at.y * skew.x, at.y + at.x * skew.y, position.z),
					glm::mix(letter.Min, letter.Max, side), color };
			}
			Data.Stats.QuadCount++;
		}
	}

	vec2 Draw2D::GetTextSize(const std::string& text, const Ref<Font>& font)
	{
		const Ref<Font> shown = font ? font : Font::Default();
		return shown ? shown->GetTextSize(text) : vec2(0.0f);
	}

	Draw2DStatistics Draw2D::GetStatistics()
	{
		return Data.Stats;
	}

	void Draw2D::ResetStatistics()
	{
		Data.Stats = {};
	}
}
