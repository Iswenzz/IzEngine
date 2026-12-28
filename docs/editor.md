# Editor

`Editor [file]` opens scenes (`.iz`, a text file), and whatever its plugins read.

![The Editor](images/editor.png)

A new scene has a small level to walk through, with squares of one metre. `File > New Empty Scene` has only the sky and
the sun, and `Show > Grid` turns off the lines at height 0.

| Part | What it does |
| --- | --- |
| Play | Walk through the scene and run its code: see [Games](games.md) |
| Viewport | Fly, orbit, pick, move, rotate and scale, with snapping |
| View modes | Lit, unlit, wireframe, baked light, color, normal, roughness, metallic, occlusion, reflectance, depth and collision |
| Outliner | The tree of entities: search, hide, lock, group |
| Details | The fields of what is selected, also those of a plugin's components |
| World Settings | Sky, sun, fog, water, exposure and colours |
| Content Browser | Meshes, materials, textures and sounds with thumbnails |
| History | Every step of undo |
| Plugins | Load, unload and reload, and why one failed |
| Statistics, Jobs, Output Log | Timings of each pass, slow work, messages |

A picture, a sound or a sky is opened or dropped in like a scene. A sky is a `.hdr` file: it lights the scene, and the sun
in it becomes one that casts shadows.

After a crash, the next start offers the unsaved work back.

| Option | What it does |
| --- | --- |
| `--project folder` | Where settings and files are kept |
| `--dx9` | Draws with DirectX 9 instead of 11 |
| `--software` | Draws on the processor |
| `--debug` | Turns on DirectX's own checks |
| `--safe` | Loads no plugins |

## Scripts

`Editor --batch script.json report.json` runs steps without a window. The exit code is 0 if all of them worked.

The Editor has no console of its own, so a terminal does not wait for it. In PowerShell a pipe makes it wait, `| Out-Host` or
`| Set-Content log.txt`; `> log.txt` does not:

```powershell
./Editor.exe --batch script.json report.json | Out-Host
```

```json
{
	"plugins": ["C:/path/to/Editor/Plugins"],
	"steps": [
		{ "do": "open", "path": "room.glb" },
		{ "do": "create", "name": "Lamp", "component": "Light", "position": [0, 2, 0], "set": { "Intensity": 5 } },
		{ "do": "shot", "out": "room.png", "width": 1280, "height": 720, "camera": { "position": [4, 3, 6], "target": [0, 1, 0] } },
		{ "do": "save", "path": "room.iz" }
	]
}
```

A script loads only the plugins in the folders it names. Other paths count from the script's folder. Other steps are `new`
(empty, or with `"level": true`), `import`, `export`, `set`, `place`, `material`, `select`, `undo`, `redo`, `command`,
`describe`, `measure`, `plugin`, and for a game `code`, `play`, `act` and `stop`.
[Batch.cpp](../src/Editor/Core/Batch.cpp) has them all.

## For an AI

`Editor --mcp` is a server for the [Model Context Protocol](https://modelcontextprotocol.io). To add it to Claude Code:

    claude mcp add izengine -- C:/path/to/Editor.exe --mcp --root C:/path/to/project

| Tools | For |
| --- | --- |
| `scene_info`, `list_entities`, `get_entity`, `list_assets`, `list_components`, `list_looks`, `get_material`, `list_formats` | Looking at what is there |
| `create_entity`, `change_entity`, `duplicate_entities`, `delete_entities`, `create_material`, `change_material` | Changing it |
| `render_view`, `set_camera`, `select_entities`, `trace` | Seeing it, and finding what is at a place |
| `build_code`, `save_prefab`, `play`, `act`, `stop_playing` | Making a game, and playing it |
| `new_scene`, `open_file`, `import`, `export`, `save_scene`, `undo`, `redo` | Files and history |

Plugins add tools of their own.

An AI can change how a scene looks as well: it writes a shader into the `Shaders` folder that `list_looks` names, asks
`list_looks` what the compiler has against it, and sets it in the scene or a material. See [Looks](looks.md).

It writes only below the folders given with `--root`, starts no programs but the compiler for a game's code, and
reaches nothing from another computer or another user.

`Editor --mcp --attach` lets the AI work in the Editor you have open. You allow that first with Tools > AI Access. Its
changes are in the same undo history as yours.
