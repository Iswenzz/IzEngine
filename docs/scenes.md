# Scenes

A scene is a tree of entities, the components that give them something to be, and a library of what they show.

- [Making one in code](#making-one-in-code)
- [Entities](#entities)
- [Components](#components)
- [A component of your own](#a-component-of-your-own)
- [Assets](#assets)
- [Materials](#materials)
- [The scene file](#the-scene-file)
- [Undo](#undo)
- [Packages](#packages)

Scenes need `BUILD_SCENE`, which is on for the Editor.

## Making one in code

```cpp
#include "Engine/Assets/Shapes.hpp"
#include "Engine/Scene/Scene.hpp"

using namespace IzEngine;

bool MakeRoom(const std::filesystem::path& file)
{
	World::Scene scene;
	scene.Library.Add(Assets::Shapes::Cube("cube"));
	scene.Create("Sky").Add<World::EnvironmentComponent>();

	World::Entity& table = scene.Create("Table");
	table.SetLocal({ .Position = vec3(0.0f, 0.5f, 0.0f), .Scale = vec3(2.0f, 1.0f, 1.0f) });
	table.Add<World::MeshComponent>()->Mesh = "cube";

	World::Entity& lamp = scene.Create("Lamp", &table);
	lamp.SetLocal({ .Position = vec3(0.0f, 1.0f, 0.0f) });
	if (World::LightComponent* light = lamp.Add<World::LightComponent>())
	{
		light->Intensity = 5.0f;
		light->Range = 6.0f;
		scene.Changed(*light);
	}

	std::string error;
	return World::SceneFile::SaveTo(scene, file, error);
}
```

`Changed` tells whoever built something from a component, such as the renderer, that its values are new. Moving an entity
with `SetLocal` needs no such call.

## Entities

An entity has a number, a name, a place, and any components. It can stand below another one and then moves with it.

| Call | What it does |
| --- | --- |
| `scene.Create(name, parent)` | Makes one |
| `scene.Destroy(id)` | Removes one, with everything below it |
| `scene.Find(id)`, `scene.FindByName(name)` | Finds one. The number never changes, also not in the file |
| `scene.Each(visit)`, `scene.Roots()` | All of them, or those at the top |
| `scene.Of(type)` | Every component of one type, without a search |
| `scene.Reparent(entity, parent)` | Puts it below another one. False if that would make a circle |
| `entity.Local()`, `SetLocal` | Its place relative to its parent: position, rotation and scale |
| `entity.World()`, `SetWorld` | Its place in the world, as a matrix |
| `entity.Visible`, `entity.Locked` | Whether it is shown, and whether the viewport can pick it |

Lengths are metres, Y is up, and coordinates are right-handed. Lamps, cameras and characters look along their own
negative Z.

## Components

These come with the engine. Fields with a default that is not zero or empty have it in brackets.

**Seen**

| Component | Fields |
| --- | --- |
| `Mesh` | `Mesh`, `Material` in place of every material it has, `Bake` for light in its vertices, `CastShadow` (on), `Sky` to be drawn behind everything, `Animation`, `Playing` (on), `Speed` (1) |
| `Terrain` | `Mesh`, `Data` with the heights it was made from, `CastShadow` (on) |
| `Light` | `Kind`: `Point`, `Spot` or `Directional`. `Color` (white), `Intensity` (1), `Range` (10), `InnerAngle` (30), `OuterAngle` (45), `CastShadow`, `Windowed` (on) to end smoothly at the range |
| `Decal` | `Material`, `Opacity` (1), `Sort` |
| `ReflectionProbe` | `Extent` (10), `Falloff` (0.2), `Intensity` (1) |
| `Environment` | See below |

**Played**: see [Games](games.md)

| Component | Fields |
| --- | --- |
| `Camera` | `FieldOfView` (60), `Near` (0.1), `Far` (50000), `Start` for the one that is used first |
| `Character` | `Player` (on; [switched off](games.md#a-player-of-your-own), nobody walks), `Movement` (`Walk`), `Speed` (5), `SprintSpeed` (8), `CrouchSpeed` (2.5), `JumpHeight` (1.1), `Gravity` (20), `Radius` (0.35), `Height` (1.8), `StepHeight` (0.4), `MaxSlope` (50) |
| `Body` | `Motion`: `Static`, `Dynamic` (the default), `Kinematic` or `None`. `Shape`: `Auto`, `Box`, `Sphere`, `Capsule`, `Cylinder`, `Hull` or `Mesh`, which keeps the triangles of what does not fall. `Size` and `Mass`, zero to go by the mesh. `Friction` (0.5), `Bounce`, `Trigger` |
| `Collision` | `Mesh`, `Material`, `Contents` |
| `Sound` | `Sound`, `Kind`: `Point`, `Music`, `Ambience` or `Cue`. `Volume` (1), `Radius`, `Interval` |

**Kept**: shown in the Editor, saved and exported, and left to plugins and exporters

| Component | Fields |
| --- | --- |
| `Effect` | `Effect`, `Kind`, `Direction`, `Interval`, `Sound` |
| `Data` | `Class`, and `Values` as pairs of texts, like the entities of older games |

**Environment** is there once in a scene:

| Group | Fields |
| --- | --- |
| Sun | `SunDirection`, `SunColor`, `SunIntensity` (3), `SunShadows` (on) |
| Ambient light | `AmbientColor`, `AmbientIntensity`, `SkyLight` (1) for how much the sky gives |
| Sky | `Sky`: `Gradient`, `Cube` or `Color`. `HorizonColor`, `ZenithColor`, `SkyMap`, `SkyRotation`, `SkyTint`, `SkyIntensity` (1), `Clouds` (on) |
| Fog | `Fog`, `FogColor`, `FogTopColor`, `FogStart` (32), `FogEnd` (1500), `FogHeight`, `FogFalloff` (0.002) |
| Water | `Water`, `WaterLevel`, `WaterColor` |
| Picture | `AutoExposure`, `Exposure` (1), `Tint`, `Brightness`, `Contrast`, `Saturation`, `Hue`, `Vignette` |
| Look | `Pipeline`, `Surface`, `Lighting`, `Tone`, `Effects`: see [Looks](looks.md) |

## A component of your own

A class with a name and a list of its fields. The Editor shows them, and saving, undo, scripts and an AI know them, with
nothing more to write.

```cpp
#include "Engine/Plugins/Common.hpp"

using namespace IzEngine;

class PatrolComponent : public World::ComponentOf<PatrolComponent>
{
public:
	static constexpr const char* TypeName = "Patrol";
	float Speed = 2.0f;
	vec3 Color = vec3(1.0f);

	static std::vector<Property> Describe()
	{
		return {
			{ .Name = "Speed", .Access = AccessMember<&PatrolComponent::Speed>, .Max = 20.0f, .Help = "Metres a second" },
			{ .Name = "Color", .Type = PropertyType::Color, .Access = AccessMember<&PatrolComponent::Color> },
		};
	}
};

void AddPatrol(PluginContext& context)
{
	World::ComponentTypes::Add<PatrolComponent>("Patrol", "route", "Walks from place to place", context.Name());
}
```

A property can be a `Bool`, `Int`, `Float`, `Vec2` to `Vec4`, `Color`, `Color4`, `Rotation`, `String`, `Choice`, `Flags`,
`Asset`, `Pairs`, or a `Pick` or `Picks` of parts with a name. `Group`, `Min`, `Max`, `Step`, `Options` and `Help` say how
it is shown.

If the plugin of a component is not loaded, its values are kept as they are and saved again.

To let a component do something in a game, make it a [behaviour](games.md#code) instead.

## Assets

`scene.Library` holds what the components name. An asset has an `Id`, which is a text and unique in the library.

| Kind | What it is |
| --- | --- |
| `Mesh` | Vertices, triangles, and a material for each part. Also bones and animations |
| `Material` | How a surface looks |
| `Texture` | A picture with its smaller sizes, compressed or not, flat, cube or layers |
| `Sound` | Samples, or the file they come from |
| `Bake` | Light baked into the vertices of one placement |
| `Attachment` | Any other data, such as the heights of a terrain |

`Cube`, `Sphere`, `Cylinder`, `Ramp` and `Plane` are always there in the Editor and in a packaged game, as
`engine/Cube` and so on. `Assets::Shapes` makes the same ones, in any size, for a program of your own.

Assets are made with `Assets::Mesh::Create()` and the like, and shared by `Ref`. The renderer sends them to the graphics
card when they are first seen.

## Materials

| Group | Fields |
| --- | --- |
| Surface | `Color`, `Metallic`, `Roughness`, `Specular`, `NormalScale`, `OcclusionStrength`, `Emissive`, `AlphaCutoff` |
| Drawing | `Shading`: `Standard`, `Baked`, `Foliage`, `Unlit` or `Terrain`. `Blending`: `Opaque`, `Alpha`, `Additive` or `Multiply`. `TwoSided`, `Decal`, `CastShadow`, `Sort` |
| Pictures | `ColorMap`, `NormalMap`, `SurfaceMap`, `EmissiveMap`, `SecondMap`, `MaskMap`, `LightMap` |
| Mapping | `Scale`, `Offset`, `Scroll`, `WrapU`, `WrapV`, `PointSampled`, `FrameTime` for pictures with several frames |
| A look of its own | `Shader` and `Lighting`: see [Looks](looks.md) |

A material that came from a file can be changed. The scene keeps only what is different, and puts it over the material
again each time the file is read. Materials made in the scene begin with `scene/` and live in it alone.

## The scene file

A `.iz` file is JSON. It holds the entities, and says where everything else comes from:

```json
{
	"IzScene": 1,
	"Name": "Room",
	"Sources": [
		{ "Id": "room", "Importer": "gltf", "Path": "models/room.glb", "Options": {} }
	],
	"Materials": {
		"room/wood": { "Roughness": 0.4 }
	},
	"Entities": [
		{
			"Id": 1,
			"Name": "Lamp",
			"Position": [0.0, 2.0, 0.0],
			"Components": [
				{ "Type": "Light", "Values": { "Intensity": 5.0 } }
			]
		}
	]
}
```

- Only what is not at its default is written, so a change of one field is a change of one line.
- `Sources` are read again when the scene is opened. A changed model shows up without another import. Paths count from
  the folder of the scene.
- `Rotation` is a quaternion, `x` `y` `z` `w`.
- What cannot be read is reported and left out, and the rest of the scene opens.

```cpp
bool OpenRoom(World::Scene& scene, const std::filesystem::path& file)
{
	std::string error;
	std::vector<std::string> problems;
	if (!World::SceneFile::LoadFrom(scene, file, error, problems))
	{
		Log::WriteLine(Channel::Error, "{}: {}", file.string(), error);
		return false;
	}
	for (const std::string& problem : problems)
		Log::WriteLine(Channel::Warning, "{}", problem);
	return true;
}
```

This gives the entities. `SourceReader` reads the assets from the sources, in a [job](structure.md#threads) if you like.

## Undo

`World::History` keeps up to 500 steps. A step has the entities as they were before and after it, not the calls that were
made, so whatever happens between `Begin` and `End` can be taken back.

In a plugin of the Editor it is one call at each end:

```cpp
void Raise(IEditor& editor)
{
	const std::vector<World::EntityId> chosen = editor.Selection();
	editor.BeginEdit("Raise", chosen);

	for (const World::EntityId id : chosen)
	{
		World::Entity* entity = editor.Scene().Find(id);
		World::Transform place = entity->Local();
		place.Position.y += 1.0f;
		entity->SetLocal(place);
	}
	editor.EndEdit();
}
```

## Packages

A `.izpack` file has any number of scenes, each with those of its assets that it uses. It needs neither the sources nor a
plugin that read them, which makes it the format to release a game in.

```cpp
void Pack(const std::filesystem::path& file, Ref<World::Scene> level, JobContext& job)
{
	World::PackageDesc desc;
	desc.Info = { { "Title", "My game" } };
	desc.Scenes["Level"] = std::move(level);
	World::Package::Write(file, desc, job);
}

Ref<World::Scene> Unpack(const std::filesystem::path& file, JobContext& job)
{
	const World::Package package(file);
	return package.Read("Level", job);
}
```

`Platforms > Package Project` writes one for you: see [Games](games.md#packaging).
