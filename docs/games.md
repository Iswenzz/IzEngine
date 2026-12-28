# Games

Any scene can be played in the Editor, also one that a plugin has read from another game. Code in C++ makes it a game,
and `File > Export > Game` a program of its own.

## Playing

| Key | What it does |
| --- | --- |
| `Alt+P` | Plays the scene. A camera or a character in it says where the player begins |
| `Alt+Shift+P` | Plays it from where the Editor's camera is |
| `W` `A` `S` `D`, mouse | Walk and look around |
| `Space`, `Ctrl`, `Shift` | Jump, crouch, run |
| `Escape` | Stops, and the scene is as it was before |

What can be seen is solid, and falls or moves only with a component that says so:

| Component | What it is |
| --- | --- |
| `Body` | Something that falls and is pushed, that code moves, or that only notices who comes through it |
| `Character` | Someone who walks. The player, or anyone else that code steers. A camera below it is its eyes |
| `Collision` | A shape that is solid and not seen. Imported maps bring theirs |
| `Sound` | A sound in a place, music or a background, always or from time to time |

A step of the world is 1/120 of a second whatever the frame rate, so a game goes the same way on every computer.

## Code

`Play > New C++ Code` makes a `Code` folder beside the scene, with an example. `Play` and `F7` compile it, and the Editor
loads it while it is open: what the components were set to stays. A mistake is named with its file and line, and the last
code that worked stays loaded. Visual Studio and CMake have to be installed.

What an entity does is a class. Its fields are set in the Editor, for each entity that has it:

```cpp
#include "Engine/Play/GameCode.hpp"

// Taken by whoever touches it.
class Coin : public Play::BehaviourOf<Coin>
{
public:
	static constexpr const char* TypeName = "Coin";
	static inline int Taken = 0;
	int Worth = 1;

	static std::vector<Property> Describe()
	{
		return { { .Name = "Worth", .Type = PropertyType::Int, .Access = AccessMember<&Coin::Worth>, .Max = 100.0f } };
	}

	void Begin(Play::Game&) override
	{
		Taken = 0;
	}

	void Step(Play::Game&, float delta) override
	{
		World::Transform place = Owner->Local();
		place.Rotation = glm::angleAxis(delta * 3.0f, vec3(0.0f, 1.0f, 0.0f)) * place.Rotation;
		Owner->SetLocal(place);
	}

	void Touched(Play::Game& game, const Play::Contact& contact) override
	{
		if (contact.Other != game.Player())
			return;

		Taken += Worth;
		game.MakeSound("coin");
		game.Destroy(*Owner);
	}
};

// On the player: shows how many there are.
class Purse : public Play::BehaviourOf<Purse>
{
public:
	static constexpr const char* TypeName = "Purse";

	static std::vector<Property> Describe()
	{
		return {};
	}

	void Draw(Play::Game&) override
	{
		Text(std::format("{} coins", Coin::Taken), FONT_OPENSANS, 20.0f, 20.0f, 1.4f, vec4(1.0f)).Render();
	}
};

IZ_BEHAVIOUR(Coin, "coins", "Taken by whoever touches it");
IZ_BEHAVIOUR(Purse, "wallet", "Shows how many coins were taken");
```

| Function | When it is called |
| --- | --- |
| `Begin` | Once, before its first step |
| `Step` | 120 times a second |
| `Frame` | Once for each picture |
| `Draw` | Over each picture, with [2D drawing, text and HUD elements](rendering.md) |
| `Touched`, `Parted` | When something begins or ends to touch it |

What a `Game` offers:

| Call | What it does |
| --- | --- |
| `Player()`, `View`, `Scene()`, `Time()` | The player, what they see, everything there is, and for how long it has been played |
| `Holds("Fire")`, `Pressed("Use")` | Whether the player holds a key, or has just pressed it |
| `Trace(from, to)` | What is in the way, where, and which way its surface faces |
| `Velocity`, `SetVelocity`, `Push`, `Place` | Reads and changes how something moves, or puts it elsewhere |
| `Spawn("Rocket", where)`, `Destroy(entity)` | Puts a prefab into the scene, or takes something out |
| `MakeSound("bang", where)` | Plays a sound of the scene by its name |

A prefab is a scene file beside this one. `File > Save Selection as Prefab` makes one.

Code can add keys, ways of moving and whole systems too, as a [plugin](plugins.md) does.
[Checks.cpp](../tests/features/Checks.cpp) uses all of it once, and the tests run it.

The Editor never runs code from a scene of someone else before you have built it once yourself.

## Exporting

`File > Export > Game` asks for a title and a window, and writes a folder that runs on any computer with Windows 10 or
newer:

| File | What it is |
| --- | --- |
| `Title.exe` | The player. `Escape` stops the time and gives the mouse back |
| `Title.izpack` | The scene with those of its assets that it uses, and the prefabs beside it |
| `Plugins/` | The game's code, and plugins that take part in a game. Importers stay behind |

Nothing of the sources goes along: neither the code nor the files that the scene was imported from. Before you give a game
away, make sure that you may give away the models and sounds in it.

## Parts of your own

Each part has a name, and the newest of a name is taken:

| Kind | What it is |
| --- | --- |
| `Play::Movement` | A way of moving, which a `Character` picks |
| `Play::Action` | Something a player can do, and its keys |
| `Play::SystemType` | Something that runs while a scene is played. Physics, characters, code, animations and sounds are such systems |
| `Physics::Solver` | Another physics library. The engine's own is [Jolt](https://github.com/jrouwe/JoltPhysics) |
| `Audio::Driver` | Another way to be heard. The engine's own is [miniaudio](https://miniaud.io) |

A program of its own plays a scene with a few lines. [Player.cpp](../src/Player/Player.cpp) is one.
