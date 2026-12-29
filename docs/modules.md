# Modules

Each part of the engine has a switch. What is off is not compiled. Its packages are not downloaded either, if the
project leaves them out of its own `vcpkg.json`.

- [Switches](#switches)
- [Three common sets](#three-common-sets)
- [Packages](#packages)
- [Presets](#presets)
- [In your own project](#in-your-own-project)
- [Installing](#installing)

## Switches

| Option | Default | What it adds |
| --- | --- | --- |
| `GRAPHICS_API_DX9`, `GRAPHICS_API_DX11` | off | The graphics APIs. One or both |
| `PLATFORM_WINDOWS` | off | Windows. Always needed so far |
| `BUILD_HOOKS` | on | The packages for hooks, the assembler and the disassembler |
| `BUILD_NETWORK` | on | `HTTP` and `WebSocket` |
| `BUILD_CRASH` | on | Crash reports. Needs hooks and network |
| `BUILD_SCENE` | on in this repository, off inside another project | Scenes and the 3D renderer |
| `BUILD_EXAMPLES` | on in this repository, off inside another project | The programs of `src/Examples`. Needs the scene |
| `BUILD_EDITOR` | off | The Editor and `src/Plugins`, with the engine as a DLL. Needs the scene |
| `BUILD_JOLT` | as `BUILD_EDITOR` | Physics. Without it nothing falls and nothing is solid. Needs the scene |
| `BUILD_MINIAUDIO` | as `BUILD_EDITOR` | Sound. Without it a game is quiet. Needs the scene |
| `BUILD_CEF` | off | Web pages as textures |
| `BUILD_OPENXR` | off | Headsets |
| `BUILD_VULKAN` | off | A Vulkan bridge for headsets. It is not a renderer |

Always there: files, input, jobs, plugins, the MCP server, the window, and 2D drawing, text, HUD, camera and interface.
They draw through whichever API is on.

## Three common sets

| Part | Game client | Tool | Editor |
| --- | :---: | :---: | :---: |
| Hooks, network, crash reports | ● | | |
| Window, interface, plugins | ● | ● | ● |
| DirectX 9 | ● | | ● |
| DirectX 11 | | ● | ● |
| 2D, text, HUD, camera | ● | ● | ● |
| Scenes and 3D | | ● | ● |
| Physics and sound | | | ● |

## Packages

vcpkg builds these in the versions that the engine's [vcpkg.json](../vcpkg.json) names.

| Needed by | Packages |
| --- | --- |
| Always | `glm`, `imgui`, `implot`, `libzippp`, `nlohmann-json`, `stb` |
| `BUILD_HOOKS` | `polyhook2`, which brings AsmJit and Zydis |
| `BUILD_NETWORK` | `curl` |
| `BUILD_CRASH` | `sentry-native` |
| `BUILD_JOLT` | `joltphysics` |
| `BUILD_MINIAUDIO` | `miniaudio` |
| `BUILD_CEF` | `cef` |
| `BUILD_OPENXR` | `openxr-loader` |
| `BUILD_VULKAN` | `vulkan-headers` |
| The tests | `gtest` |

ImGui needs the features `club`, `freetype` and `markdown`, `win32-binding`, and `dx9-binding` or `dx11-binding` for the
API you draw with. The Editor adds `docking-experimental`.

`cef`, `imgui` and `implot` come from a [registry of their own](https://github.com/Iswenzz/vcpkg-registry). Copy
[vcpkg-configuration.json](../vcpkg-configuration.json) into your project to use it too.

## Presets

| Preset | What it builds |
| --- | --- |
| `x64-windows-editor` | The engine, the Editor, its plugins, the examples and the tests |
| `x86-windows-dx9` | The 32-bit library alone, as a game client gets it. A client builds it with itself |
| `x64-windows-editor-tests` | The Editor driven by ImGui's test engine |

```powershell
cmake --preset x64-windows-editor -B build
cmake --build build --config Release
```

The solution is `build/IzEngine.slnx`, and the programs are in `build/bin/Release`. `build.bat` does the same from an
empty folder. A build folder holds one preset: give another one a folder of its own.

## In your own project

Add the engine as a submodule and set the switches before `add_subdirectory`. A game client can keep the defaults and
only choose its API.

```cmake
# A tool that draws scenes
set(BUILD_HOOKS OFF)
set(BUILD_NETWORK OFF)
set(BUILD_CRASH OFF)
set(BUILD_SCENE ON)
set(GRAPHICS_API_DX11 ON)
set(PLATFORM_WINDOWS ON)

add_subdirectory(engine)

add_executable(Picture Picture.cpp)
target_precompile_headers(Picture PRIVATE engine/src/Engine/Core/Common.hpp)
target_link_libraries(Picture PRIVATE IzEngine)
```

The `vcpkg.json` of that tool:

```json
{
	"name": "picture",
	"version": "1.0.0",
	"dependencies": [
		"glm",
		{ "name": "imgui", "features": ["club", "freetype", "markdown", "win32-binding", "dx11-binding"] },
		"implot",
		"libzippp",
		"nlohmann-json",
		"stb"
	],
	"overrides": [
		{ "name": "glm", "version": "1.0.1#2" },
		{ "name": "imgui", "version": "1.92.8#1" },
		{ "name": "implot", "version": "0.16#1" },
		{ "name": "libzippp", "version": "7.1-1.10.1" },
		{ "name": "nlohmann-json", "version": "3.11.3" },
		{ "name": "stb", "version": "2023-04-11#1" }
	]
}
```

The `overrides` are those of the engine's own [vcpkg.json](../vcpkg.json). Take them along for every package you list:
without them vcpkg does not find `imgui` and `implot`.

Use one of the toolchain files in `.vcpkg`. All but the last are there for 32 and 64 bits.

| Toolchain | Where the packages go |
| --- | --- |
| `x86-windows` | Each stays a DLL beside your program |
| `x86-windows-static` | Into your program, with the C++ runtime |
| `x86-windows-client` | Into the DLL of a [game client](game-clients.md#one-dll-and-its-plugins) that has plugins |
| `x64-windows-editor` | Into `IzEngine.dll`, for `BUILD_EDITOR` |

Set these before `add_subdirectory` too:

| Variable | What it does |
| --- | --- |
| `APPLICATION_ID` | Names your program in its folders and crash reports |
| `APPLICATION_RETIRED` | [Files of older versions](game-clients.md#files-of-older-versions) that the program takes away |

| Function | What it does |
| --- | --- |
| `iz_plugin(target)` | Makes a library a [plugin](plugins.md): its description, its shaders and its folder |
| `iz_icon(target)` | Gives a program the icon of the engine |
| `iz_share_imgui(client api)` | Lets a client's plugins use the ImGui [inside it](game-clients.md#one-dll-and-its-plugins) |
| `iz_install_retired(folder)` | Takes `APPLICATION_RETIRED` out of that folder when you install |
| `iz_no_console(target)` | A program with a plain `main` and no console window |

## Installing

`cmake --install build --config Release` puts what the Editor needs to run into `build/install`, without object files,
examples or tests. `--prefix <folder>` picks another place. The Editor there compiles a game's
code with what is in its `SDK`, so neither this repository nor its packages have to be on that computer.
