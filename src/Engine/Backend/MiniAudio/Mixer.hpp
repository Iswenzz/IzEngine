#pragma once
#include "Engine/Audio/Audio.hpp"

namespace IzEngine::Audio
{
	struct MiniEngine;

	class MiniMixer : public Mixer
	{
	public:
		static Scope<Mixer> Create(const MixerDesc& desc, std::string& error);

		explicit MiniMixer(Ref<MiniEngine> engine);

		Scope<Voice> Play(const VoiceDesc& desc, std::string& error) override;
		void Listen(const vec3& position, const vec3& forward, const vec3& up) override;
		void SetVolume(float volume) override;
		void SetPaused(bool paused) override;
		bool IsSilent() const override;
		void Advance(float seconds, std::vector<float>* out) override;

	private:
		Ref<MiniEngine> Home;
		bool Paused = false;
	};
}
