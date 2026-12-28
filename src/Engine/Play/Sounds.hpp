#pragma once
#include "Game.hpp"

#include <random>

namespace IzEngine::Play
{
	struct Emitter
	{
		World::EntityId Entity = 0;
		std::string Sound;
		Scope<Audio::Voice> Voice;
		float Next = 0.0f; // When it is to be heard again.
		bool InReach = false;
	};

	// Lets the scene be heard from where the player sees it.
	class API Sounds : public System
	{
	public:
		static constexpr size_t MostVoices = 64; // Of the scene, the nearest ones.
		static constexpr float DefaultRadius = 25.0f;

		void Frame(Game& game, float delta) override;
		void Play(const Game& game, const std::string& sound, const std::optional<vec3>& at, float volume,
			float radius);
		std::vector<std::string> Heard() const;

	private:
		std::unordered_map<const World::Component*, Emitter> Emitters;
		std::vector<Emitter> Once;
		std::set<std::string> Broken;
		std::minstd_rand Chance;

		Scope<Audio::Voice> Start(const Game& game, const std::string& sound, Audio::VoiceDesc desc);
		float Pause(float interval);
	};
}
