# Modules

Each part of the engine has a switch. What is off is not compiled. Its packages are not downloaded either, if the
project leaves them out of its own `vcpkg.json`.

| Option | Default | What it adds |
| --- | --- | --- |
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
| `GRAPHICS_API_DX9`, `GRAPHICS_API_DX11` | off | The graphics APIs. One or both |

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

## Presets

| Preset | What it builds |
| --- | --- |
| `x64-windows-editor` | The engine, the Editor, its plugins, the examples and the tests |
| `x86-windows-dx9` | The 32-bit library alone, as a game client gets it. A client builds it with itself |
| `x64-windows-editor-tests` | The Editor driven by ImGui's test engine |

```
cmake --preset x64-windows-editor -B build
cmake --build build --config Release
```

The solution is `build/IzEngine.slnx` and the Editor is in `build/bin/Release`. `build.bat` does the same from an empty
folder. A build folder holds one preset: give another one a folder of its own. `VCPKG_ROOT` has to name your vcpkg folder.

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

Use one of the toolchain files in `.vcpkg`, and list the packages of the parts you keep in your `vcpkg.json`. The
engine's own [vcpkg.json](../vcpkg.json) says which part needs which, and what is always needed.

Set `APPLICATION_ID` before `add_subdirectory` too: it names your program in its folders and crash reports.
