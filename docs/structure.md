# Structure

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
    Player/                  the program that an exported game starts with
    Plugins/                 GLTF, Looks, Media, and any plugin cloned beside them
    Examples/                one program for each graphics API
    Tools/                   the crash reporter and the browser's own process
resources/shaders/           one set of shaders for every API
resources/icons/             the icon; iz_icon gives it to a program
```

## The renderer in layers

A program stops at the layer it needs.

| Layer | What it gives | Needs |
| --- | --- | --- |
| `Renderer/Device` | Textures, buffers, programs, targets, drawing | An API |
| `Renderer/Camera` | Where a picture is taken from | Nothing |
| `Renderer/2D` | Shapes, pictures, text and HUD elements | A device |
| `Renderer/3D` | A whole lit 3D scene | A device and `BUILD_SCENE` |
| `Renderer/Renderer` | Frames in the window: 2D first, ImGui over it | A device |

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
