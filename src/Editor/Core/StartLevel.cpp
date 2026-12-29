#include "StartLevel.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Renderer/Camera/Camera.hpp"

namespace IzEngine::Editor
{
	using World::Entity;

	struct LevelPiece
	{
		const char* Group;
		const char* Name;
		const char* Shape;
		const char* Material;
		vec3 Place; // The middle of its underside.
		vec3 Size;
		float Turn = 0.0f; // Degrees around the upright.
	};

	constexpr LevelPiece Pieces[] = {
		{ "", "Floor", "Cube", "Grid", { 0.0f, -0.5f, 0.0f }, { 48.0f, 0.5f, 40.0f } },

		{ "Walls", "North", "Cube", "Grid Light", { 0.0f, 0.0f, -20.25f }, { 49.0f, 4.0f, 0.5f } },
		{ "Walls", "South", "Cube", "Grid Light", { 0.0f, 0.0f, 20.25f }, { 49.0f, 4.0f, 0.5f } },
		{ "Walls", "West", "Cube", "Grid Light", { -24.25f, 0.0f, 0.0f }, { 0.5f, 4.0f, 40.0f } },
		{ "Walls", "East", "Cube", "Grid Light", { 24.25f, 0.0f, 0.0f }, { 0.5f, 4.0f, 40.0f } },

		{ "Deck", "Deck", "Cube", "Grid Light", { 17.0f, 0.0f, -13.5f }, { 14.0f, 3.0f, 13.0f } },
		{ "Deck", "Ramp", "Ramp", "Grid Light", { 6.0f, 0.0f, -16.0f }, { 8.0f, 3.0f, 4.0f } },
		{ "Deck", "Rail", "Cube", "Grid Light", { 14.0f, 3.0f, -7.25f }, { 8.0f, 1.0f, 0.5f } },

		{ "Room", "Front Left", "Cube", "Grid Light", { -21.0f, 0.0f, 4.0f }, { 6.0f, 3.0f, 0.5f } },
		{ "Room", "Front Right", "Cube", "Grid Light", { -13.0f, 0.0f, 4.0f }, { 6.0f, 3.0f, 0.5f } },
		{ "Room", "Front Lintel", "Cube", "Grid Light", { -17.0f, 2.5f, 4.0f }, { 2.0f, 0.5f, 0.5f } },
		{ "Room", "Side Left", "Cube", "Grid Light", { -10.0f, 0.0f, 7.0f }, { 0.5f, 3.0f, 6.5f } },
		{ "Room", "Side Right", "Cube", "Grid Light", { -10.0f, 0.0f, 16.0f }, { 0.5f, 3.0f, 8.0f } },
		{ "Room", "Side Lintel", "Cube", "Grid Light", { -10.0f, 2.5f, 11.125f }, { 0.5f, 0.5f, 1.75f } },

		{ "Blocks", "Low", "Cube", "Grid Light", { -9.0f, 0.0f, -14.0f }, { 4.0f, 1.0f, 4.0f } },
		{ "Blocks", "Middle", "Cube", "Grid Light", { -13.0f, 0.0f, -14.0f }, { 4.0f, 2.0f, 4.0f } },
		{ "Blocks", "High", "Cube", "Grid Light", { -17.0f, 0.0f, -14.0f }, { 4.0f, 3.0f, 4.0f } },
		{ "Blocks", "Cover 1", "Cube", "Grid Light", { 6.0f, 0.0f, 5.0f }, { 5.0f, 1.0f, 0.5f } },
		{ "Blocks", "Cover 2", "Cube", "Grid Light", { 14.0f, 0.0f, 10.0f }, { 0.5f, 1.0f, 5.0f } },
		{ "Blocks", "Pillar 1", "Cylinder", "Grid Light", { -3.0f, 0.0f, -6.0f }, { 1.5f, 4.0f, 1.5f } },
		{ "Blocks", "Pillar 2", "Cylinder", "Grid Light", { 4.0f, 0.0f, -6.0f }, { 1.5f, 4.0f, 1.5f } },

		{ "Crates", "Crate 1", "Cube", "Cyan", { 1.0f, 0.0f, 3.0f }, { 1.0f, 1.0f, 1.0f }, 12.0f },
		{ "Crates", "Crate 2", "Cube", "Cyan", { 2.3f, 0.0f, 2.6f }, { 1.0f, 1.0f, 1.0f }, -8.0f },
		{ "Crates", "Crate 3", "Cube", "Cyan", { 1.6f, 1.0f, 2.8f }, { 1.0f, 1.0f, 1.0f }, 24.0f },
		{ "Crates", "Crate 4", "Cube", "Cyan", { -6.0f, 0.0f, -2.0f }, { 1.0f, 1.0f, 1.0f }, 35.0f },
		{ "Crates", "Crate 5", "Cube", "Cyan", { 15.0f, 3.0f, -12.0f }, { 1.0f, 1.0f, 1.0f }, 18.0f },
		{ "Crates", "Crate 6", "Cube", "Cyan", { -17.0f, 3.0f, -14.0f }, { 1.0f, 1.0f, 1.0f }, 5.0f },
		{ "Crates", "Ball", "Sphere", "Cyan", { 9.0f, 0.0f, 1.0f }, { 1.5f, 1.5f, 1.5f } },
	};

	static Entity* GroupOf(World::Scene& scene, const std::string& name)
	{
		if (name.empty())
			return nullptr;

		Entity* group = scene.FindByName(name);
		return group ? group : &scene.Create(name);
	}

	static void Add(World::Scene& scene, const LevelPiece& piece)
	{
		const std::string prefix = Assets::Shapes::Prefix;
		Entity& entity = scene.Create(piece.Name, GroupOf(scene, piece.Group));
		World::MeshComponent& mesh = *entity.Add<World::MeshComponent>();
		mesh.Mesh = prefix + piece.Shape;
		mesh.Material = prefix + piece.Material;
		if (piece.Group == std::string("Crates"))
			entity.Add<World::BodyComponent>();

		World::Transform place;
		place.Position = piece.Place + vec3(0.0f, piece.Size.y * 0.5f, 0.0f);
		place.Rotation = glm::angleAxis(glm::radians(piece.Turn), vec3(0.0f, 1.0f, 0.0f));
		place.Scale = piece.Size;
		entity.SetLocal(place);
	}

	void StartLevel::Build(World::Scene& scene)
	{
		scene.Create("Environment").Add<World::EnvironmentComponent>();

		Entity& player = scene.Create("Player");
		player.Add<World::CharacterComponent>();
		Camera way;
		way.Position = vec3(-5.0f, 0.0f, 13.0f);
		way.LookAt(vec3(4.0f, 0.0f, -8.0f));
		player.SetLocal({ .Position = way.Position, .Rotation = way.Rotation });

		Entity& eyes = scene.Create("Eyes", &player);
		eyes.Add<World::CameraComponent>()->Start = true;
		eyes.SetLocal({ .Position = vec3(0.0f, 1.65f, 0.0f) });

		for (const LevelPiece& piece : Pieces)
			Add(scene, piece);

		constexpr int steps = 9;
		constexpr float rise = 0.3f;
		constexpr float run = 0.4f;
		for (int i = 0; i < steps; i++)
		{
			const std::string name = std::format("Step {}", i + 1);
			const float away = (static_cast<float>(steps - i) - 0.5f) * run;
			Add(scene,
				{ "Stairs", name.c_str(), "Cube", "Grid Light", { 21.0f, 0.0f, -7.0f + away },
					{ 4.0f, rise * static_cast<float>(i + 1), run } });
		}
	}
}
