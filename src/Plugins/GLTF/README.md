# glTF

Opens glTF 2.0 files, `.gltf` and `.glb`, in the Editor and in any program that uses the engine. It is also the
example to copy when writing a plugin: small, public, and using nothing but the plugin interface.

## Writing a plugin

A plugin is a folder in `src/Plugins` with a `CMakeLists.txt`, a description and a DLL.

```
src/Plugins/Mine/
    CMakeLists.txt       add_library(Mine SHARED ...) and iz_plugin(Mine)
    Mine.plugin.json     what the engine reads before any of the plugin's code runs
    Module.cpp           the one class the engine knows
```

`iz_plugin(Mine)` links the engine and builds into `bin/<config>/Plugins/Mine`, where the Editor looks.

**The description** names the plugin and what it needs. The engine refuses a plugin made for another `Interface`, one
whose dependencies are missing, too old or in a circle, and says why in the Plugins panel.

```json
{
	"Name": "Mine",
	"Label": "My plugin",
	"Version": "1.0",
	"Interface": 4,
	"Kind": "Runtime",
	"Dependencies": [{ "Name": "GLTF", "Version": "1.0" }]
}
```

`Kind` is `Runtime`, or `Editor` for one that makes no sense without the Editor. The library beside the description is
looked for under the plugin's name; `Module` names another one.

**The module** hands over what the plugin adds. [Module.cpp](Module.cpp) is a whole one.

```cpp
class MyModule : public PluginModule
{
public:
	bool Load(PluginContext& context, std::string& error) override
	{
		context.Add(CreateScope<MyImporter>());
		return true;
	}
};

IZ_PLUGIN(MyModule)
```

| Added with `context.Add` | What it is |
| --- | --- |
| `Importer`, `Exporter` | Fill a scene from something, or write something from a scene |
| `AssetType` | How a kind of asset looks in the Content Browser |
| `Render::PassAddition` | A pass of its own, before, after or instead of one of the engine's |
| `Render::Pipeline` | A whole way to draw a frame. [Looks](../Looks) adds two |
| `Panel`, `SettingsPage`, `Overlay` | Parts of the Editor's window, drawn with ImGui |
| `Command`, `MenuItem`, `ToolbarButton` | Something to do, and the ways to reach it |
| `MCP::Tool` | Something an AI may ask for. Importers and exporters are offered to it already |

`World::ComponentTypes::Add<T>` adds a component with its properties, which the Editor shows, saves and undoes by itself.

What holds for all of them:

- The engine owns what it is given and destroys it before the DLL goes. A plugin can be unloaded and loaded again at
  any time, so it must not leave threads, hooks or pointers behind. `Unload` is there for what the engine cannot know.
- Slow work goes through `context.Start`, which runs it aside and stops it with the plugin. `Importer::Import`
  already runs like that, on a scene of its own: report progress often, since cancelling happens there.
- Failing is throwing. The user reads the text, and what was open stays open.
- `context.Editor()` is null outside the Editor. Look before adding panels, as Module.cpp does.
- Changes to the scene go between `BeginEdit` and `EndEdit`, which makes them one step of undo.
- Asset ids start with `ImportRequest::Prefix` and must come out the same each time, or a saved scene loses what it
  refers to.

- An `MCP::Tool` takes its orders from an AI, which may have read them in a file. Let it start no program and choose no
  folder, and check every name it gives against a list of your own.

Without the Editor a program loads plugins itself:

```cpp
PluginManager::Start({ .Folders = { "Plugins" }, .Cache = "PluginCache" });
PluginManager::LoadAll();
World::Scene scene;
Importer* importer = Importer::For("room.glb");
const ImportRequest request = { .Path = "room.glb", .Prefix = "room" };
const Ref<Job> job = Jobs::Start({ .Name = "Open",
	.Work = [&](JobContext& context) { importer->Import(request, scene, context); } });
Jobs::Wait(job);
```

## What it reads

Meshes with every kind of triangle list, two sets of texture coordinates and vertex colours; the node tree; skins;
animations of nodes and joints; cameras; metal and roughness materials with all three alpha modes; sparse and
normalized accessors; buffers and pictures inside the file, beside it or as base64.

| Extension | |
| --- | --- |
| `KHR_lights_punctual` | The strongest directional light becomes the scene's sun |
| `KHR_texture_transform` | One layout for each material |
| `KHR_materials_unlit`, `_ior`, `_specular`, `_emissive_strength` | |

Left out, with a note in the panel where a file has them: Draco and meshopt compression, KTX2 pictures, morph target
animation, and the other material extensions.

| Option | |
| --- | --- |
| `Scene` | The number of the scene to open, instead of the file's own choice |
| `LightScale` | Multiplies every lamp |
| `Environment` | `false` leaves out the sky and the sun |

## Where the engine differs from glTF

- **Tangents** in a file are not used. The renderer works out the frame of a normal map from the texture coordinates,
  mirrored ones included, so a mesh needs none.
- **Normal maps** point down in the engine, as in the games it was made for, and up in glTF. The importer turns the
  green channel over.
- **Colours** are stored to the power of 2.2 instead of sRGB's curve. Pictures and factors are converted.
- **Lamps**: glTF counts in candela, and the engine leaves out a division by pi. An intensity of 1 here is pi there.
  Blender's exporter writes lumens unless "Unitless" is chosen; import a file that is too bright with `LightScale`, which the
  Editor's windows do not offer: a step of a batch or the MCP server's `import` takes options.
- **Lamps without a range** end where they are too weak to see.
- **Animated nodes** become one mesh with a skeleton, so a moving object is one entity.

`tests/scenes/scenes.py` makes the sample files in that folder with Blender.
