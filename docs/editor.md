# Editor

`IzEngine.exe` opens, changes and plays scenes, and packages games. A scene is a `.iz` file, and plugins add other formats.

![The Editor with the level that a new scene starts with](images/preview.webp)

- [Starting it](#starting-it)
- [The window](#the-window)
- [Moving around](#moving-around)
- [Selecting and changing](#selecting-and-changing)
- [Keys](#keys)
- [View modes](#view-modes)
- [Bringing things in](#bringing-things-in)
- [Files and settings](#files-and-settings)

Two things have a page of their own: playing a scene, writing its code and packaging it are in [Games](games.md), and
running the Editor from a script or by an AI is in [Automation](automation.md).

## Starting it

```
IzEngine [file] [options]
```

| Option | What it does |
| --- | --- |
| `--project folder` | Where settings and files are kept |
| `--dx9` | Draws with DirectX 9 instead of 11 |
| `--software` | Draws on the processor |
| `--debug` | Turns on DirectX's own checks |
| `--safe` | Loads no plugins |

A new scene has a small level to walk through, with squares of one metre. `File > New Empty Scene` has only the sky and
the sun, and `Show > Grid` in the viewport turns off the lines at height 0.

## The window

| Panel | What it does |
| --- | --- |
| Viewport | The scene. Its buttons choose the camera, the view mode and what is shown |
| Outliner | The tree of entities: search, hide, lock, group, and drag one below another |
| Details | The fields of what is selected, also of several at once, and those of a plugin's components |
| World Settings | Sky, sun, fog, water, exposure, colours, and the look of the scene |
| Content Browser | Meshes, materials, textures and sounds with thumbnails |
| Asset | The asset that is selected there. Materials can be changed |
| Output Log | Messages, with a filter |
| History | Every step of undo. A click goes back to it |
| Statistics | What each pass of a frame costs, and how much is drawn |
| Jobs | Slow work, how far it is, and a way to end it |
| Plugins | Load, unload and reload, and why one failed |
| Packaging Settings | The title, first scene and window of a [packaged game](games.md#packaging) |
| Preferences | Interface size, volume, autosave, renderer, steps for snapping, and every shortcut |
| Controls | All that the mouse and the keys do |

Panels are in the **Window** menu. They dock into each other, and out of the main window. The arrow beside the close
button puts a group away in a strip at the edge: a click on its name there shows it over the others, and its pin docks it
again. `F11` hides everything but the viewport.

The toolbar plays the scene, and `Platforms` in it makes a program of the game. The strip at the bottom shows slow work,
errors, and whether the scene is saved.

## Moving around

| Mouse | What it does |
| --- | --- |
| Right drag | Looks around |
| Right, with `W` `A` `S` `D` | Flies. `E` and `Q` go up and down, `Shift` is faster |
| Right, with the wheel | Changes how fast it flies |
| Wheel | Forward and back |
| Middle drag | Slides |
| `Alt` + left drag | Turns around what is selected |

`F` brings the selection into view, and `Home` the whole scene. `Alt+J`, `Alt+K` and `Alt+Shift+H` look along an axis.

## Selecting and changing

A left click selects, `Ctrl` adds or removes, and dragging draws a rectangle. A click on empty space selects nothing.

| To | Do |
| --- | --- |
| Move, turn or scale | `W`, `E` or `R` shows the handles. `Ctrl` while dragging turns snapping round, and `X`, `Y` or `Z` keeps to an axis |
| Do it without the handles | `Shift+G`, `Shift+R` or `Shift+S`, then move the mouse. A click accepts it |
| Take it back while dragging | `Escape`, or a right click |
| Copy while dragging | `Alt` and drag a handle |
| Change the axes | ``Ctrl+` `` switches between those of the world and those of the entity |
| Set it down | `End` puts it on the ground below |
| Put something in | `Create`, or drag a mesh from the Content Browser into the viewport |
| Change how it looks | Drag a material from the Content Browser onto it |

Every change is one step of undo, whether it was made in a panel, with a handle, by a plugin or by an AI.

## Keys

`Ctrl+P` finds a command by its name. Every shortcut below can be changed in `Edit > Editor Preferences`.

| File | | Edit | |
| --- | --- | --- | --- |
| `Ctrl+N` | New scene | `Ctrl+Z`, `Ctrl+Y` | Undo, redo |
| `Ctrl+O` | Open | `Ctrl+X`, `Ctrl+C`, `Ctrl+V` | Cut, copy, paste |
| `Ctrl+I` | Add a file to the scene | `Ctrl+D` | Duplicate |
| `Ctrl+S` | Save | `Delete` | Delete |
| `Ctrl+Shift+S` | Save as | `Ctrl+G` | Group |
| `Alt+F4` | Exit | `Ctrl+,` | Preferences |

| Select | | Play | |
| --- | --- | --- | --- |
| `Ctrl+A` | Everything | `Alt+P` | Play |
| `Escape` | Nothing | `Alt+Shift+P` | Play from here |
| `Ctrl+Shift+I` | What was not selected | `F7` | Build the code |
| `Shift+E` | All with the same mesh | `Escape` | Stop |
| `H` | Hide | `Shift+F1` | Free the mouse while playing |
| `Alt+H` | Show only what is selected | | |
| `Ctrl+H` | Show everything | | |

| View | | View | |
| --- | --- | --- | --- |
| `F1` | Fog | `Alt+4` | Lit |
| `F2` | Shadows | `Alt+3` | Unlit |
| `F3` | Water | `Alt+2` | Wireframe |
| `F4` | The engine's light in place of baked light | `Alt+6` | Baked light |
| `F5` | What is solid, over the picture | `Alt+C` | Collision |
| `G` | Without the Editor's marks | `F11` | Only the viewport |
| `Q` `W` `E` `R` | Select, move, turn, scale | `F12` | All controls |

`F2` renames in the Outliner.

## View modes

| Mode | What it shows |
| --- | --- |
| Lit | The scene as it will look |
| Unlit | Colours without light |
| Wireframe | Triangles |
| Baked Lighting | Only light that came with the scene |
| Base Color, World Normal, Roughness, Metallic, Specular, Ambient Occlusion | One value of the surfaces |
| Scene Depth | How far away everything is |
| Collision | What is solid |

The **Show** menu turns single things on and off, such as fog, shadows, bloom, decals and the grid, and also the passes
and overlays that plugins add. This is for looking only: it changes neither the scene nor a packaged game.

## Bringing things in

`File > Open` opens a scene or any file a plugin can read. `File > Add to Scene`, or dropping a file on the window, puts it
into the open scene.

| Files | Read by |
| --- | --- |
| `.gltf`, `.glb` | GLTF, which also writes them |
| `.png`, `.jpg`, `.bmp`, `.dds` | Media |
| `.hdr` | Media. It becomes the sky and lights the scene, and the sun in it casts shadows |
| `.wav`, `.mp3`, `.ogg`, `.flac` | Media |

A scene keeps the path of what was brought in, and reads it again each time it is opened: see
[The scene file](scenes.md#the-scene-file). [Plugins](plugins.md) add other formats.

The other way, a plugin that writes files of its own has a panel for it.

## Files and settings

Settings are in the project folder, which is `%LOCALAPPDATA%\IzEditor` unless `--project` names another.

| Name | What it is |
| --- | --- |
| `Editor.json` | Preferences, shortcuts, the layout of the panels, and the last files |
| `Editor.log` | What the Editor did this time |
| `Autosave/` | Copies of unsaved work, every five minutes. After a crash, the next start offers them |
| `Shaders/` | [Shaders](looks.md) of a scene that has no file yet |
| `Exports/` | Where an AI writes if it was given no folder |
| `PluginCache/` | Copies of the plugins that are loaded, so that you can build them again meanwhile |

A scene that has a file keeps what belongs to it beside it: `Code/` for the code of a game, `Shaders/` for its shaders,
and prefabs as other `.iz` files.
