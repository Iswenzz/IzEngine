# Automation

Everything the Editor can do works without its window: from a script that runs on its own, or by an AI that looks at the
scene and changes it.

- [Scripts](#scripts)
    - [The file](#the-file)
    - [Steps](#steps)
    - [What a picture can be told](#what-a-picture-can-be-told)
    - [The report](#the-report)
- [An AI in the Editor](#an-ai-in-the-editor)
    - [Setting it up](#setting-it-up)
    - [Tools](#tools)
    - [What it may do](#what-it-may-do)
- [In a program of your own](#in-a-program-of-your-own)

## Scripts

```powershell
./IzEngine.exe --batch script.json report.json | Out-Host
```

runs the steps of `script.json` in order and writes `report.json`. The exit code is the number of steps that failed, so 0
means that all of them worked.

The Editor has no console of its own, so a terminal does not wait for it. In PowerShell a pipe makes it wait, such as
`| Out-Host` or `| Set-Content log.txt`; `> log.txt` does not.

### The file

```json
{
	"plugins": ["C:/IzEngine/Plugins"],
	"steps": [
		{ "do": "open", "path": "room.glb" },
		{ "do": "create", "name": "Lamp", "component": "Light", "position": [0, 2, 0], "set": { "Intensity": 5 } },
		{ "do": "shot", "out": "room.png", "width": 1280, "height": 720, "camera": { "position": [4, 3, 6], "target": [0, 1, 0] } },
		{ "do": "save", "path": "room.iz" }
	]
}
```

| Key | Default | What it does |
| --- | --- | --- |
| `steps` | | What to do. The only one that has to be there |
| `plugins` | none | Folders with plugins. A script loads no others |
| `load` | `true` | Whether to load them at the start |
| `project` | the folder of the script | Where other paths begin |
| `api` | `"dx11"` | Or `"dx9"` |
| `software` | `false` | Draws on the processor: the same picture on every computer |
| `debug` | `false` | DirectX's own checks. What they find makes the step fail |
| `window` | none | `[width, height]`: the whole Editor in a window that is not shown, for `picture` and `frames` |
| `config` | none | Settings, as in `Editor.json` |

### Steps

Entities are named by their number or their name. Positions are metres and angles degrees.

**Files**

| `do` | Takes | What it does |
| --- | --- | --- |
| `new` | `level` | An empty scene, or with `"level": true` the one to walk through |
| `open` | `path`, `add` | Opens a file, or adds it to the scene |
| `import` | `importer`, `path`, `options`, `add` | The same with an importer you name |
| `save` | `path` | Saves the scene |
| `export` | `exporter`, `path`, `options` | Writes it with an exporter that a plugin brings |
| `package` | `path`, `options` | Makes a [program of the game](games.md#packaging) below that folder. The options go before the settings that are kept, and its code has to be built |

**The scene**

| `do` | Takes | What it does |
| --- | --- | --- |
| `create` | `name`, `component` or `shape`, `position`, `angles`, `scale`, `set` | Makes an entity. A `shape` is `Cube`, `Sphere`, `Cylinder`, `Ramp` or `Plane`, and `set` has fields of the component |
| `set` | `entity`, `component`, `property`, `value` | Changes one field. `Enabled` switches the component on and off |
| `place` | `entity`, `position`, `angles`, `scale` | Moves it. What is not given stays |
| `material` | `id`, `property`, `value` | Changes a material |
| `select` | `entities` | Selects, for commands that work on the selection |
| `pick` | `area`, `camera`, `width`, `height` | Selects what is seen in a part of the picture |
| `command` | `name`, `arguments` | Runs any command of the menus, such as `Edit.Group` |
| `undo`, `redo` | `times` | Goes back and forth in the history |
| `describe` | | Counts of entities, components and assets |
| `ids` | `kind` | The ids of all assets, or of one kind |

**Pictures**

| `do` | Takes | What it does |
| --- | --- | --- |
| `shot` | `out`, `width`, `height`, `camera`, `settings`, `time`, `selected` | A picture of the scene |
| `camera` | `camera` | Moves the Editor's own camera |
| `measure` | `frames`, `camera`, `to`, `settings` | How long a frame takes, and each pass of it. With `to` it flies there and back |
| `picture` | `out`, `frames` | A picture of the whole Editor. Needs `window` |
| `frames` | `count` | Lets the Editor draw that many. Needs `window` |

A `camera` is `{ "position", "target" or "forward", "fov", "near", "far" }`.

**Games**

| `do` | Takes | What it does |
| --- | --- | --- |
| `code` | | Builds the game's code and loads it |
| `play` | `camera` | Starts the game, at the scene's own start or at the camera |
| `act` | `move`, `look`, `jump`, `crouch`, `sprint`, `actions`, `seconds` | Lets time pass while the player does this, and says where they are and what they see |
| `stop` | | Ends it |

**Checks**

| `do` | Takes | What it does |
| --- | --- | --- |
| `plugin` | `name`, `action`, `times` | `load`, `unload` or `reload` |
| `plugins` | | All plugins, and why one failed |
| `restore` | | Loses the graphics device and brings it back |
| `unpack` | | Unpacks compressed textures, to compare pictures between graphics cards |
| `left` | `offer`, `recover` | Unsaved work of an Editor that crashed |

Any step can have `"fails": true`. It then counts as good only if it fails.

### What a picture can be told

`settings` of `shot` and `measure` turn parts of the picture on and off. They are the fields of
[`RenderSettings`](../src/Engine/Renderer/3D/SceneRenderer.hpp), so they count in code as well:

| Name | Default | What it does |
| --- | --- | --- |
| `Mode` | `Lit` | One of the [view modes](editor.md#view-modes) |
| `Smooth` | `TAA` | `Off`, `FXAA` or `TAA` |
| `Shadows`, `Occlusion`, `Bloom`, `Fog`, `Water`, `Decals`, `SkyMap`, `ToneMap`, `Dither`, `HideBehind` | on | A part of the picture each. `HideBehind` leaves out what is hidden behind something else |
| `Collision`, `Effects`, `Grid` | off | Marks of the Editor |
| `IgnoreBake` | off | The engine's light in place of baked light |
| `ShadowDistance` | 400 | How far the sun's shadows go, in metres |
| `BloomIntensity`, `BloomThreshold` | 0.12, 1.25 | How much glows, and from which brightness |

### The report

It names the graphics card, and has an object for each step: `do`, `ok`, `total` in milliseconds, what the step had to
say, `error` if it failed, and `messages` with errors that were logged meanwhile. `failed` counts the steps that did not
work. The same objects are written to the output, one a line, as the script runs.

## An AI in the Editor

`IzEngine --mcp` is a server for the [Model Context Protocol](https://modelcontextprotocol.io), which AI assistants such as
Claude Code can use. The assistant opens scenes, changes them, looks at pictures of them, writes a game's code and plays
it.

### Setting it up

An Editor of its own, without a window:

```powershell
claude mcp add izengine -- C:/IzEngine/IzEngine.exe --mcp --root C:/Games/MyGame
```

| Option | What it does |
| --- | --- |
| `--root folder` | A folder it may write below. May be given several times. Without one it is `Exports` in the project folder |
| `--project folder` | Where settings are kept |
| `--plugins folder` | More plugins. May be given several times |
| `--dx9`, `--software` | As for the [Editor](editor.md#starting-it) |

Or the Editor that you have open, so that you see what it does:

1. Allow it with `Tools > AI Access`.
2. Add the server with `--attach`:

```powershell
claude mcp add izengine -- C:/IzEngine/IzEngine.exe --mcp --attach
```

With several Editors open, put the number of a process behind `--attach`. The changes of the AI are in the same undo
history as yours.

### Tools

| Tool | What it does |
| --- | --- |
| **Looking** | |
| `scene_info` | What is open: its size, components, assets, camera, and where files may be written |
| `list_entities`, `get_entity` | Entities by name, component, parent or place, and all about one of them |
| `list_components` | Every component with its fields, their ranges and what they mean |
| `list_assets`, `get_material` | Meshes, materials, textures and sounds, and the values of a material |
| `list_looks` | Pipelines, passes and shaders with their values. With `check`, what the compiler has against each |
| `list_formats` | Importers and exporters with their options |
| `render_view` | A picture, from the Editor's camera or any place, in any view mode |
| `trace` | What is hit from a point in a direction |
| **Changing** | |
| `create_entity`, `change_entity` | With name, parent, place, and components with their fields |
| `duplicate_entities`, `delete_entities`, `select_entities` | Several at once |
| `create_material`, `change_material` | Materials, also starting from another one |
| `set_camera` | Moves the Editor's camera, or shows some entities |
| `undo`, `redo` | The history of the Editor |
| **Files** | |
| `new_scene`, `open_file`, `import`, `save_scene`, `save_prefab` | As in the File menu |
| `export` | Writes the scene with an exporter of a plugin |
| `package_game` | Makes a [program of the game](games.md#packaging) |
| **Playing** | |
| `build_code` | Compiles the game's code and names every mistake |
| `play`, `act`, `stop_playing` | Starts the game, walks, looks and presses keys, and says where the player is and what is in front |

Plugins add tools of their own, with the name of the plugin in front.

An AI can also change how a scene looks: it writes a shader into the `Shaders` folder that `list_looks` names, checks it
there, and sets it in the scene or in a material. See [Looks](looks.md).

### What it may do

- It writes only below its folders. It can read what you can read.
- It starts no program but the compiler, for the code of a game. That code runs with all your rights, as any program you
  build does.
- In an Editor that you have open, code that came with a scene is not built until you have built it once yourself.
- It drops unsaved work only if it says so, and never in an Editor that you have open.
- The server is reached by the program that started it, or with `--attach` by programs of the same user on the same
  computer. It opens no network port.

## In a program of your own

`MCP::Server` is part of the engine, not of the Editor. A game client can offer an AI tools of its own:

```cpp
#include "Engine/MCP/Channel.hpp"
#include "Engine/MCP/Server.hpp"

using namespace IzEngine;

class ScoreService
{
public:
	ScoreService()
	{
		Protocol.Add(MCP::Tool{ .Name = "score",
			.Help = "The score of the player",
			.ReadOnly = true,
			.Run = [](const nlohmann::json&) { return MCP::ToolAnswer{ { { "score", 1200 } }, {} }; } });
	}

	// Once a frame.
	void Update()
	{
		for (const std::string& line : Line->Take())
		{
			const std::string answer = Protocol.Handle(line);
			if (!answer.empty())
				Line->Send(answer);
		}
	}

private:
	MCP::Server Protocol{ "A game that is running. The score is that of the player." };
	Scope<MCP::Channel> Line = MCP::Channel::Listen("MyGame");
};
```

`MCP::Channel` carries the messages. `Listen` opens a pipe that only programs of the same user can reach, `Bridge`
connects the standard streams of a second program to it, which is what `--mcp --attach` does, and `Standard` is for a
program that the AI starts itself. Tools that plugins register with `context.Add` are offered as well.
