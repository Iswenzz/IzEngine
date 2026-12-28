#include "Frame.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Plugins/Registry.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"

namespace IzEngine::Render
{
	using namespace RHI;
	using Assets::PartSlot;

	static constexpr size_t MaxModels = 8;
	static constexpr size_t LightingRegisters = ConstantRegisters[3] - 4;

	const ShownPart& Frame::Tone() const
	{
		return ToneShown;
	}

	std::span<const ShownPart> Frame::Effects() const
	{
		return EffectsShown;
	}

	// Another number whenever the scene is to look another way, for passes that keep their programs.
	uint32_t Frame::LookStamp() const
	{
		return Stamp;
	}

	// One that has more to say than there is room for is left out.
	static ShownPart ShowWithin(PartSlot slot, const Pick& pick, size_t registers, size_t textures)
	{
		ShownPart shown = Look::Show(slot, pick);
		if (shown.Values.size() <= registers && shown.Textures.size() <= textures)
			return shown;

		Log::WriteLine(Channel::Error, "Shader {} has more values than the {} registers and {} textures left for it",
			pick.Name, registers, textures);
		return {};
	}

	static bool SameNames(const std::vector<Pick>& a, const std::vector<Pick>& b)
	{
		return std::ranges::equal(a, b, {}, &Pick::Name, &Pick::Name);
	}

	void Frame::JoinLightingValues()
	{
		LightingValues.clear();
		for (const ShownPart& model : Models)
			LightingValues.insert(LightingValues.end(), model.Values.begin(), model.Values.end());
	}

	// Only numbers changed, as they may in every frame of a game: no text is written and no program looked up.
	void Frame::TakeValues()
	{
		if (SurfaceShown)
		{
			Look::Pack(*SurfaceShown, LookPicks[0].Values);
			const Assets::ShaderPart& part = *SurfaceShown->Part;
			if (part.Has("Move") || part.Has("Vertex") || part.Has("Cut"))
				SunDrawn.Whole = LampsDrawn.Whole = false;
		}
		if (Models.front() && Models.front().Part->Name == LookPicks[1].Name)
			Look::Pack(Models.front(), LookPicks[1].Values);
		if (ToneShown)
			Look::Pack(ToneShown, LookPicks[2].Values);

		// Those that did not fit are not among them.
		auto shown = EffectsShown.begin();
		for (const Pick& pick : EffectPicks)
		{
			if (shown != EffectsShown.end() && shown->Part->Name == pick.Name)
				Look::Pack(*shown++, pick.Values);
		}
		JoinLightingValues();
	}

	// Works out which shader parts the scene and its materials ask for, but only when something about that changed.
	void Frame::ResolveLook(const Pipeline& pipeline)
	{
		const uint32_t version = Registry::Version() + Shaders::Version();
		const World::EnvironmentComponent& env = *Environment;
		const auto chosen = [](const Pick& own, const Pick& usual) -> const Pick&
		{ return own.Name.empty() ? usual : own; };

		const Pick& surface = chosen(env.Surface, pipeline.Surface);
		const Pick& lighting = chosen(env.Lighting, pipeline.Lighting);
		const Pick& tone = chosen(env.Tone, pipeline.Tone);
		const std::vector<Pick>& effects = env.Effects.empty() ? pipeline.Effects : env.Effects;

		const bool same = LookFrom == &pipeline && LookVersion == version && LookPicks[0] == surface
			&& LookPicks[1] == lighting && LookPicks[2] == tone && EffectPicks == effects;
		if (same && LookEdition == Layout.Edition)
			return;

		if (LookFrom == &pipeline && LookVersion == version && LookEdition == Layout.Edition
			&& LookPicks[0].Name == surface.Name && LookPicks[1].Name == lighting.Name && LookPicks[2].Name == tone.Name
			&& SameNames(EffectPicks, effects))
		{
			LookPicks[0] = surface;
			LookPicks[1] = lighting;
			LookPicks[2] = tone;
			EffectPicks = effects;
			TakeValues();
			return;
		}

		if (!same)
		{
			if (LookVersion != version)
			{
				Device.SetProgram(nullptr);
				Programs.clear();
				Screens.clear();
				SurfaceTexts.clear();
			}
			LookPicks[0] = surface;
			LookPicks[1] = lighting;
			LookPicks[2] = tone;
			EffectPicks = effects;

			LookKey = std::hash<std::string>()(
				std::format("{} {} {} {}", pipeline.Name, version, surface.Name, lighting.Name));
			SunDrawn.Whole = LampsDrawn.Whole = false;

			ShownPart everywhere = ShowWithin(PartSlot::Surface, surface, ConstantRegisters[2], 3);
			SurfaceShown = everywhere ? CreateRef<ShownPart>(std::move(everywhere)) : nullptr;
			ToneShown = ShowWithin(PartSlot::Tone, tone, ConstantRegisters[2], 1);
			EffectsShown.clear();

			size_t left = ConstantRegisters[2] - ToneShown.Values.size();
			size_t textures = 8;
			for (const Pick& pick : effects)
			{
				ShownPart effect = ShowWithin(PartSlot::Effect, pick, left, textures);
				if (!effect)
					continue;

				left -= effect.Values.size();
				textures -= effect.Textures.size();
				EffectsShown.push_back(std::move(effect));
			}
		}
		LookFrom = &pipeline;
		LookVersion = version;
		LookEdition = Layout.Edition;
		Stamp++;

		Models.clear();
		ShownPart usual = ShowWithin(PartSlot::Lighting, lighting, LightingRegisters, 1);
		Models.push_back(usual ? std::move(usual) : Look::Show(PartSlot::Lighting, { "Physical" }));

		std::map<const Assets::Material*, Ref<ShownPart>> shown;

		for (Batch& batch : Layout.Batches)
		{
			const Assets::Material& material = *batch.Material;
			std::ranges::fill(batch.Programs | std::views::join, nullptr);
			batch.Shader = SurfaceShown;
			batch.Model = 0;

			if (!material.Shader.Name.empty())
			{
				const auto [it, fresh] = shown.try_emplace(&material);
				if (fresh)
				{
					ShownPart part = ShowWithin(PartSlot::Surface, material.Shader, ConstantRegisters[2], 3);
					it->second = part ? CreateRef<ShownPart>(std::move(part)) : SurfaceShown;
				}
				batch.Shader = it->second;
			}
			if (batch.Shader)
				SurfaceTexts.try_emplace(batch.Shader->Part->Revision, Look::WriteSurface(*batch.Shader->Part));
			if (!material.Lighting.empty())
				batch.Model = ModelOf(material.Lighting);
		}
		JoinLightingValues();

		const bool plain = Models.size() == 1 && Models.front().Part
			&& Models.front().Part == Assets::ShaderParts::Find(PartSlot::Lighting, "Physical");
		LightingText = plain || !Models.front() ? std::string() : Look::WriteLighting(Models);
	}

	// The number of a material's own lighting among those this scene needs, or the scene's.
	int Frame::ModelOf(const std::string& lighting)
	{
		const auto known = std::ranges::find_if(Models,
			[&](const ShownPart& model) { return model.Part && model.Part->Name == lighting; });
		if (known != Models.end())
			return static_cast<int>(known - Models.begin());

		size_t used = 0;
		bool textured = false;
		for (const ShownPart& model : Models)
		{
			used += model.Values.size();
			textured |= !model.Textures.empty();
		}
		ShownPart model = ShowWithin(PartSlot::Lighting, { lighting }, LightingRegisters - used, textured ? 0 : 1);
		if (!model || Models.size() == MaxModels)
			return 0;

		Models.push_back(std::move(model));
		return static_cast<int>(Models.size() - 1);
	}

	// Leaves a program as it is where the scene is lit the usual way.
	void Frame::WithLighting(ProgramDesc& desc) const
	{
		if (LightingText.empty())
			return;

		desc.Swaps.push_back({ "LightingPart.hlsli", LightingText });
		if (Models.size() > 1)
			desc.Macros.push_back({ "LIGHT_MODELS" });
	}

	// A pass over the surface pictures that knows how they are lit.
	ProgramDesc Frame::LitDesc(const char* pass) const
	{
		ProgramDesc desc = ScreenDesc("Deferred.hlsl", pass);
		WithLighting(desc);
		return desc;
	}

	Program* Frame::LitScreen(const char* pass)
	{
		KeptProgram& kept = LitScreens[pass];
		if (kept.Stamp != Stamp)
			kept = { Program(LitDesc(pass)), Stamp };
		return kept.Program;
	}

	// Its values, and its textures from that slot on.
	void Frame::BindPart(const ShownPart& part, uint32_t slot)
	{
		if (!part.Values.empty())
			Device.SetConstants(2, part.Values.data(), static_cast<uint32_t>(part.Values.size() * sizeof(vec4)));
		for (const std::string& name : part.Textures)
		{
			RHI::Texture* found = Find(name);
			Device.SetTexture(slot++, found ? found : Assets.White(), { Filter::Anisotropic });
		}
	}
}
