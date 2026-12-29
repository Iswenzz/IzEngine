# Games

Any scene can be played in the Editor, whichever file it came from. Code in C++ makes it a game, and `Platforms` in the
toolbar a program of its own.

- [Playing](#playing)
- [Code](#code)
- [Prefabs](#prefabs)
- [Levels](#levels)
- [A player of your own](#a-player-of-your-own)
- [Packaging](#packaging)
- [Parts of your own](#parts-of-your-own)

## Playing

| Key | Gamepad | What it does |
| --- | --- | --- |
| `Alt+P` | | Plays the scene. A camera or a character in it says where the player begins |
| `Alt+Shift+P` | | Plays it from where the Editor's camera is |
| `W` `A` `S` `D`, mouse | Left and right stick | Walk and look around |
| `Space`, `Ctrl`, `Shift` | `A`, `B`, `L3` | Jump, crouch, run |
| Left button, right button, `E`, `R` | `R2`, `L2`, `X`, `Y` | `Fire`, `Aim`, `Use` and `Reload`, for code that asks for them |
| `Escape` | | Stops, and the scene is as it was before |
| `Shift+F1` | | Gives the mouse back while the game goes on. A click on the picture returns it |

`W` `A` `S` `D` stand for a place, not for letters: with a French keyboard they are `Z` `Q` `S` `D`, without any setting.
The keys of an action are the letters that its code names, except where walking has them. `Input::NamesAt` says what to
show to whoever plays:

```cpp
const std::string help = Input::NamesAt({ Key_W, Key_A, Key_S, Key_D }) + " walks";
```

What happens in the game does not change the scene: a copy of it is played.

What can be seen is solid, and falls or moves only with a component that says so:

| Component | What it is |
| --- | --- |
| `Body` | Something that falls and is pushed, that code moves, or that only notices who comes through it |
| `Character` | Someone who walks. The player, or anyone else that code steers. A camera below it is its eyes |
| `Collision` | A shape that is solid and not seen. Imported maps bring theirs |
| `Sound` | A sound in a place, music or a background, always or from time to time |

[Scenes](scenes.md#components) has all their fields.

A step of the world is 1/120 of a second whatever the frame rate, so a game goes the same way on every computer. In each
step physics comes first, then characters, the game's own code, animations and sounds.

## Code

`Play > New C++ Code` makes a `Code` folder beside the scene, with an example. `Play` and `F7` compile it, and the Editor
loads it while it is open: what the components were set to stays. A mistake is named with its file and line, and the last
code that worked stays loaded. After an update of the engine, all of it is compiled anew by itself. Visual Studio's C++
tools and CMake have to be installed.

A game that somebody else made, or that you built on another computer, has code that was never built on this one. `Play`
asks whether to build it first: nothing in the game happens without it. Code can do all that your own programs can, so build
only what you trust.

| In `Code` | What it is |
| --- | --- |
| `*.cpp`, `*.hpp` | The code, also in folders. A file can hold any number of classes |
| `CMakeLists.txt` | How it is built. It finds new files by itself |
| `build/` | What was built. It can be deleted, and does not belong in version control |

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
| `Around(center, radius)` | What is solid and that near, the nearest first, how deep it reaches into that ball and how fast it moves |
| `Velocity`, `SetVelocity`, `Push`, `Place` | Reads and changes how something moves, or puts it elsewhere |
| `Spawn("Rocket", where)`, `Destroy(entity)` | Puts a prefab into the scene, or takes something out |
| `Enter("Level 2")` | Goes on in [another scene](#levels) |
| `MakeSound("bang", where)` | Plays a sound of the scene by its name |
| `Save("Records", value)`, `Load("Records")` | Keeps something as JSON until the next time the game is started |

A behaviour that throws is stopped, and the log says why. The rest of the game goes on.

Code can add keys, ways of moving and whole systems too, as a [plugin](plugins.md) does.
[Checks.cpp](../tests/features/Checks.cpp) uses all of it once, and the tests run it.

The Editor never runs code from a scene of someone else before you have built it once yourself.

## Prefabs

A prefab is a scene file beside this one: a rocket, a door, an enemy with its code. `File > Save Selection as Prefab`
makes one, and `Spawn` puts it into the game by its name, as often as you like.

```cpp
#include "Engine/Play/GameCode.hpp"

// On the player: fires a rocket where they look.
class Launcher : public Play::BehaviourOf<Launcher>
{
public:
	static constexpr const char* TypeName = "Launcher";
	float Speed = 30.0f;

	static std::vector<Property> Describe()
	{
		return { { .Name = "Speed", .Access = AccessMember<&Launcher::Speed>, .Max = 200.0f } };
	}

	void Step(Play::Game& game, float) override
	{
		if (!game.Pressed("Fire"))
			return;

		const vec3 ahead = game.View.Forward();
		World::Entity& rocket =
			game.Spawn("Rocket", { .Position = game.View.Position + ahead, .Rotation = game.View.Rotation });
		game.SetVelocity(rocket, ahead * Speed);
	}
};

IZ_BEHAVIOUR(Launcher, "rocket", "Fires a rocket");
```

## Levels

A level is a scene file as well. `Enter` goes to the one with that name beside this one, at the end of the step, with its
sky, its fog and everything else in it. All begins anew there. What the player keeps from level to level belongs into a
`static` field:

```cpp
#include "Engine/Play/GameCode.hpp"

// On a trigger at the end of a level.
class Exit : public Play::BehaviourOf<Exit>
{
public:
	static constexpr const char* TypeName = "Exit";
	static inline int Finished = 0;
	std::string Next = "Level 2";

	static std::vector<Property> Describe()
	{
		return { { .Name = "Next", .Type = PropertyType::String, .Access = AccessMember<&Exit::Next> } };
	}

	void Touched(Play::Game& game, const Play::Contact& contact) override
	{
		if (contact.Other != game.Player())
			return;

		Finished++;
		game.Enter(Next);
	}
};

IZ_BEHAVIOUR(Exit, "door-open", "Goes to another level");
```

A packaged game takes all of them along: it holds every scene file in the folder of the one it starts in.

## A player of your own

A scene without a `Character` gets one when it is played. For a ball, a car or a view from above, put a `Character` into
the scene and switch it off: nobody walks then, and the game's code sets `View` itself. What the player wants is in
`Wanted`, and `Around` says what the ball or the car stands on.

```cpp
#include "Engine/Play/GameCode.hpp"

// Rolls where the player steers, and is watched from above.
class Marble : public Play::BehaviourOf<Marble>
{
public:
	static constexpr const char* TypeName = "Marble";
	static constexpr float Radius = 0.5f;

	static std::vector<Property> Describe()
	{
		return {};
	}

	void Step(Play::Game& game, float delta) override
	{
		Velocity += vec3(game.Wanted.Move.x, -2.0f, -game.Wanted.Move.y) * 10.0f * delta;
		World::Transform place = Owner->Local();
		place.Position += Velocity * delta;
		if (const auto below = game.Around(place.Position, Radius, Owner); !below.empty())
		{
			const Play::Surface& floor = below.front();
			place.Position += floor.Normal * floor.Depth;
			Velocity -= floor.Normal * std::min(glm::dot(Velocity - floor.Velocity, floor.Normal), 0.0f);
		}
		Owner->SetLocal(place);
	}

	void Frame(Play::Game& game, float) override
	{
		const vec3 at = Owner->World()[3];
		game.View.Position = at + vec3(0.0f, 8.0f, 6.0f);
		game.View.LookAt(at);
	}

private:
	vec3 Velocity = vec3(0.0f);
};

IZ_BEHAVIOUR(Marble, "circle", "Rolls where the player steers");
```

## Packaging

`Platforms > Package Project` in the toolbar asks for a folder, builds the code if it has changed, and makes a program that
runs on any computer with Windows 10 or newer. You can go on working meanwhile: a notification says how far it is, and can
end it. The same menu starts the last program that was made, or shows its folder.

`Platforms > Packaging Settings` has:

| Setting | Default | What it is |
| --- | --- | --- |
| `Title` | the name of the first scene | Also the name of the folder and the program |
| `Start` | the open scene | The scene the game begins with. The first time you package a game with code, the one that is open then is kept |
| `Fullscreen` | on | Fills the screen it opens on |
| `Width`, `Height` | 1280, 720 | Of the window, in pixels |
| `VSync` | on | As many pictures as the screen shows, without tearing |
| `Api` | `DX11` | Or `DX9` |

They are kept in `Packaging.json` beside the scenes of a game with code, for all of them, and otherwise by the Editor. How
the viewport shows the scene, such as a view mode or the grid, does not count.

The folder has:

| File | What it is |
| --- | --- |
| `Title.exe` | The program to start. `Escape` stops the time and gives the mouse back, and a second `Escape` ends the game. `Start` on a gamepad stops the time, and goes on |
| `Title.izpack` | The scene with those of its assets that it uses, and the levels and prefabs beside it |
| `IzEngine.dll` | The engine with its libraries |
| `msvcp140.dll` and others | Microsoft's C++ runtime, which not every computer has |
| `Plugins/` | The game's code, and plugins that take part in a game. Importers stay behind |
| `Resources/` | The fonts, packed in `fonts.zip` |

`Title.exe` is `Player.exe`, which lies beside the Editor for this. It opens the package that has its own name, so there is
no need to start `Player.exe` itself, and it says so if it finds no package. The screen is black until everything of the
first scene is there, which is a moment longer at the very first start, and then the game fades in. Its time begins only
then. What a game saves goes into
`%LOCALAPPDATA%\Title\Saves`, and into `Code/build/Saves` while it is played in the Editor.

Nothing of the sources goes along: neither the code nor the files that the scene was imported from. Before you give a game
away, make sure that you may give away the models and sounds in it.

## Parts of your own

Each part has a name, and the newest of a name is taken:

| Kind | What it is |
| --- | --- |
| `Play::Movement` | A way of moving, which a `Character` picks |
| `Play::Action` | Something a player can do, and its keys |
| `Play::SystemType` | Something that runs while a scene is played. Physics (100), characters (200), code (300), animations (400) and sounds (500) are such systems, and the number is their order |
| `Physics::Solver` | Another physics library. The engine's own is [Jolt](https://github.com/jrouwe/JoltPhysics) |
| `Audio::Driver` | Another way to be heard. The engine's own is [miniaudio](https://miniaud.io) |

A way of moving reads what the player wants and leaves the velocity it wants. This one flies, and a `Character` whose
`Movement` is `Fly` uses it:

```cpp
#include "Engine/Play/Movement.hpp"
#include "Engine/Plugins/Common.hpp"

using namespace IzEngine;

void AddFlying(PluginContext& context)
{
	context.Add(Play::Movement{ .Name = "Fly",
		.Help = "Goes where it looks, without weight",
		.Step = [](Play::MovementStep& step)
		{
			const vec3 wanted = vec3(step.Wanted.Move.x, 0.0f, -step.Wanted.Move.y);
			step.Velocity = step.Looking * wanted * step.Character.Speed;
		} });
	context.Add(Play::Action{ .Name = "Map", .Help = "Shows the map", .Keys = { Key_M } });
}
```

`Play::Game` belongs to the engine, so a program of your own can play a scene as well.
[Player.cpp](../src/Player/Player.cpp) does it in a few hundred lines, loading and pausing included.
