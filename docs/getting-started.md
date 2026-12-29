# Getting started

From an empty folder to a scene you can walk through, with a first piece of code in it.

- [Requirements](#requirements)
- [Building](#building)
- [The first scene](#the-first-scene)
- [The first code](#the-first-code)
- [A program of its own](#a-program-of-its-own)
- [When something does not work](#when-something-does-not-work)

## Requirements

| | |
| --- | --- |
| System | Windows 10 or newer, 64-bit |
| Compiler | [Visual Studio 2026](https://visualstudio.microsoft.com/) with the workload "Desktop development with C++" |
| CMake | [4.2](https://cmake.org/) or newer |
| Packages | [vcpkg](https://vcpkg.io/en/), with the environment variable `VCPKG_ROOT` naming its folder |
| Tests | [PowerShell 7](https://github.com/PowerShell/PowerShell). [Blender](https://www.blender.org/) for one that compares with Cycles; it is skipped without |

vcpkg downloads and builds every library in the versions that [vcpkg.json](../vcpkg.json) names. Nothing else has to be
installed by hand.

## Building

```powershell
git clone https://github.com/Iswenzz/IzEngine
cd IzEngine
./build.bat
```

`build.bat` empties the `build` folder, configures the preset `x64-windows-editor` and builds it. To keep what is built
already, do the last two steps yourself:

```powershell
cmake --preset x64-windows-editor -B build
cmake --build build --config Release
```

| Where | What |
| --- | --- |
| `build/IzEngine.slnx` | The solution. The Editor is its startup project |
| `build/bin/Release/IzEngine.exe` | The Editor |
| `build/bin/Release/Plugins` | The plugins, a folder for each |
| `build/install` | Where `cmake --install build --config Release` puts a clean copy. `--prefix <folder>` picks another place |

The other presets, and the switches behind them, are in [Modules](modules.md).

## The first scene

Start `IzEngine.exe`. A new scene has a small level with a floor, walls, stairs, a sun and a player.

1. **Look around.** Hold the right mouse button and use `W` `A` `S` `D`, or the keys in their place on your keyboard:
   `Z` `Q` `S` `D` on a French one. `E` and `Q` go up and down, `Shift` is faster, and the wheel changes the speed.
   `Help > Controls` names the keys as your keyboard has them.
2. **Add something.** Pick `Create > Sphere`. It appears in front of the camera, selected.
3. **Move it.** `W` shows the handles for moving, `E` for turning and `R` for scaling. `End` sets it down on the floor.
4. **Let it fall.** In **Details**, add the component `Body`.
5. **Play.** Press `Alt+P`, walk into it with `W` `A` `S` `D`, and stop with `Escape`. The scene is as it was before.
6. **Save** with `Ctrl+S`. The file ends in `.iz` and is text, so version control can show what changed.

`Ctrl+Z` takes back any step, `Ctrl+P` finds a command by its name, and `F12` lists every key.
[Editor](editor.md) describes the panels.

## The first code

Save the scene first: its code lives in a folder beside it.

`Play > New C++ Code` makes `Code` with an example, `Spinner.cpp`, and builds it. Select an entity, add the component
`Spinner` in **Details**, and press `Alt+P`: it turns, and throws whoever touches it into the air.

Change `Spinner.cpp` in the editor of your choice and press `F7`, or `Alt+P`. The code is compiled and loaded while the
Editor stays open, and what you set on the components stays. Mistakes are named with their file and line in the
**Output Log**, and the last code that worked stays in use.

[Games](games.md) has everything that code can do.

## A program of its own

`Platforms > Package Project` in the toolbar asks for a folder, and makes a program there with its plugins and one package
with the scenes. It runs on a computer that has none of the tools above. `Platforms > Packaging Settings` has its title and
window.

To use the engine without the Editor, in a program or a client that you build yourself, see
[Modules](modules.md#in-your-own-project).

## When something does not work

| What you see | What to do |
| --- | --- |
| `VCPKG_ROOT environment variable is not defined` | Set it to the folder of vcpkg, and open a new terminal |
| `could not find any instance of Visual Studio` | The presets ask for "Visual Studio 18 2026". Install it, or pass another generator with `-G` |
| `CMake 4.2 or higher is required` | Update CMake. The one that comes with Visual Studio can be older |
| The Editor closes at once, or a plugin breaks it | Start `IzEngine.exe --safe`, which loads no plugins, and turn the plugin off in `Edit > Plugins` |
| `no graphics device could be made` | Update the driver of the graphics card. `--software` draws on the processor, `--dx9` with DirectX 9 |
| A plugin is off | The **Plugins** panel says why. After an update of the engine, build your own plugins again |
| `CMake was not found` when building game code | Install Visual Studio's C++ tools. Game code is compiled on your computer |
| The Editor offers unsaved work at its start | It ended without saving. Take it back, or drop it |

What the Editor did is in `Editor.log`, in `%LOCALAPPDATA%\IzEditor` beside its settings. Attach it when you
[report a problem](https://github.com/Iswenzz/IzEngine/issues).
