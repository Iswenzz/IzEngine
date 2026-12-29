# Documentation

New here? Read [Getting started](getting-started.md), then the page for what you want to make.

## Basics

| Page | What is in it |
| --- | --- |
| [Getting started](getting-started.md) | Building, the first scene, the first code, common problems |
| [Structure](structure.md) | Folders, layers, threads, and what may know what |
| [Modules](modules.md) | Switches, packages, presets, and adding the engine to a project |

## Building blocks

| Page | What is in it |
| --- | --- |
| [Rendering](rendering.md) | The device, 2D, text, HUD layout, 3D scenes, pictures without a window |
| [Scenes](scenes.md) | Entities, components, assets, the scene file and packages |
| [Looks](looks.md) | Lighting, materials, tone curve, effects, passes and pipelines of your own |
| [Interface](interface.md) | Windows, docking, controls, themes and notifications |

## Making something

| Page | What is in it |
| --- | --- |
| [Editor](editor.md) | Panels, mouse and keys, files and settings |
| [Games](games.md) | Playing a scene, code in C++, prefabs, sound and packaging |
| [Automation](automation.md) | Scripts, and the server that lets an AI use the Editor |
| [Plugins](plugins.md) | Writing, building and loading a plugin. The [glTF plugin](../src/Plugins/GLTF/README.md) is the example to copy |
| [Game clients](game-clients.md) | Hooks, a game's own device, a HUD, network and crash reports |

## Working on the engine

| Page | What is in it |
| --- | --- |
| [AGENTS.md](../AGENTS.md) | The rules for code, tests and commits |
| [Tests](../tests/README.md) | Every test, and how to run one of them |

## Conventions

- Lengths are metres, Y is up, and coordinates are right-handed. A camera looks along its own negative Z.
- Angles are degrees in the Editor, in scripts and in component fields.
- Colours go from 0 to 1, and light may be brighter than that.
- Code samples assume `using namespace IzEngine;`.
