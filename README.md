# IzEngine

![The Editor with the level that a new scene starts with](docs/images/preview.webp)

A modular C++23 engine for game clients, renderers, tools and games, with an Editor on top.

## Overview

IzEngine is a set of parts that work together and that also work alone. The same code can hook a running game and draw a
HUD over it, render a 3D scene to a picture without a window, or be the whole foundation of an editor and a game.

- **Take only what you need.** Every larger part has a CMake switch. What is off is not compiled, and its packages are
  not needed.
- **One home for everything.** One window, one renderer, one interface and one plugin system serve a small client and the
  Editor alike.
- **Replaceable by design.** Render passes, lighting, movement, physics and sound are registered under a name. A plugin
  can add to them or take their place, and the engine's own parts are made the same way.
- **Open to automation.** The Editor runs scripts without a window, and an AI can work in it over the
  [Model Context Protocol](https://modelcontextprotocol.io).

## Features

| Area | What you get |
| --- | --- |
| **Rendering** | One device interface over DirectX 9 and 11 and one set of HLSL shaders. Physically based materials, deferred and forward pipelines, cascaded sun shadows, lamp shadows, reflection probes, decals, fog, water, bloom, automatic exposure, FXAA and TAA |
| **Custom looks** | Surface, lighting, tone and effect shaders of one file each, reloaded while you edit them. Passes and whole pipelines from plugins |
| **2D and HUD** | Batched shapes, pictures and text, and a layout system with anchors, rows, columns and grids that scales to every resolution |
| **Interface** | Themed ImGui windows that lie over a game or dock like an IDE, with collapsible panels, notifications and property editors |
| **Scenes** | Entities and components, animation, terrain, baked light, prefabs, undo, a readable text format, and packages for release |
| **Games** | Play any scene in the Editor, write behaviours in C++ that reload while it is open, and package a program of its own. Physics by Jolt, sound by miniaudio |
| **Game clients** | Hooks, signatures, a run-time assembler, memory tools, HTTP, WebSocket, crash reports, web pages as textures and OpenXR headsets |
| **Plugins** | Importers, exporters, components, panels, commands, looks and tools for an AI, loaded and unloaded while the program runs |
| **Editor** | Viewport with handles and snapping, outliner, details, content browser, history, statistics, a command search and shortcuts you can change |

## Quick start

You need Windows, [Visual Studio 2026](https://visualstudio.microsoft.com/) with the C++ workload,
[CMake](https://cmake.org/) 4.2 or newer and [vcpkg](https://vcpkg.io/en/) with `VCPKG_ROOT` set to its folder.

```powershell
git clone https://github.com/Iswenzz/IzEngine
cd IzEngine
./build.bat
./build/bin/Release/IzEngine.exe
```

The first build compiles every dependency and takes a while. Press `Alt+P` to walk through the level, and `Escape` to
come back.

To get a clean copy without anything that is only needed to build it:

```powershell
cmake --install build --config Release --prefix C:/IzEngine
```

[Getting started](docs/getting-started.md) goes on from here: a first scene, a first piece of game code, and what to do
when something does not work.

### What is in the folder

| File | What it is |
| --- | --- |
| `IzEngine.exe` | The Editor. Also runs scripts with `--batch` and serves an AI with `--mcp` |
| `IzEngine.dll` | The engine, shared by the Editor, the plugins and packaged games |
| `Player.exe` | The program a packaged game starts with. The Editor copies it under the name of your game; it does nothing without one |
| `Plugins/` | The plugins, a folder for each |
| `Resources/` | The fonts, packed in `fonts.zip` |
| `SDK/` | Headers and libraries that the Editor compiles a game's code with |

## Choose your starting point

| You want to make | You use | Start here |
| --- | --- | --- |
| A client or an overlay for a game | Hooks, HUD, interface and network on the game's own device | [Game clients](docs/game-clients.md) |
| A tool that draws | A device with 2D or 3D, with or without a window | [Rendering](docs/rendering.md) |
| A game | The Editor, physics, characters, sound and C++ code | [Games](docs/games.md) |
| A look of your own | Shaders and passes in place of the engine's | [Looks](docs/looks.md) |
| An importer, a panel or a tool | A plugin | [Plugins](docs/plugins.md) |
| Something automatic | Scripts, or an AI | [Automation](docs/automation.md) |

### In code

Attach to a game's window and device, and draw over it:

```cpp
Window::Swap(window);
Renderer::Initialize({ .Api = RHI::Api::DX9, .Native = device });
```

Render a scene to a picture, without a window:

```cpp
const Scope<RHI::Device> device = RHI::Device::Create({ .Api = RHI::Api::DX11 });
Render::SceneRenderer renderer(*device);
renderer.Shoot(scene, view, pixels, format);
```

Give an entity something to do in a game:

```cpp
class Spinner : public Play::BehaviourOf<Spinner>
{
public:
	static constexpr const char* TypeName = "Spinner";
	float Speed = 90.0f;

	static std::vector<Property> Describe()
	{
		return { { .Name = "Speed", .Access = AccessMember<&Spinner::Speed>, .Max = 1000.0f } };
	}

	void Step(Play::Game&, float delta) override
	{
		World::Transform place = Owner->Local();
		place.Rotation = glm::angleAxis(glm::radians(Speed * delta), vec3(0.0f, 1.0f, 0.0f)) * place.Rotation;
		Owner->SetLocal(place);
	}
};

IZ_BEHAVIOUR(Spinner, "rotate", "Turns around");
```

## Documentation

| Page | What is in it |
| --- | --- |
| [Getting started](docs/getting-started.md) | Building, the first scene, the first code, common problems |
| [Structure](docs/structure.md) | Folders, layers, threads, and what may know what |
| [Modules](docs/modules.md) | Switches, packages, presets, and adding the engine to a project |
| [Rendering](docs/rendering.md) | The device, 2D, text, HUD layout and 3D scenes |
| [Scenes](docs/scenes.md) | Entities, components, assets, the scene file and packages |
| [Looks](docs/looks.md) | Lighting, materials, effects, passes and pipelines of your own |
| [Interface](docs/interface.md) | Windows, docking, controls, themes and notifications |
| [Games](docs/games.md) | Playing a scene, code in C++, prefabs, sound and packaging |
| [Editor](docs/editor.md) | Panels, mouse and keys, files and settings |
| [Automation](docs/automation.md) | Scripts, and the server that lets an AI use the Editor |
| [Plugins](docs/plugins.md) | Writing, building and loading a plugin |
| [Game clients](docs/game-clients.md) | Hooks, a game's own device, and a HUD |

## Platform support

| | State |
| --- | --- |
| Windows, 64-bit | Everything |
| Windows, 32-bit | The library, for clients of 32-bit games |
| DirectX 11 | Everything |
| DirectX 9 | 2D, interface and 3D, [with a few things left out](docs/rendering.md#what-directx-9-leaves-out) |
| Other systems and graphics APIs | Not yet. They are kept apart so that they can be added: see [Structure](docs/structure.md#adding-a-graphics-api) |

Not part of the engine so far: particle effects, which are kept and exported but not simulated, and networked play.

## Testing

```powershell
ctest --test-dir build -C Release
```

runs the unit tests, scripts that drive the Editor and a packaged game, and comparisons of the renderer with a reference.
[tests/README.md](tests/README.md) describes each of them.

## Contributing

Issues and pull requests are welcome, and every pull request is reviewed. [AGENTS.md](AGENTS.md) has the rules for code,
tests and commits. It is written for AI assistants and is just as good for people.

## License

IzEngine is released under the [GNU General Public License v3.0](LICENSE).
