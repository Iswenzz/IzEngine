#include "Passes.hpp"

namespace IzEngine::Render
{
	using namespace RHI;

	static void DrawPost(Frame& frame, RHI::Texture* target, RHI::Program* program, const PassConstants& options,
		BlendMode blend = BlendMode::Opaque)
	{
		frame.SetTarget(target);
		frame.Device.SetConstants(1, &options, sizeof(options));
		frame.DrawScreen(program, Frame::ScreenState(blend));
	}

	static void AddScreens(std::vector<ProgramDesc>& programs, const char* file,
		std::initializer_list<const char*> passes)
	{
		for (const char* pass : passes)
			programs.push_back(Frame::ScreenDesc(file, pass));
	}

	// The dark of corners, from the depth alone.
	class OcclusionPass : public Pass
	{
	public:
		OcclusionPass()
		{
			Reads = { "Depth" };
			Writes = { "Occlusion" };
		}

		bool Wanted(Frame& frame) override
		{
			return frame.Settings().Occlusion;
		}

		void Draw(Frame& frame) override
		{
			ViewTargets& view = *frame.View;
			const uint32_t width = (view.Width + 1) / 2;
			const uint32_t height = (view.Height + 1) / 2;

			if (!view.Shade)
			{
				view.Shade = frame.CreateTarget("Occlusion", Format::R16F, width, height);
				view.ShadeBlur = frame.CreateTarget("Occlusion", Format::R16F, width, height);
			}
			PassConstants options;
			const Assets::Bounds& box = frame.Layout.Box;
			const float radius =
				std::clamp(Assets::BoundsMath::Valid(box) ? Assets::BoundsMath::Radius(box) * 0.01f : 1.0f, 0.5f, 5.0f);

			options.Option[0] = vec4(radius, 0.025f, 1.2f, 0.75f);
			options.Option[1] =
				vec4(1.0f / static_cast<float>(view.Width), 1.0f / static_cast<float>(view.Height), 0.0f, 0.0f);

			for (uint32_t i = 0; i < 16; i++)
			{
				const float up = (static_cast<float>(i) + 0.5f) / 16.0f;
				const float around = static_cast<float>(i) * 2.39996323f;
				const float flat = std::sqrt(1.0f - up * up);
				const float part = static_cast<float>(i * 7 % 16) / 16.0f;
				options.Option[2 + i] =
					vec4(vec3(std::cos(around) * flat, std::sin(around) * flat, up) * glm::mix(0.1f, 1.0f, part * part),
						0.0f);
			}
			RHI::Texture* depth = frame.Get("Depth");
			frame.Device.SetTexture(5, nullptr);
			frame.SetTarget(view.ShadeBlur.get());
			frame.Device.SetTexture(0, depth, Frame::Exact);
			DrawPost(frame, view.ShadeBlur.get(), frame.Screen("Occlusion.hlsl", "PASS_GATHER"), options);

			options.Option[1] = vec4(1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height),
				options.Option[1].x, options.Option[1].y);
			frame.SetTarget(view.Shade.get());
			frame.Device.SetTexture(0, depth, Frame::Exact);
			frame.Device.SetTexture(1, view.ShadeBlur.get(), Frame::Exact);
			DrawPost(frame, view.Shade.get(), frame.Screen("Occlusion.hlsl", "PASS_BLUR"), options);
			frame.Device.SetTexture(1, nullptr);

			frame.Give("Occlusion", view.Shade.get());
			frame.Constants.FogShape.w = 2.0f;
		}

		void Programs(Frame&, std::vector<ProgramDesc>& programs) override
		{
			AddScreens(programs, "Occlusion.hlsl", { "PASS_GATHER", "PASS_BLUR" });
		}
	};

	// Blends each frame into the ones before it, which it follows by how far each pixel moved.
	class SmoothingPass : public Pass
	{
	public:
		SmoothingPass()
		{
			Reads = { "Scene", "Velocity", "Depth" };
			Writes = { "Scene" };
			Shakes = true;
		}

		bool Wanted(Frame& frame) override
		{
			return frame.Settings().Smooth == AntiAliasing::TAA && frame.Get("Velocity") && !frame.Settings().Raw;
		}

		void Draw(Frame& frame) override
		{
			ViewTargets& view = *frame.View;
			for (uint32_t i = 0; i < 4; i++)
				frame.Device.SetTexture(i, nullptr);
			if (!view.History[0])
			{
				view.History[0] = frame.CreateTarget("History", Format::RGBA16F, view.Width, view.Height);
				view.History[1] = frame.CreateTarget("History", Format::RGBA16F, view.Width, view.Height);
				view.HasHistory = false;
			}
			const int next = 1 - view.HistoryAt;
			PassConstants options;
			options.Option[0] = vec4(view.HasHistory ? 1.0f : 0.0f, view.HasHistory ? 0.0f : 1.0f, 0.0f, 0.0f);

			frame.Device.SetTexture(0, frame.Picture, Frame::Exact);
			frame.Device.SetTexture(1, view.History[view.HistoryAt].get(), Frame::Smooth);
			frame.Device.SetTexture(2, frame.Get("Velocity"), Frame::Exact);
			frame.Device.SetTexture(3, frame.Get("Depth"), Frame::Exact);
			DrawPost(frame, view.History[next].get(), frame.Screen("Post.hlsl", "PASS_TAA"), options);
			view.HistoryAt = next;
			frame.Picture = view.History[next].get();
		}

		void Programs(Frame&, std::vector<ProgramDesc>& programs) override
		{
			AddScreens(programs, "Post.hlsl", { "PASS_TAA" });
		}
	};

	// How bright the scene is, as an eye that takes its time would have it.
	class ExposurePass : public Pass
	{
	public:
		ExposurePass()
		{
			Reads = { "Scene" };
			Writes = { "Exposure" };
		}

		bool Wanted(Frame& frame) override
		{
			return frame.Environment->AutoExposure;
		}

		void Draw(Frame& frame) override
		{
			ViewTargets& view = *frame.View;
			if (!view.LogLuminance)
			{
				view.LogLuminance = frame.CreateTarget("Luminance", Format::R16F, 256, 256, 9,
					TextureUse_Sampled | TextureUse_Target | TextureUse_AutoMips);
				view.Adapted[0] = frame.CreateTarget("Adapted", Format::R16F, 1, 1);
				view.Adapted[1] = frame.CreateTarget("Adapted", Format::R16F, 1, 1);
			}
			PassConstants options;
			frame.Device.SetTexture(0, frame.Picture, Frame::Smooth);
			DrawPost(frame, view.LogLuminance.get(), frame.Screen("Post.hlsl", "PASS_LOGLUM"), options);
			frame.Device.SetTargets({});
			frame.Device.GenerateMips(*view.LogLuminance);

			const int next = 1 - view.AdaptedAt;
			options.Option[0] = vec4(frame.Setup->Delta, 8.0f, view.HasAdapted ? 1.0f : 0.0f, 0.0f);
			frame.Device.SetTexture(0, view.LogLuminance.get(), Frame::Smooth);
			frame.Device.SetTexture(1, view.Adapted[view.AdaptedAt].get(), Frame::Exact);
			DrawPost(frame, view.Adapted[next].get(), frame.Screen("Post.hlsl", "PASS_ADAPT"), options);
			view.AdaptedAt = next;
			view.HasAdapted = true;
			frame.Give("Exposure", view.Adapted[next].get());
		}

		void Programs(Frame&, std::vector<ProgramDesc>& programs) override
		{
			AddScreens(programs, "Post.hlsl", { "PASS_LOGLUM", "PASS_ADAPT" });
		}
	};

	// The glow around what is very bright, from ever smaller copies of the scene.
	class BloomPass : public Pass
	{
	public:
		BloomPass()
		{
			Reads = { "Scene" };
			Writes = { "Bloom" };
		}

		bool Wanted(Frame& frame) override
		{
			return frame.Settings().Bloom && frame.Settings().BloomIntensity > 0.0f;
		}

		void Draw(Frame& frame) override
		{
			ViewTargets& view = *frame.View;
			uint32_t width = view.Width;
			uint32_t height = view.Height;
			RHI::Texture* source = frame.Picture;
			PassConstants options;
			size_t used = 0;

			for (; used < std::size(view.Bright) && std::min(width, height) > 8; used++)
			{
				const vec2 texel = 1.0f / vec2(static_cast<float>(width), static_cast<float>(height));
				width = std::max(width / 2, 1u);
				height = std::max(height / 2, 1u);

				if (!view.Bright[used])
					view.Bright[used] = frame.CreateTarget("Bloom", Format::RGBA16F, width, height);

				options.Option[0] = used ? vec4(texel, 0.0f, 0.0f) : vec4(frame.Settings().BloomThreshold, texel, 0.0f);
				Step(frame, view.Bright[used].get(), source, used ? "PASS_DOWN" : "PASS_BRIGHT", options);
				source = view.Bright[used].get();
			}
			for (size_t i = used; i-- > 1;)
			{
				const TextureDesc& from = view.Bright[i]->Desc;
				options.Option[0] =
					vec4(1.0f / static_cast<float>(from.Width), 1.0f / static_cast<float>(from.Height), 0.0f, 0.0f);
				Step(frame, view.Bright[i - 1].get(), view.Bright[i].get(), "PASS_UP", options, BlendMode::Additive);
			}
			if (used)
				frame.Give("Bloom", view.Bright[0].get());
		}

		void Programs(Frame&, std::vector<ProgramDesc>& programs) override
		{
			AddScreens(programs, "Post.hlsl", { "PASS_BRIGHT", "PASS_DOWN", "PASS_UP" });
		}

	private:
		// The target was the source of the step before, so it is let go of first.
		static void Step(Frame& frame, RHI::Texture* target, RHI::Texture* source, const char* pass,
			const PassConstants& options, BlendMode blend = BlendMode::Opaque)
		{
			frame.Device.SetTexture(0, nullptr);
			frame.SetTarget(target);
			frame.Device.SetTexture(0, source, Frame::Smooth);
			DrawPost(frame, target, frame.Screen("Post.hlsl", pass), options, blend);
		}
	};

	// The values and textures of several shader parts, one after the other.
	static void BindParts(Frame& frame, std::span<const ShownPart* const> parts, uint32_t texture)
	{
		std::vector<vec4> values;
		for (const ShownPart* part : parts)
		{
			values.insert(values.end(), part->Values.begin(), part->Values.end());
			for (const std::string& name : part->Textures)
			{
				RHI::Texture* found = frame.Find(name);
				frame.Device.SetTexture(texture++, found ? found : frame.Assets.White(), { Filter::Linear });
			}
		}
		if (!values.empty())
			frame.Device.SetConstants(2, values.data(), static_cast<uint32_t>(values.size() * sizeof(vec4)));
	}

	static void BindScene(Frame& frame)
	{
		frame.Device.SetTexture(4, frame.Get("Depth", frame.Assets.Black()), Frame::Exact);
		frame.Device.SetTexture(5, frame.Get("Normal", frame.Assets.Black()), Frame::Exact);
	}

	// Turns the light into colours. Effects that only change colours come along, at no pass of their own.
	class TonePass : public Pass
	{
	public:
		TonePass()
		{
			Reads = { "Scene", "Exposure?", "Bloom?", "Depth?", "Normal?" };
			Writes = { "Output" };
		}

		void Draw(Frame& frame) override
		{
			const RenderSettings& settings = frame.Settings();
			const World::EnvironmentComponent& env = *frame.Environment;
			RHI::Texture* exposure = frame.Get("Exposure");
			PassConstants options;

			if (Stamp != frame.LookStamp())
			{
				Stamp = frame.LookStamp();
				Parts = PartsOf(frame);
				Program = frame.Program(DescOf(Parts));
			}
			options.Option[0] =
				vec4(settings.BloomIntensity, env.Exposure, env.Vignette, settings.ToneMap ? 1.0f : 0.0f);
			options.Option[1] = vec4(env.Tint, exposure ? 1.0f : 0.0f);
			options.Option[2] = vec4(env.Brightness, env.Contrast, env.Saturation, env.Hue);
			options.Option[3] = vec4(settings.Dither ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);

			frame.Device.SetTexture(0, frame.Picture, Frame::Exact);
			frame.Device.SetTexture(1, frame.Get("Bloom", frame.Assets.Black()), Frame::Smooth);
			frame.Device.SetTexture(2, exposure ? exposure : frame.Assets.White(), Frame::Exact);
			if (!Parts.empty())
			{
				BindScene(frame);
				BindParts(frame, Parts, 6);
			}
			frame.Picture = frame.Colors();
			DrawPost(frame, frame.Picture, Program, options);
		}

		void Programs(Frame& frame, std::vector<ProgramDesc>& programs) override
		{
			programs.push_back(DescOf(PartsOf(frame)));
		}

	private:
		uint32_t Stamp = 0;
		RHI::Program* Program = nullptr;
		std::vector<const ShownPart*> Parts; // The curve if it is not the usual one, then the effects.

		static std::vector<const ShownPart*> PartsOf(Frame& frame)
		{
			std::vector<const ShownPart*> parts;
			if (frame.Tone())
				parts.push_back(&frame.Tone());
			for (const ShownPart& effect : frame.Effects())
			{
				if (effect.Part->Has("Draw"))
					break;
				parts.push_back(&effect);
			}
			return parts;
		}

		static ProgramDesc DescOf(std::span<const ShownPart* const> parts)
		{
			ProgramDesc desc = Frame::ScreenDesc("Post.hlsl", "PASS_COMPOSITE");
			if (parts.empty())
				return desc;

			const ShownPart* tone = parts.front()->Part->Slot == Assets::PartSlot::Tone ? parts.front() : nullptr;
			desc.Macros.push_back({ "PART_EFFECT" });
			desc.Swaps.push_back({ "TonePart.hlsli", Look::WriteTone(tone, parts.subspan(tone ? 1 : 0)) });
			return desc;
		}
	};

	// Effects that draw the whole picture anew, each with those behind it that only change its colours.
	class EffectsPass : public Pass
	{
	public:
		EffectsPass()
		{
			Reads = { "Output", "Depth?", "Normal?" };
			Writes = { "Output" };
		}

		bool Wanted(Frame& frame) override
		{
			if (Stamp != frame.LookStamp())
			{
				Stamp = frame.LookStamp();
				Steps = StepsOf(frame);
				for (Step& step : Steps)
					step.Program = frame.Program(DescOf(step.Parts));
			}
			return !Steps.empty();
		}

		void Draw(Frame& frame) override
		{
			for (const Step& step : Steps)
			{
				if (!step.Program)
					continue;

				RHI::Texture* source = frame.Picture;
				frame.Device.SetTexture(0, nullptr);
				frame.SetTarget(frame.Colors(true));
				frame.Device.SetTexture(0, source, Frame::Smooth);
				BindScene(frame);
				BindParts(frame, step.Parts, 6);
				frame.DrawScreen(step.Program);
				frame.Picture = frame.Colors();
			}
		}

		void Programs(Frame& frame, std::vector<ProgramDesc>& programs) override
		{
			for (const Step& step : StepsOf(frame))
				programs.push_back(DescOf(step.Parts));
		}

	private:
		struct Step
		{
			std::vector<const ShownPart*> Parts;
			RHI::Program* Program = nullptr;
		};

		uint32_t Stamp = 0;
		std::vector<Step> Steps;

		static std::vector<Step> StepsOf(Frame& frame)
		{
			std::vector<Step> steps;
			for (const ShownPart& effect : frame.Effects())
			{
				if (effect.Part->Has("Draw"))
					steps.emplace_back();
				if (!steps.empty())
					steps.back().Parts.push_back(&effect);
			}
			return steps;
		}

		static ProgramDesc DescOf(std::span<const ShownPart* const> parts)
		{
			ProgramDesc desc = Frame::ScreenDesc("Post.hlsl", "PASS_EFFECT");
			desc.Macros.push_back({ "PART_EFFECT" });
			desc.Swaps.push_back({ "TonePart.hlsli", Look::WriteEffect(parts) });
			return desc;
		}
	};

	// Softens edges in the finished picture, where no earlier frames can.
	class EdgesPass : public Pass
	{
	public:
		EdgesPass()
		{
			Reads = { "Output" };
			Writes = { "Output" };
		}

		bool Wanted(Frame& frame) override
		{
			const AntiAliasing smooth = frame.Settings().Smooth;
			return smooth == AntiAliasing::FXAA || (smooth == AntiAliasing::TAA && !frame.Get("Velocity"));
		}

		void Draw(Frame& frame) override
		{
			frame.Device.SetTexture(0, nullptr);
			RHI::Texture* source = frame.Picture;
			frame.SetTarget(frame.Colors(true));
			frame.Device.SetTexture(0, source, Frame::Smooth);
			DrawPost(frame, frame.Colors(), frame.Screen("Post.hlsl", "PASS_FXAA"), {});
			frame.Picture = frame.Colors();
			frame.Device.SetTexture(0, nullptr);
			frame.Device.SetTexture(1, nullptr);
		}

		void Programs(Frame&, std::vector<ProgramDesc>& programs) override
		{
			AddScreens(programs, "Post.hlsl", { "PASS_FXAA" });
		}
	};

	std::span<const PassType> PostPasses()
	{
		static constexpr PassType passes[] = { { "Occlusion", MakePass<OcclusionPass> },
			{ "Smoothing", MakePass<SmoothingPass> }, { "Exposure", MakePass<ExposurePass> },
			{ "Bloom", MakePass<BloomPass> }, { "Tone", MakePass<TonePass> }, { "Effects", MakePass<EffectsPass> },
			{ "Edges", MakePass<EdgesPass> } };
		return passes;
	}
}
