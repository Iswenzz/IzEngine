#pragma once
#include "Controls.hpp"
#include "Prefabs.hpp"
#include "ShapeStore.hpp"

#include "Engine/Audio/Audio.hpp"
#include "Engine/Renderer/Camera/Camera.hpp"
#include "Engine/Renderer/Device/Texture.hpp"
#include "Engine/Scene/Scene.hpp"

namespace IzEngine::Play
{
	class Game;

	// Something that runs while a scene is played, made anew for every game.
	class API System
	{
	public:
		System() = default;
		virtual ~System() = default;
		System(const System&) = delete;
		System& operator=(const System&) = delete;

		virtual void Begin(Game& game);
		virtual void Step(Game& game, float delta);	 // Always as long, as often as time needs.
		virtual void Frame(Game& game, float delta); // Once for each picture, after its steps.
		virtual void Draw(Game& game);				 // Over the picture, with Draw2D.
	};

	// The systems of a game run in their order: physics is at 100, characters at 200, the game's own code at 300,
	// animations at 400 and sounds at 500.
	struct SystemType
	{
		std::string Name;
		std::string Help;
		int Order = 0;
		std::function<Scope<System>()> Create;
	};

	struct GameOptions
	{
		std::string Solver;		// The newest there is without a name.
		Camera From;			// Where the player begins in a scene that does not say it,
		bool Here = false;		// or in any.
		Ref<ShapeStore> Shapes; // Of the last game, to begin the next one sooner.
		Ref<PrefabStore> Prefabs;
		Ref<Audio::Mixer> Mixer;	 // Nothing is heard without one.
		std::filesystem::path Saves; // A folder. Nothing is kept without one.
	};

	struct Sight
	{
		World::Entity* Entity = nullptr;
		float Distance = 0.0f;
		vec3 Position = vec3(0.0f);
		vec3 Normal = vec3(0.0f);
	};

	// A place on something solid that is within reach.
	struct Surface
	{
		World::Entity* Entity = nullptr;
		vec3 Position = vec3(0.0f);
		vec3 Normal = vec3(0.0f); // Away from it.
		float Depth = 0.0f;		  // How far it reaches into the ball that was asked for.
		vec3 Velocity = vec3(0.0f);
	};

	// Runs a scene and changes it. Whoever wants it back as it was plays a copy.
	class API Game
	{
	public:
		static constexpr float StepTime = 1.0f / 120.0f;

		Controls Wanted;
		Camera View;				 // What the player sees.
		Scope<Physics::Space> Space; // None without a solver: then nothing falls and nothing is solid.

		explicit Game(World::Scene& scene, GameOptions options = {});
		~Game();
		Game(const Game&) = delete;
		Game& operator=(const Game&) = delete;

		void Update(float delta);
		void Draw(RHI::Texture& picture);
		World::Scene& Scene() const;
		const GameOptions& Options() const;
		const Physics::Solver* Solver() const;
		float Time() const;
		uint32_t Entered() const;
		float Blend() const;

		World::Entity* Player() const;
		bool Holds(std::string_view action) const;
		bool Pressed(std::string_view action) const;

		World::Entity& Spawn(const std::string& prefab, const World::Transform& at, World::Entity* parent = nullptr);
		void Destroy(const World::Entity& entity);
		void Enter(const std::string& scene);
		std::optional<Sight> Trace(const vec3& from, const vec3& to, const World::Entity* ignored = nullptr) const;
		std::vector<Surface> Around(const vec3& center, float radius, const World::Entity* ignored = nullptr);
		void Place(World::Entity& entity, const vec3& position, const glm::quat& rotation);
		vec3 Velocity(const World::Entity& entity) const;
		void SetVelocity(const World::Entity& entity, const vec3& velocity);
		void Push(const World::Entity& entity, const vec3& impulse);
		void MakeSound(const std::string& sound, const std::optional<vec3>& at = {}, float volume = 1.0f,
			float radius = 0.0f);
		void MakeSound(const World::Entity& entity);
		nlohmann::json Load(const std::string& name) const;
		void Save(const std::string& name, const nlohmann::json& value) const;

		template <typename T>
		T* Find() const
		{
			for (const Scope<System>& system : Systems)
			{
				if (T* found = dynamic_cast<T*>(system.get()))
					return found;
			}
			return nullptr;
		}

	private:
		World::Scene& Played;
		GameOptions Chosen;
		const Physics::Solver* Library = nullptr;
		std::vector<Scope<System>> Systems;
		std::vector<World::EntityId> Leaving;
		std::set<std::string, std::less<>> Held;
		std::set<std::string, std::less<>> Fresh; // Pressed since the last step.
		uint64_t Steps = 0;
		uint32_t Changes = 0;
		float Behind = 0.0f; // Time that is not a whole step yet.
		Scope<World::Scene> Next;
		std::map<float, Ref<Physics::Shape>> Balls; // By their radius.

		std::filesystem::path SaveFile(const std::string& name) const;
		void Start();
		void Stop();
		void Clean();
	};
}
