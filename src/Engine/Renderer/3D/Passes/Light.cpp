#include "Passes.hpp"

namespace IzEngine::Render
{
	using namespace RHI;

	class SunShadowPass : public Pass
	{
	public:
		SunShadowPass()
		{
			Writes = { "Sun shadows" };
			InReflections = true;
		}

		void Draw(Frame& frame) override
		{
			frame.DrawSunShadows();
		}
	};

	class LampShadowPass : public Pass
	{
	public:
		LampShadowPass()
		{
			Writes = { "Lamp shadows" };
			InReflections = true;
		}

		void Draw(Frame& frame) override
		{
			frame.DrawLampShadows();
		}
	};

	class SortLightsPass : public Pass
	{
	public:
		SortLightsPass()
		{
			Writes = { "Lights" };
			InReflections = true;
		}

		void Draw(Frame& frame) override
		{
			frame.SortLights();
		}
	};

	// Lights what the surface pictures show, each pixel once however many meshes were drawn over it.
	class LightingPass : public Pass
	{
	public:
		LightingPass()
		{
			Reads = { "Color", "Normal", "Surface", "Light", "Depth", "Occlusion?", "Sun shadows?", "Lamp shadows?",
				"Lights?" };
			Writes = { "Scene" };
			InReflections = true;
		}

		void Draw(Frame& frame) override
		{
			frame.SetTarget(frame.Picture);
			BindSurfaces(frame);
			frame.BindLighting();
			frame.DrawScreen(frame.LitScreen("PASS_SCREEN"));

			if (!frame.Device.Caps.Compute)
				DrawLamps(frame);
		}

		void Programs(Frame& frame, std::vector<ProgramDesc>& programs) override
		{
			programs.push_back(frame.LitDesc("PASS_SCREEN"));
			if (!frame.Device.Caps.Compute)
				programs.push_back(frame.LitDesc("PASS_LAMP"));
		}

		static void BindSurfaces(Frame& frame)
		{
			static constexpr const char* names[] = { "Color", "Normal", "Surface", "Light", "Depth" };
			for (uint32_t i = 0; i < std::size(names); i++)
				frame.Device.SetTexture(i, frame.Get(names[i]), Frame::Exact);

			frame.Device.SetTexture(5, frame.Get("Occlusion", frame.Assets.White()), Frame::Smooth);
		}

	private:
		// Without compute shaders each lamp is added by itself, in the rectangle it reaches.
		static void DrawLamps(Frame& frame)
		{
			const mat4 matrix = glm::transpose(frame.Constants.ViewProjection);
			RenderState state = Frame::ScreenState(BlendMode::Additive);

			state.Scissor = true;
			for (const GpuLight& lamp : frame.Lamps())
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

				const auto width = static_cast<float>(frame.View->Width);
				const auto height = static_cast<float>(frame.View->Height);
				const int x = static_cast<int>(std::floor((low.x * 0.5f + 0.5f) * width));
				const int y = static_cast<int>(std::floor((0.5f - high.y * 0.5f) * height));

				frame.Device.SetScissor({ x, y, static_cast<int>(std::ceil((high.x * 0.5f + 0.5f) * width)) - x,
					static_cast<int>(std::ceil((0.5f - low.y * 0.5f) * height)) - y });
				frame.BindLighting(&lamp);
				frame.DrawScreen(frame.LitScreen("PASS_LAMP"), state);
			}
		}
	};

	// Shows one of the things the surface pictures hold.
	class InspectPass : public Pass
	{
	public:
		InspectPass()
		{
			Reads = { "Color", "Normal", "Surface", "Light", "Depth", "Occlusion?" };
			Writes = { "Output" };
		}

		void Draw(Frame& frame) override
		{
			frame.SetTarget(frame.Colors());
			LightingPass::BindSurfaces(frame);

			PassConstants options;
			static constexpr float kinds[] = { 0.0f, 0.0f, 0.0f, 5.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 7.0f, 6.0f, 0.0f };

			options.Option[0].x = kinds[static_cast<int>(frame.Settings().Mode)];
			frame.Device.SetConstants(1, &options, sizeof(options));
			frame.DrawScreen(frame.LitScreen("PASS_VIEW"));
			frame.Picture = frame.Colors();
		}

		void Programs(Frame& frame, std::vector<ProgramDesc>& programs) override
		{
			programs.push_back(frame.LitDesc("PASS_VIEW"));
		}
	};

	std::span<const PassType> LightPasses()
	{
		static constexpr PassType passes[] = { { "Sun shadows", MakePass<SunShadowPass> },
			{ "Lamp shadows", MakePass<LampShadowPass> }, { "Sort lights", MakePass<SortLightsPass> },
			{ "Lighting", MakePass<LightingPass> }, { "Inspect", MakePass<InspectPass> } };
		return passes;
	}
}
