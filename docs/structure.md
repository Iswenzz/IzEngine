# Structure

Where things are, what may know what, and how to extend the engine itself.

- [Folders](#folders)
- [Layers](#layers)
- [The renderer in layers](#the-renderer-in-layers)
- [Parts with a name](#parts-with-a-name)
- [Threads](#threads)
- [Who may know what](#who-may-know-what)
- [Adding a graphics API](#adding-a-graphics-api)
- [Adding a system](#adding-a-system)

## Folders

```
src/
    Engine/
        Assets/              pictures, skies, simple shapes, the library of a scene
        Audio/               sounds behind one interface
        Backend/
            CEF/             web pages
            DX9/  DX11/      one graphics API each, behind Renderer/Device
            ImGUI/           the interface: windows, controls, themes, notifications
            Jolt/            physics, behind Physics
            MiniAudio/       sound, behind Audio
            OpenXR/          headsets
        Core/                window, files, input, memory, network, jobs, math, log
        MCP/                 a server for an AI: its protocol, its tools and who may connect
        Physics/             bodies and contacts behind one interface
        Platform/Windows/    everything that calls Windows
        Play/                a scene that is played: characters, code, prefabs, sounds
        Plugins/             the plugin interface and its manager
        Renderer/
            Device/          the graphics card behind one interface
            Camera/          the camera and what moves it
            2D/              Draw2D, Font, Text, HUD, Textures
            3D/              SceneRenderer, which draws a Scene, and the passes a frame is made of
            Renderer.cpp     the frames of a program
        Scene/               entities, components, scene files, packages, undo
    Editor/                  the Editor, its scripts and its tools for an AI
    Player/                  the program that a packaged game starts with
    Plugins/                 GLTF, Looks, Media, and any plugin cloned beside them
    Examples/                one program for each graphics API
    Tools/                   the crash reporter and the browser's own process
cmake/                       the switches, and the functions iz_plugin, iz_icon and iz_no_console
docs/                        these pages
resources/
    fonts/                   the fonts of the interface and the HUD
    icons/                   the icon; iz_icon gives it to a program
    shaders/                 one set of shaders for every API
tests/                       scripts that drive the finished programs, and their scenes
```

Tests of a class are in a `__test__` folder beside it.

## Layers

| Layer | Folders | Depends on |
| --- | --- | --- |
| Programs | `Editor`, `Player`, `Examples`, a client or a tool | Everything below |
| Plugins | `src/Plugins`, a game's code | The engine, never a program |
| Games | `Play` | Scenes, and the interfaces of physics and sound |
| Scenes | `Scene`, `Assets`, `Renderer/3D` | The device and the core |
| Drawing | `Renderer/2D`, `Backend/ImGUI` | The device and the core |
| Device, physics, sound | `Renderer/Device`, `Physics`, `Audio` | The core. These are interfaces |
| Core | `Core` | The standard library |
| Implementations | `Platform`, `Backend` | The interface they fill in, and one library or system |

In the Editor's build the engine is one DLL, `IzEngine.dll`, so that the Editor, the plugins and a packaged game share
it. ImGui and ImPlot are inside it, since there can be only one of each, and plugins call them there. Any other library
is inside the DLL or program that uses it. In a client or a tool the engine is a static library, and only what is used
ends up in the program.

## The renderer in layers

A program stops at the layer it needs.

| Layer | What it gives | Needs |
| --- | --- | --- |
| `Renderer/Device` | Textures, buffers, programs, targets, drawing | An API |
| `Renderer/Camera` | Where a picture is taken from | Nothing |
| `Renderer/2D` | Shapes, pictures, text and HUD elements | A device |
| `Renderer/3D` | A whole lit 3D scene | A device and `BUILD_SCENE` |
| `Renderer/Renderer` | Frames in the window: 2D first, ImGui over it | A device |

## Parts with a name

Everything that can be swapped is an object with a `Name` in the [`Registry`](../src/Engine/Plugins/Registry.hpp),
together with who added it. A kind can be any class: importers, commands, windows, passes, pipelines, ways of moving,
physics solvers, or one of your own.

```cpp
struct Greeting
{
	std::string Name;
	std::string Text;
};

void Greet()
{
	Registry::Add("My program", Greeting{ "english", "Hello" });

	if (const Greeting* greeting = Registry::Find<Greeting>("english"))
		Log::WriteLine("{}", greeting->Text);
}
```

- The newest of a name is found first. That is how a plugin takes the place of a part of the engine, and how the
  engine's own comes back when the plugin leaves.
- What a plugin added goes with it. Nothing has to be taken back by hand.
- The engine adds its own parts in the same way, so there is nothing a plugin cannot do that the engine can.

## Threads

| Thread | What runs on it |
| --- | --- |
| The main one | Windows, input, the scene, the registry, plugins, the interface and drawing |
| Jobs | Slow work, such as an import or an export: see `Jobs` and `JobContext` |
| Others of the engine | Compiling shaders, requests over the network, sound |

- A [`Device`](../src/Engine/Renderer/Device/Device.hpp) is used by the thread that made it. On DirectX 11, textures and
  buffers can be created on any.
- A job fills an object of its own and hands it over at its end: `JobDesc::Done` runs on the main thread.
- An asset library can be read from any thread and is changed on the main one.
- `JobContext::Progress` ends the work of a job that was cancelled, so call it often.

## Who may know what

- Only `Backend/DX9` and `Backend/DX11` include a DirectX header. Everything else asks `RHI::Device`.
- Only `Platform/Windows` and the backends call Windows. Its functions implement classes that `Core` declares.
- The 2D drawing knows neither ImGui nor scenes, so it works in a tool as well as over a game.
- The window knows neither the renderer nor the interface. The interface listens to its messages.
- What two programs need is a part of the engine: the Editor has no window, dialog, theme or control of its own.
- The engine never names a plugin.
- The engine's own look is made of parts a plugin could have brought: passes, a pipeline and shaders with a name.
- Nothing in `Engine` includes a file of `Editor`.

## Adding a graphics API

Write one class that fills in [`RHI::Device`](../src/Engine/Renderer/Device/Device.hpp) in a new `Backend` folder, and
return it from [`Device::Create`](../src/Engine/Renderer/Device/Device.cpp). The shaders are HLSL and are compiled when
the program runs, so an API that takes something else needs a translation step. The 2D and the 3D drawing follow by
themselves. ImGui's own drawing needs a `Painter`.

## Adding a system

Windows is the only one so far. Another one needs its own folder beside `Platform/Windows` with the same functions, and
a graphics API that runs there.
