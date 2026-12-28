# Plugins

A plugin is a DLL with a description beside it. It can be loaded and unloaded while the program runs, in the Editor, in
a tool and in a game client alike. What it adds is kept by the engine, under the plugin's name, and goes with it.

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
	"Interface": 3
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

## What a plugin can add

| Added with `context.Add` | What it is |
| --- | --- |
| `Importer`, `Exporter` | Files, or whole games, in and out |
| `AssetType` | How a kind of asset looks in the Content Browser |
| `Render::PassAddition` | A pass of its own in the 3D frame, or in place of one. See [Looks](looks.md) |
| `Render::Pipeline` | A whole way to draw a frame, by a name that scenes can pick |
| `Play::Movement`, `Play::Action`, `Play::SystemType` | Ways to walk, keys, and what runs in a [game](games.md) |
| `Physics::Solver`, `Audio::Driver` | Another library for physics or sound |
| `Panel` | A window of the Editor, which is a [`Frame`](interface.md) that gets the Editor to draw with |
| `SettingsPage`, `Overlay` | A page of its Preferences, and drawing over its picture |
| `Command`, `MenuItem`, `ToolbarButton` | Something to do, and the ways to reach it |
| `MCP::Tool` | Something an AI may ask for |

Shaders need no line of code: those in the `Shaders` folder beside the DLL are there while the plugin is loaded.

An exporter whose `Options` are not empty gets a dialog that asks for them.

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
cmake -B build -A x64 -DCMAKE_TOOLCHAIN_FILE=../../../build/IzEngineToolchain.cmake
cmake --build build --config Release
```

The DLL goes beside the Editor, into the engine's `build/bin/Release/Plugins/Dots`. Packages of its own come from its own
`vcpkg.json`; those it shares with the engine come in the engine's versions.

## When a plugin does not load

The Plugins panel gives the reason: another `Interface` number, a missing or too old dependency, or a DLL built with
another compiler or configuration than the engine. `Editor --safe` starts without loading any.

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
