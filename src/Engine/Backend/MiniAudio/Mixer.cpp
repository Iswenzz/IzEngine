#include "Mixer.hpp"

#include "Library.hpp"

namespace IzEngine::Audio
{
	constexpr float LoudUpTo = 0.1f; // Of the radius.

	// Lives as long as the last of its voices.
	struct MiniEngine
	{
		ma_engine Engine = {};
		bool Silent = false;
		bool Ready = false;

		~MiniEngine()
		{
			if (Ready)
				ma_engine_uninit(&Engine);
		}
	};

	class MiniVoice : public Voice
	{
	public:
		MiniVoice(Ref<MiniEngine> engine, Ref<const Assets::Sound> sound)
			: Home(std::move(engine)), Source(std::move(sound))
		{
		}

		~MiniVoice() override
		{
			if (Playing)
				ma_sound_uninit(&Sound);
			if (Decoding)
				ma_decoder_uninit(&Decoder);
		}

		ma_result Start(const VoiceDesc& desc)
		{
			ma_result result = ma_decoder_init_memory(Source->Data.data(), Source->Data.size(), nullptr, &Decoder);
			if (result != MA_SUCCESS)
				return result;
			Decoding = true;

			const ma_uint32 flags = desc.Position ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION;
			result = ma_sound_init_from_data_source(&Home->Engine, &Decoder, flags, nullptr, &Sound);
			if (result != MA_SUCCESS)
				return result;
			Playing = true;

			if (desc.Position)
			{
				const float radius = std::max(desc.Radius, 0.01f);
				ma_sound_set_attenuation_model(&Sound, ma_attenuation_model_linear);
				ma_sound_set_min_distance(&Sound, radius * LoudUpTo);
				ma_sound_set_max_distance(&Sound, radius);
				ma_sound_set_doppler_factor(&Sound, 0.0f);
				Place(*desc.Position);
			}
			SetVolume(desc.Volume);
			SetPitch(desc.Pitch);
			ma_sound_set_looping(&Sound, desc.Loop);
			return ma_sound_start(&Sound);
		}

		void Place(const vec3& position) override
		{
			ma_sound_set_position(&Sound, position.x, position.y, position.z);
		}

		void SetVolume(float volume) override
		{
			ma_sound_set_volume(&Sound, std::max(volume, 0.0f));
		}

		void SetPitch(float pitch) override
		{
			ma_sound_set_pitch(&Sound, std::clamp(pitch, 0.01f, 100.0f));
		}

		bool IsOver() const override
		{
			return ma_sound_at_end(&Sound);
		}

	private:
		Ref<MiniEngine> Home;
		Ref<const Assets::Sound> Source; // Decoded while it is played.
		ma_decoder Decoder = {};
		ma_sound Sound = {};
		bool Decoding = false;
		bool Playing = false;
	};

	Scope<Mixer> MiniMixer::Create(const MixerDesc& desc, std::string& error)
	{
		const Ref<MiniEngine> engine = CreateRef<MiniEngine>();
		engine->Silent = desc.Silent;
		ma_engine_config config = ma_engine_config_init();
		config.channels = 2;
		config.sampleRate = desc.Rate;
		config.noDevice = desc.Silent;

		if (const ma_result result = ma_engine_init(&config, &engine->Engine); result != MA_SUCCESS)
		{
			error = std::format("no sound can be played: {}", ma_result_description(result));
			return nullptr;
		}
		engine->Ready = true;
		return CreateScope<MiniMixer>(engine);
	}

	MiniMixer::MiniMixer(Ref<MiniEngine> engine) : Home(std::move(engine)) { }

	Scope<Voice> MiniMixer::Play(const VoiceDesc& desc, std::string& error)
	{
		if (!desc.Sound || desc.Sound->Data.empty())
		{
			error = "the sound is empty";
			return nullptr;
		}
		Scope<MiniVoice> voice = CreateScope<MiniVoice>(Home, desc.Sound);
		if (const ma_result result = voice->Start(desc); result != MA_SUCCESS)
		{
			error = std::format("{} cannot be played: {}", desc.Sound->Id, ma_result_description(result));
			return nullptr;
		}
		return voice;
	}

	void MiniMixer::Listen(const vec3& position, const vec3& forward, const vec3& up)
	{
		ma_engine_listener_set_position(&Home->Engine, 0, position.x, position.y, position.z);
		ma_engine_listener_set_direction(&Home->Engine, 0, forward.x, forward.y, forward.z);
		ma_engine_listener_set_world_up(&Home->Engine, 0, up.x, up.y, up.z);
	}

	void MiniMixer::SetVolume(float volume)
	{
		ma_engine_set_volume(&Home->Engine, std::max(volume, 0.0f));
	}

	void MiniMixer::SetPaused(bool paused)
	{
		if (paused == std::exchange(Paused, paused) || Home->Silent)
			return;
		paused ? ma_engine_stop(&Home->Engine) : ma_engine_start(&Home->Engine);
	}

	bool MiniMixer::IsSilent() const
	{
		return Home->Silent;
	}

	// A device asks for its samples by itself.
	void MiniMixer::Advance(float seconds, std::vector<float>* out)
	{
		if (!Home->Silent || Paused)
			return;

		constexpr size_t most = 4096;
		size_t left = static_cast<size_t>(
			std::max(std::lround(seconds * static_cast<float>(ma_engine_get_sample_rate(&Home->Engine))), 0l));
		std::vector<float> samples(std::min(left, most) * 2);
		while (left)
		{
			ma_uint64 read = 0;
			ma_engine_read_pcm_frames(&Home->Engine, samples.data(), std::min(left, most), &read);
			if (!read)
				return;
			if (out)
				out->insert(out->end(), samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(read * 2));
			left -= static_cast<size_t>(read);
		}
	}
}
