<img src="resources/icons/IzEngine.svg" width="96" alt="">

# IzEngine

A modular C++ engine for custom game clients, renderers and tools. Take the parts you need: hook a game and draw a HUD
over it, render a 3D scene to a picture, or build on the Editor with plugins of your own.

![The Editor with a scene that a small plugin opened](docs/images/editor.png)

## What is in it

- **One renderer for everything.** 2D, text, HUD, camera and 3D scenes draw through one device, on DirectX 9 and 11, from
  one set of shaders.
- **Game clients.** Hooks, signatures, a run-time assembler, and drawing with the device the game already has.
- **Interface.** A HUD layout that scales to every screen, ImGui, web pages as textures, and OpenXR headsets.
- **3D scenes.** Entities and components, shadows, sky, fog, water, reflections, decals, terrain and baked light.
- **A look of your own.** Lighting, materials, tone curve, effects and every pass of the frame can be swapped, for a
  whole game or for one material.
- **Games.** Press Play in any scene, write what happens in C++, hear it, and export it as a program of its own.
- **Plugins.** Importers, exporters, components, looks, panels and tools, loaded and unloaded while it runs.
- **Editor.** Edit scenes by hand, with scripts, or let an AI do it over the
  [Model Context Protocol](https://modelcontextprotocol.io).

It runs on Windows. The parts that call Windows or DirectX are kept apart, so that others can be added.

## Take what you need

| You make | You get | Start here |
| --- | --- | --- |
| A client for a game | Hooks, HUD, ImGui, network and crash reports, on the game's own device | [Game clients](docs/game-clients.md) |
| A tool that draws something | A device, and 2D or 3D, with or without a window | [Rendering](docs/rendering.md) |
| A game that looks like no other | Shaders and passes that take the place of the engine's | [Looks](docs/looks.md) |
| A game | Physics, characters, code that is reloaded while the Editor is open, sounds | [Games](docs/games.md) |
| A plugin or an importer | The Editor, the scene and the renderer around it | [Plugins](docs/plugins.md) |

Drawing over a game takes its window and its device:

```cpp
Window::Swap(window);
Renderer::Initialize({ .Api = RHI::Api::DX9, .Native = device });
```

Drawing a scene into a picture takes no window at all:

```cpp
const Scope<RHI::Device> device = RHI::Device::Create({ .Api = RHI::Api::DX11 });
Render::SceneRenderer renderer(*device);
renderer.Shoot(scene, view, pixels, format);
```

Each part has a switch, listed in [Modules](docs/modules.md).

## Building

You need [Visual Studio](https://visualstudio.microsoft.com/) 2026 with C++, [CMake](https://cmake.org/) 4.2 and
[vcpkg](https://vcpkg.io/en/), with `VCPKG_ROOT` naming its folder.

    ./build.bat

makes `build/IzEngine.slnx`, 64-bit, with the engine, the Editor, its plugins and the tests. The Editor is then
`build/bin/Release/Editor.exe`. The script empties the `build` folder first.

    cmake --install build --config Release

puts the programs, without anything that is only needed to build them, into `build/install`, or
into the folder that `CMAKE_INSTALL_PREFIX` names.

A game client has the engine as a submodule and builds it with itself, for its own architecture.

Tests are described in [tests/README.md](tests/README.md), and [AGENTS.md](AGENTS.md) is what an AI should read first.

## Documentation

| Page | What is in it |
| --- | --- |
| [Structure](docs/structure.md) | The folders, the layers of the renderer, and what may know what |
| [Modules](docs/modules.md) | The switches, the presets, and adding the engine to a project |
| [Game clients](docs/game-clients.md) | Hooks, the game's device, a HUD |
| [Rendering](docs/rendering.md) | The device, 2D, text, 3D scenes |
| [Looks](docs/looks.md) | Lighting, materials, effects and passes of your own |
| [Interface](docs/interface.md) | Windows over a game or docked, themes |
| [Plugins](docs/plugins.md) | The two kinds of plugin, and a complete one |
| [Games](docs/games.md) | Playing a scene, code in C++, prefabs, sounds, and a program of its own |
| [Editor](docs/editor.md) | The Editor, its scripts and its server for an AI |

## [Download](https://github.com/Iswenzz/IzEngine/releases)

## Contributors

***Note:*** If you would like to contribute to this repository, feel free to send a pull request, and I will review your code.
Also feel free to post about any problems that may arise in the issues section of the repository.
