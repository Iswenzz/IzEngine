#pragma once
#include "Engine/Common.hpp"

#include "Engine/Play/Game.hpp"
#include "Engine/Renderer/3D/SceneRenderer.hpp"
#include "Engine/Scene/Package.hpp"

namespace IzEngine
{
	struct PlayerOptions
	{
		std::filesystem::path Package; // Without one, that which lies beside the program and has its name.
		std::filesystem::path Picture; // For a test: plays for a while without a window, and keeps the last picture.
		float Seconds = 1.0f;
	};

	// Loads a package on a thread of its own, then plays it until the window is closed.
	class Player
	{
	public:
		static int Run(PlayerOptions options);

		Player(const World::Package& package, std::filesystem::path saves, bool heard);
		~Player();

		void Render();
		bool IsLoaded() const;
		const std::string& Fault() const;

	private:
		Render::SceneRenderer Painter{ *Renderer::Device() };
		Render::ViewTargets Targets;
		Render::RenderSettings Look;
		Ref<Play::PrefabStore> Prefabs = CreateRef<Play::PrefabStore>();
		Ref<Audio::Mixer> Mixer;
		Ref<World::Scene> Scene;
		Ref<Job> Loading;
		Scope<Play::Game> Game;
		std::string Wrong;
		std::filesystem::path Saves;
		Camera From;
		bool Paused = false;

		void Begin(const std::string& scene);
		void Steer();
		void DrawText(const std::string& line, const std::string& below = {});
	};
}
