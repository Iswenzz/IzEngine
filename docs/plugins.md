# Plugins

A plugin is a DLL with a description beside it. It can be loaded and unloaded while the program runs, in the Editor, in
a tool and in a game client alike. What it adds is kept by the engine, under the plugin's name, and goes with it.

- [A first plugin](#a-first-plugin)
- [The description](#the-description)
- [What a plugin can add](#what-a-plugin-can-add)
- [A panel and a command](#a-panel-and-a-command)
- [Rules](#rules)
- [A plugin with a solution of its own](#a-plugin-with-a-solution-of-its-own)
- [When a plugin does not load](#when-a-plugin-does-not-load)
- [In your own program](#in-your-own-program)

## A first plugin

This one opens a small text format and gives an AI one tool. It is a folder in `src/Plugins` with three files.

`Dots.cpp`:

```cpp
#include "Engine/Assets/Shapes.hpp"
#include "Engine/Plugins/Common.hpp"

using namespace IzEngine;

// Opens .dots files: one "x y z" a line, and a ball for each.
class DotsImporter : public Importer
{
public:
	DotsImporter()
	{
		Name = "dots";
		Label = "Dots";
		Extensions = { ".dots" };
	}

	void Import(const ImportRequest& request, World::Scene& scene, JobContext& job) override
	{
		std::ifstream file(request.Path);
		if (!file)
			throw std::runtime_error("the file cannot be read");

		const std::string mesh = request.Prefix + "ball";
		scene.Library.Add(Assets::Shapes::Sphere(mesh, 0.5f));
		for (vec3 at; file >> at.x >> at.y >> at.z;)
		{
			World::Entity& ball = scene.Create("Ball");
			ball.SetLocal({ .Position = at });
			ball.Add<World::MeshComponent>()->Mesh = mesh;
		}
		job.Progress(1.0f, "Done");
	}
};

class DotsModule : public PluginModule
{
public:
	bool Load(PluginContext& context, std::string&) override
	{
		context.Add(CreateScope<DotsImporter>());

		// An AI may use this one over the MCP server, as dots_help.
		context.Add(MCP::Tool{ .Name = "help",
			.Help = "Says what a .dots file looks like",
			.ReadOnly = true,
			.Run = [](const nlohmann::json&) { return MCP::ToolAnswer{ "one x y z a line", {} }; } });
		return true;
	}
};

IZ_PLUGIN(DotsModule)
```

`Dots.plugin.json`:

```json
{
	"Name": "Dots",
	"Label": "Dots",
	"Version": "1.0",
	"Description": "Opens .dots files",
	"Author": "Iswenzz",
	"Interface": 4
}
```

`CMakeLists.txt`:

```cmake
add_library(Dots SHARED Dots.cpp)
target_precompile_headers(Dots PRIVATE ../../Engine/Core/Common.hpp)
iz_plugin(Dots)
```

The Editor with a file that the plugin opened, on a floor and under a sky that were added by hand:

![The Editor with twelve balls in a spiral](images/editor.png)

## The description

`Name.plugin.json` lies beside the DLL. It is read without loading any code.

| Field | Default | What it is |
| --- | --- | --- |
| `Name` | | Unique, and the name of its folder. Has to be there |
| `Interface` | | The version of the plugin interface it was written for, now 4. Has to be there |
| `Label` | `Name` | What people see |
| `Version` | `"0"` | Such as `"1.2"` |
| `Description`, `Author` | | Shown in the Plugins panel |
| `Module` | `Name` | The name of the DLL |
| `Kind` | `"Runtime"` | `"Editor"` for one that a packaged game does not need |
| `Enabled` | `true` | Whether it is loaded before the user has said anything |
| `Dependencies` | | Plugins it needs, as `{ "Name": "GLTF", "Version": "1.0" }`. They are loaded first |

## What a plugin can add

| Added with `context.Add` | What it is |
| --- | --- |
| `Importer`, `Exporter` | Files, or whole games, in and out. Importers are found by `File > Open`; an exporter gets a panel or a command of yours, which calls `IEditor::Export` |
| `AssetType` | How a kind of asset looks in the Content Browser |
| `Render::PassAddition` | A pass of its own in the 3D frame, or in place of one. See [Looks](looks.md) |
| `Render::Pipeline` | A whole way to draw a frame, by a name that scenes can pick |
| `Play::Movement`, `Play::Action`, `Play::SystemType` | Ways to walk, keys, and what runs in a [game](games.md) |
| `Physics::Solver`, `Audio::Driver` | Another library for physics or sound |
| `Panel` | A window of the Editor, which is a [`Frame`](interface.md) that gets the Editor to draw with |
| `SettingsPage`, `Overlay` | A page of its Preferences, and drawing over its picture |
| `Command`, `MenuItem`, `ToolbarButton` | Something to do, and the ways to reach it |
| `MCP::Tool` | Something an AI may ask for |

Shaders need no line of code: those in the `Shaders` folder of its sources are packed into `shaders.zip` beside the DLL, and
are there while the plugin is loaded.

What an exporter returns as `Options` is told to scripts and to an AI, and `Controls::Values` draws it in a panel.

`World::ComponentTypes::Add<T>` adds a component. Its fields appear in the Editor, and are saved and undone by
themselves. `context.Start` runs slow work in the background.

Any other class can be added too. That is how a client offers its plugins something of its own:

```cpp
struct Weapon
{
	std::string Name;
	int Damage = 0;
};

void AddWeapons(PluginContext& context)
{
	context.Add(Weapon{ "rocket", 100 });
}

void Fire(const std::string& name)
{
	if (const Weapon* weapon = Registry::Find<Weapon>(name))
		Log::WriteLine("{} takes {}", weapon->Name, weapon->Damage);
}
```

[The glTF plugin](../src/Plugins/GLTF/README.md) is the full guide, with the rules a plugin has to keep, and the example
to copy.

## A panel and a command

`PluginContext` is what a plugin gets at its start: `Add`, `Name`, `Folder` for files of its own, `Start` for a
[job](structure.md#threads), and `Editor`, which is null in any other program.

```cpp
#include "Engine/Plugins/Common.hpp"

using namespace IzEngine;

// Says how many entities are selected.
class CounterPanel : public Panel
{
public:
	CounterPanel()
	{
		Name = "Counter";
		Icon = "calculator";
		Side = DockSide::Right;
	}

	void Draw(IEditor& editor) override
	{
		ImGui::Text("%zu selected", editor.Selection().size());
		if (ImGui::Button("Show them"))
			editor.FrameSelection();
	}
};

class CounterModule : public PluginModule
{
public:
	bool Load(PluginContext& context, std::string&) override
	{
		IEditor* editor = context.Editor();
		if (!editor)
			return true;

		context.Add(CreateScope<CounterPanel>());
		context.Add(Command{ .Name = "Counter.Show",
			.Label = "Show Counter",
			.Help = "Opens the counter",
			.Icon = "calculator",
			.Shortcut = "Ctrl+Alt+K",
			.Run = [editor](const std::vector<std::string>&) { editor->ShowPanel("Counter"); } });
		context.Add(MenuItem{ .Path = "Tools", .Command = "Counter.Show" });
		return true;
	}
};

IZ_PLUGIN(CounterModule)
```

| `IEditor` | What it does |
| --- | --- |
| `Scene()` | The open scene |
| `Selection()`, `Select(ids)`, `FrameSelection()` | What is selected, and showing it |
| `BeginEdit(label, ids)`, `EndEdit()` | Makes everything between them one step of [undo](scenes.md#undo) |
| `OpenImport(importer, request, add)` | Imports something, asking about unsaved work first |
| `Export(exporter, request)` | Writes the scene with an exporter |
| `Notify(text, error)` | Tells the user something |
| `ShowPanel(name)`, `RunCommand(name, arguments)` | Opens a panel, or does what a menu entry does |
| `Settings(section)` | JSON that is kept in `Editor.json` |
| `ProjectFolder()`, `IsChanged()` | Where files are kept, and whether there is unsaved work |

Panels are made with [controls](interface.md#controls) that look like those of the Editor.

## Rules

- **Take nothing back by hand.** What was added with the context is gone before `Unload` runs. `Unload` is for what the
  engine does not know of, such as a thread or a file of your own.
- **Leave nothing behind.** After `Unload` the code of the plugin is not in memory any more. A callback that is still kept
  somewhere else would crash the program.
- **Scene and registry belong to the main thread.** An importer runs in the background and fills a scene of its own, so it
  is free to take its time.
- **Say how far you are.** `JobContext::Progress` also ends the work when the user cancels it.
- **Throw what went wrong.** The Editor shows the text of the exception to the user, or to the AI that asked.
- **Return false from `Load`** with a reason in its last argument if the plugin cannot work here. It is then shown as
  failed, with that reason.

## A plugin with a solution of its own

A plugin in another repository stays out of the engine's solution and builds against the finished engine. Clone it into
`src/Plugins`: git ignores every folder there except `GLTF`, `Looks` and `Media`. Its `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 4.2)
project(Dots LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)

find_package(IzEngine CONFIG REQUIRED)
add_library(Dots SHARED Dots.cpp)
target_precompile_headers(Dots PRIVATE ../../Engine/Core/Common.hpp)
iz_plugin(Dots)
```

Build the engine first, then the plugin with the toolchain that the engine's build has written:

```
cd src/Plugins/Dots
cmake -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_TOOLCHAIN_FILE=../../../build/IzEngineToolchain.cmake
cmake --build build --config Release
```

The DLL goes beside the Editor, into the engine's `build/bin/Release/Plugins/Dots`. Packages of its own come from its own
`vcpkg.json` and go into its DLL; those it shares with the engine come in the engine's versions. ImGui and ImPlot are in
`IzEngine.dll`: call them as usual, without linking them.

## When a plugin does not load

The Plugins panel gives the reason: another `Interface` number, a missing or too old dependency, or a DLL built with
another compiler or configuration than the engine. `IzEngine --safe` starts without loading any.

| Reason | What to do |
| --- | --- |
| It was built for another interface | Build it again with this version of the engine |
| It was built with another compiler, or for Debug instead of Release | Build it like the engine |
| It needs another plugin | Install that one, or turn it on |
| Its description is not readable | The file is not valid JSON, or has no `Name` or `Interface` |
| Its own reason | It comes from the plugin's `Load` |

## In your own program

Name the folder the plugins are in and load them. Stop them before what they use is gone, such as the renderer.

```cpp
void LoadPlugins()
{
	const std::filesystem::path folder = Environment::Path(Directory::Plugins);
	PluginManager::Start({ .Folders = { folder }, .Cache = folder / "Cache" });
	PluginManager::LoadAll();
}
```

`PluginContext::Editor` is null outside the Editor, so a plugin checks it before it adds panels.
