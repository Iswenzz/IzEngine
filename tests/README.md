# Tests

```powershell
ctest --test-dir build -C Release
```

runs everything of the `x64-windows-editor` preset. `-R <name>` runs one test, and `--output-on-failure` shows what it wrote.

| Test | What it looks at |
| --- | --- |
| `IzEngine` | Everything in the `__test__` folders under `src`, the renderer on Microsoft's software card included |
| `Editor.BrokenPlugins` | [plugins.ps1](plugins.ps1): the Editor among plugins that are broken on purpose |
| `Editor.Start` | [start.ps1](start.ps1): settings nobody can read, scripts that are none, unknown options, and the exit code of each |
| `Editor.MCP` | [mcp.ps1](mcp.ps1): every tool the Editor offers an AI, ways out of its folders, broken requests, and an Editor that is already open |
| `Editor.Features` | [features.ps1](features.ps1): one scene with every component and [code](features/Checks.cpp) that uses everything a game can use, played in the Editor and then exported and played as a program of its own |
| `Editor.LeftWork` | [left.ps1](left.ps1): an Editor closed by force with unsaved work, and the next one that offers it back |
| `Editor.Interface` | With `BUILD_EDITOR_TESTS` only: the whole Editor driven by mouse and keys in a window that is never shown, with the files [editor.json](editor.json) names. `EditorTests editor.json panels` runs one group. A spec can also list steps for the panels of a plugin, see [Steps.cpp](../src/Editor/__test__/Steps.cpp) |
| `Render.Pictures` | [render.ps1](render.ps1): white furnace, graphics card against software card, debug layer, DX9 after a reset, and a list of what DX9 leaves out. Maps given with `-Scenes` are held against the software card with their textures unpacked and drawn larger, as each card unpacks and filters in its own way; the untouched number is told beside it |
| `Render.Cycles` | The same script: direct light and shadow against Blender's Cycles. Skipped without Blender |

GitHub runs all of it but `Render`, whose limits are those of a real graphics card: run that one here before a change of
the renderer goes out.

`ctest -LE picture` leaves out those that start the Editor. Their pictures end up in `build/tests`.

## Scenes

[scenes/scenes.py](scenes/scenes.py) makes the `.glb` files beside it, and with `--reference <folder>` renders what the
engine should show, direct light only:

```
blender -b --factory-startup -P tests/scenes/scenes.py -- tests/scenes --reference build/reference --samples 256
```

## Other scenes

`render.ps1 -Scenes <file>` runs the checks that need no reference on scenes from anywhere; the script says how the file
is written.

A plugin from elsewhere goes through the reload test when these name it:

| Variable | Meaning |
| --- | --- |
| `IZ_TEST_PLUGIN` | The folder with its `.plugin.json` |
| `IZ_TEST_IMPORTER` | One of its importers |
| `IZ_TEST_PATH` | What that importer opens |
| `IZ_TEST_OPTIONS` | Its options, as JSON |

## FLIP

[FLIP.h](../src/Engine/Renderer/__test__/Flip/FLIP.h) is NVIDIA's [FLIP](https://github.com/NVlabs/flip) unchanged, under
its own BSD 3-Clause license. The unit tests' program compares two pictures with it: `IzEngine.Tests --flip` shows how.
