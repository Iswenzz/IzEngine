#pragma once
#include "Engine/Assets/Asset.hpp"

namespace IzEngine::Audio
{
	struct VoiceDesc
	{
		Ref<const Assets::Sound> Sound;
		std::optional<vec3> Position; // Without one it is as loud everywhere.
		float Radius = 25.0f;		  // From there on it is not heard any more.
		float Volume = 1.0f;
		float Pitch = 1.0f;
		bool Loop = false;
	};

	// One sound while it is played. Letting go of it ends it.
	class API Voice
	{
	public:
		Voice() = default;
		virtual ~Voice() = default;
		Voice(const Voice&) = delete;
		Voice& operator=(const Voice&) = delete;

		virtual void Place(const vec3& position) = 0;
		virtual void SetVolume(float volume) = 0;
		virtual void SetPitch(float pitch) = 0;
		virtual bool IsOver() const = 0;
	};

	// Plays any number of sounds at once, as heard from one place.
	class API Mixer
	{
	public:
		Mixer() = default;
		virtual ~Mixer() = default;
		Mixer(const Mixer&) = delete;
		Mixer& operator=(const Mixer&) = delete;

		virtual Scope<Voice> Play(const VoiceDesc& desc, std::string& error) = 0;
		virtual void Listen(const vec3& position, const vec3& forward, const vec3& up) = 0;
		virtual void SetVolume(float volume) = 0;
		virtual void SetPaused(bool paused) = 0;
		virtual bool IsSilent() const = 0;
		virtual void Advance(float seconds, std::vector<float>* out = nullptr) = 0;
	};

	struct MixerDesc
	{
		bool Silent = false; // Without a device: time goes on, and samples come out, only with Advance.
		uint32_t Rate = 48000;
	};

	// A library that plays sounds, registered like everything else a plugin can bring.
	struct Driver
	{
		std::string Name;
		std::string Help;
		std::function<Scope<Mixer>(const MixerDesc& desc, std::string& error)> Create;
	};

	class API Drivers
	{
	public:
		static const Driver* Find(const std::string& name = {}); // The newest of all without a name.
		static std::vector<std::string> Names();
	};
}
