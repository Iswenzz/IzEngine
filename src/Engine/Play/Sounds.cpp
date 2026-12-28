#include "Sounds.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::Play
{
	struct Audible
	{
		Emitter* From = nullptr;
		const World::SoundComponent* Sound = nullptr;
		std::optional<vec3> Position;
		float Radius = 0.0f;
		float Distance = 0.0f; // In radii.
	};

	static float RadiusOf(float radius)
	{
		return radius > 0.0f ? radius : Sounds::DefaultRadius;
	}

	float Sounds::Pause(float interval)
	{
		return interval > 0.0f ? std::uniform_real_distribution(0.0f, interval)(Chance) : 0.0f;
	}

	// By its id, or by the name it has in its file.
	Scope<Audio::Voice> Sounds::Start(const Game& game, const std::string& sound, Audio::VoiceDesc desc)
	{
		if (Broken.contains(sound))
			return nullptr;

		const Assets::Library& library = game.Scene().Library;
		desc.Sound = library.FindSound(sound);
		if (!desc.Sound)
		{
			for (const std::string& id : library.Ids("Sound"))
			{
				if (const Ref<Assets::Sound> found = library.FindSound(id); found && found->Name == sound)
					desc.Sound = found;
			}
		}
		std::string error = std::format("there is no sound {}", sound);
		Scope<Audio::Voice> voice = desc.Sound ? game.Options().Mixer->Play(desc, error) : nullptr;
		if (!voice)
		{
			Broken.insert(sound);
			Log::WriteLine(Channel::Warning, "{}", error);
		}
		return voice;
	}

	void Sounds::Frame(Game& game, float delta)
	{
		Audio::Mixer* mixer = game.Options().Mixer.get();
		if (!mixer)
			return;

		const vec3 ears = game.View.Position;
		mixer->Listen(ears, game.View.Forward(), vec3(0.0f, 1.0f, 0.0f));

		for (auto& [component, emitter] : Emitters)
			emitter.InReach = false;

		std::vector<Audible> audible;
		for (const World::Component* component : game.Scene().Of(World::SoundComponent::TypeName))
		{
			const auto& sound = *static_cast<const World::SoundComponent*>(component->Object());
			const World::Entity& owner = *component->Owner;
			if (sound.Sound.empty() || sound.Kind == static_cast<int>(World::SoundKind::Cue) || !owner.IsShown())
				continue;

			Audible heard{ .Sound = &sound, .Radius = RadiusOf(sound.Radius) };
			if (sound.Kind == static_cast<int>(World::SoundKind::Point))
			{
				heard.Position = vec3(owner.World()[3]);
				heard.Distance = glm::distance(*heard.Position, ears) / heard.Radius;
				if (heard.Distance > 1.0f)
					continue;
			}
			Emitter& emitter = Emitters[component];
			if (emitter.Entity != owner.Id || emitter.Sound != sound.Sound)
				emitter = { .Entity = owner.Id, .Sound = sound.Sound, .Next = game.Time() + Pause(sound.Interval) };

			emitter.InReach = true;
			heard.From = &emitter;
			audible.push_back(heard);
		}
		std::erase_if(Emitters, [](const auto& item) { return !item.second.InReach; });
		std::ranges::stable_sort(audible, {}, &Audible::Distance);

		size_t voices = 0;
		for (const Audible& heard : audible)
		{
			Emitter& emitter = *heard.From;
			const float interval = heard.Sound->Interval;
			if (emitter.Voice && emitter.Voice->IsOver())
			{
				emitter.Voice.reset();
				emitter.Next = game.Time() + Pause(interval);
			}
			if (voices >= MostVoices)
				emitter.Voice.reset();
			else if (emitter.Voice)
			{
				emitter.Voice->SetVolume(heard.Sound->Volume);
				if (heard.Position)
					emitter.Voice->Place(*heard.Position);
			}
			else if (game.Time() >= emitter.Next)
				emitter.Voice = Start(game, emitter.Sound,
					{ .Position = heard.Position,
						.Radius = heard.Radius,
						.Volume = heard.Sound->Volume,
						.Loop = interval <= 0.0f });
			voices += emitter.Voice ? 1 : 0;
		}
		std::erase_if(Once, [](const Emitter& emitter) { return emitter.Voice->IsOver(); });
		mixer->Advance(delta);
	}

	void Sounds::Play(const Game& game, const std::string& sound, const std::optional<vec3>& at, float volume,
		float radius)
	{
		if (!game.Options().Mixer)
			return;
		if (Once.size() >= MostVoices)
			Once.erase(Once.begin());
		if (Scope<Audio::Voice> voice =
				Start(game, sound, { .Position = at, .Radius = RadiusOf(radius), .Volume = volume }))
			Once.push_back({ .Sound = sound, .Voice = std::move(voice) });
	}

	std::vector<std::string> Sounds::Heard() const
	{
		std::vector<std::string> names;
		for (const auto& [component, emitter] : Emitters)
		{
			if (emitter.Voice)
				names.push_back(emitter.Sound);
		}
		for (const Emitter& emitter : Once)
			names.push_back(emitter.Sound);

		std::ranges::sort(names);
		return names;
	}
}
