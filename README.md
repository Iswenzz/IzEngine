<div align="center">

<img src="resources/icons/IzEngine.svg" width="112" alt="">

# IzEngine

**A modular C++23 engine for game clients, renderers, tools and games, with an Editor on top.**

[![Build](https://github.com/Iswenzz/IzEngine/actions/workflows/build.yaml/badge.svg)](https://github.com/Iswenzz/IzEngine/actions/workflows/build.yaml)
![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C)
![DirectX 9 and 11](https://img.shields.io/badge/DirectX-9%20%7C%2011-107C10)
![Windows](https://img.shields.io/badge/platform-Windows-0078D4)
[![License: GPL v3](https://img.shields.io/badge/license-GPLv3-blue)](LICENSE)

[Getting started](docs/getting-started.md) ·
[Documentation](docs/README.md) ·
[Example](src/Examples/Example.cpp) ·
[Releases](https://github.com/Iswenzz/IzEngine/releases)

</div>

![The Editor with the level that a new scene starts with](docs/images/preview.webp)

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
| **Games** | Play any scene in the Editor, write behaviours in C++ that reload while it is open, and export a program of its own. Physics by Jolt, sound by miniaudio |
| **Game clients** | Hooks, signatures, a run-time assembler, memory tools, HTTP, WebSocket, crash reports, web pages as textures and OpenXR headsets |
| **Plugins** | Importers, exporters, components, panels, commands, looks and tools for an AI, loaded and unloaded while the program runs |
| **Editor** | Viewport with handles and snapping, outliner, details, content browser, history, statistics, a command search and shortcuts you can change |

![The same scene with the engine's own look, as a cartoon and as an old console](docs/images/looks.png)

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
| `IzEngine.dll` | The engine, shared by the Editor, the plugins and exported games |
| `Player.exe` | The program an exported game starts with. The Editor copies it under the name of your game; it does nothing without one |
| `Plugins/` | The plugins, a folder for each |
| `Resources/` | Fonts |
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

## Architecture

```mermaid
flowchart TD
	Programs["Programs<br/>Editor · Player · your client or tool"]
	Plugins["Plugins<br/>GLTF · Looks · Media · yours"]
	Play["Play<br/>characters · behaviours · prefabs"]
	Scene["Scene and Assets<br/>entities · components · library"]
	R3D["Renderer 3D<br/>passes · pipelines · looks"]
	R2D["Renderer 2D and interface<br/>shapes · text · HUD · ImGui"]
	Device["Device<br/>one interface for the graphics card"]
	Core["Core<br/>window · input · files · jobs · memory · network"]
	Backends["Platform and backends<br/>Windows · DX9 · DX11 · Jolt · miniaudio · CEF · OpenXR"]

	Programs --> Play
	Programs --> R3D
	Programs --> R2D
	Plugins --> Programs
	Play --> Scene
	R3D --> Scene
	R3D --> Device
	R2D --> Device
	Scene --> Core
	Device --> Core
	Backends -. implement .-> Device
	Backends -. implement .-> Core
	Backends -. implement .-> Play
```

Only the platform and the backends call Windows, a graphics API or a library. Everything above them is written against
the engine's own interfaces. [Structure](docs/structure.md) has the folders, the layers and the rules.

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
| [Games](docs/games.md) | Playing a scene, code in C++, prefabs, sound and exporting |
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

Not part of the engine so far: particle effects, which are kept and exported but not simulated, input from gamepads, and
networked play.

## Testing

```powershell
ctest --test-dir build -C Release
```

runs the unit tests, scripts that drive the Editor and an exported game, and comparisons of the renderer with a reference.
[tests/README.md](tests/README.md) describes each of them.

## Contributing

Issues and pull requests are welcome, and every pull request is reviewed. [AGENTS.md](AGENTS.md) has the rules for code,
tests and commits. It is written for AI assistants and is just as good for people.

## License

IzEngine is released under the [GNU General Public License v3.0](LICENSE).

It builds on [GLM](https://github.com/g-truc/glm), [Dear ImGui](https://github.com/ocornut/imgui),
[ImPlot](https://github.com/epezent/implot), [JSON for Modern C++](https://github.com/nlohmann/json),
[libzippp](https://github.com/ctabin/libzippp) and [stb](https://github.com/nothings/stb), and, where they are switched
on, on [Jolt Physics](https://github.com/jrouwe/JoltPhysics), [miniaudio](https://miniaud.io),
[PolyHook 2](https://github.com/stevemk14ebr/PolyHook_2_0), [AsmJit](https://github.com/asmjit/asmjit),
[curl](https://curl.se), [Sentry](https://github.com/getsentry/sentry-native),
[CEF](https://bitbucket.org/chromiumembedded/cef) and [OpenXR](https://www.khronos.org/openxr/). The tests use
[GoogleTest](https://github.com/google/googletest) and NVIDIA's [FLIP](https://github.com/NVlabs/flip).
