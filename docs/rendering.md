# Rendering

From a rectangle over a game to a lit 3D scene, on DirectX 9 and 11 with the same code.

- [The device](#the-device)
- [2D](#2d)
- [Layout](#layout)
- [Your own element](#your-own-element)
- [A 3D scene](#a-3d-scene)
- [A view that moves](#a-view-that-moves)
- [Speed](#speed)
- [What DirectX 9 leaves out](#what-directx-9-leaves-out)
- [Shaders](#shaders)

## The device

`RHI::Device` is the graphics card. The same code runs on DirectX 9 and DirectX 11.

```cpp
void Devices(HWND window, IDirect3DDevice9* game)
{
	// To draw into textures, without a window
	Scope<RHI::Device> own = RHI::Device::Create({ .Api = RHI::Api::DX11 });
	// To draw in a window
	Scope<RHI::Device> shown = RHI::Device::Create({ .Window = window, .VSync = true, .Width = 1280, .Height = 720 });
	// To draw with a game's device
	Scope<RHI::Device> attached = RHI::Device::Create({ .Api = RHI::Api::DX9, .Native = game });
}
```

`Create` returns null if there is no such device. `.Software = true` draws on the processor, which gives the same
picture on every PC, and `.Debug = true` turns on DirectX's own checks.

A texture to draw into:

```cpp
Ref<RHI::Texture> MakeTarget(RHI::Device& device)
{
	return device.CreateTexture({ .Name = "view",
		.Format = RHI::Format::BGRA8,
		.Width = 1280,
		.Height = 720,
		.Use = RHI::TextureUse_Sampled | RHI::TextureUse_Target });
}
```

## 2D

`Draw2D` draws shapes, pictures and text into the targets that are set. In a program with a window, `Renderer` begins and
ends it for every frame. Without one, do it yourself:

```cpp
void Badge(RHI::Device& device, RHI::Texture& target)
{
	Draw2D::Initialize(device);
	device.BeginFrame();
	const RHI::TargetView view = { &target };
	device.SetTargets({ &view, 1 });
	device.ClearColor(0, vec4(0.0f, 0.0f, 0.0f, 1.0f));

	Draw2D::Begin(vec2(target.Desc.Width, target.Desc.Height));
	Draw2D::DrawQuad(vec3(20, 20, 0), vec2(200, 40), vec4(0.2f, 0.6f, 1.0f, 1.0f));
	Draw2D::DrawText("Ready", Font::Create({ .ID = FONT_OPENSANS, .Height = 24 }), vec3(30, 26, 0), vec4(1.0f));
	Draw2D::End();

	device.EndFrame();
	Draw2D::Shutdown();
}
```

`Begin` also takes a camera, for 2D shapes that stand in a 3D world.

## Layout

`Text` is text, `HUD` is a picture or a rectangle, and `Group` arranges other elements. Lengths are in units: 480 are the
height of the screen, whatever its resolution, and nothing is stretched on a wide one.

An element puts its **pivot** on an **anchor** of the screen, then moves by its position. `SetAnchor` takes one point for
both, or one for each.

```cpp
static void Corner()
{
	static HUD logo("Textures/logo.png", -10, -10, 64, 64, vec4(1.0f));
	logo.SetAnchor(Anchors::BottomRight);
	logo.Render();
}
```

Each side has a way to be sized:

| `Sizing` | How long it is |
| --- | --- |
| `Fixed` | `Size`, in units |
| `Percent` | `Size`, as a part of the area from 0 to 1 |
| `Fit` | As large as what is in it. Texts and groups start with this |
| `Fill` | All that others leave |

`MinSize`, `MaxSize` and `Margin` do what their names say.

A `Group` lays its elements out in a `Row`, a `Column` or a `Grid`, each in a cell where its anchor counts as it does on
the screen. With `Flow::Free` the group itself is the area. Groups go into groups.

```cpp
class Scores
{
public:
	Group Board = Group(Flow::Column, 4, Edges(12, 8));
	Group Line = Group(Flow::Row, 20);
	Text Title = Text("Scores", FONT_SPACERANGER, 0, 0, 2, vec4(1.0f));
	HUD Rule = HUD("", 0, 0, 0, 1, vec4(1.0f, 1.0f, 1.0f, 0.4f));
	Text Name = Text("Player", FONT_OPENSANS, 0, 0, 1.4f, vec4(1.0f));
	Text Points = Text("1200", FONT_OPENSANS, 0, 0, 1.4f, vec4(1.0f));

	Scores()
	{
		Board.Color = vec4(0.0f, 0.0f, 0.0f, 0.6f);
		Board.SetAnchor(Anchors::Top);
		Title.SetAnchor(Anchors::Top);
		Rule.Width = Sizing::Fill;

		Board.Add(Title);
		Board.Add(Rule);
		Board.Add(Line);
		Line.Add(Name);
		Line.Add(Points);
	}

	void Render() { Board.Render(); }
};
```

The board is as wide as its widest line, and grows with it. A group does not own its elements: one that is destroyed
leaves it. `Clip` cuts off what sticks out, `Visible` hides an element and closes the gap, and `Wrap` breaks a text into
lines.

The player has a say as well: `UI::HUDMenu` draws a scale, a safe area that is kept free along the edges of the screen,
and the switch to move elements with the mouse. An element with `IgnoreSafeArea` still reaches the edge.

Elements save themselves. A saved place carries `Placement::Version`, and one of another version is left alone, so the
player gets your defaults. When you move yours, raise it before you load anything:

```cpp
Placement::Version += 1;
```

## Your own element

It says how large it is, if it can `Fit`, what it draws, and what it adds to the menu.

```cpp
class Bar : public Element2D
{
public:
	float Value = 0.5f;

	Bar() : Element2D({ 0, -30 }, { 200, 6 }, vec4(1.0f)) { }

	void Draw() override
	{
		Draw2D::DrawQuad(vec3(RenderPosition, 0), RenderSize, vec4(0.0f, 0.0f, 0.0f, 0.5f));
		Draw2D::DrawQuad(vec3(RenderPosition, 0), RenderSize * vec2(Value, 1.0f), Color);
	}

private:
	void Properties() override
	{
		ImGui::Property("Value");
		ImGui::SliderFloat("##value", &Value, 0.0f, 1.0f);
	}

	SERIALIZE_POLY(Bar, Element2D, Value)
};
```

## A 3D scene

With `BUILD_SCENE`. A scene holds entities, an entity holds components, and `Render::SceneRenderer` draws the scene on any
device. This is a whole program, and the picture is what it writes:

```cpp
#include "Engine/Assets/Images.hpp"
#include "Engine/Assets/Shapes.hpp"
#include "Engine/Renderer/3D/SceneRenderer.hpp"

using namespace IzEngine;

int main()
{
	const Scope<RHI::Device> device = RHI::Device::Create({ .Api = RHI::Api::DX11 });
	if (!device)
		return 1;

	World::Scene scene;
	const auto material = [&](const std::string& id, const vec4& color, float metallic, float roughness)
	{
		const Ref<Assets::Material> made = Assets::Material::Create();
		made->Id = id;
		made->Color = color;
		made->Metallic = metallic;
		made->Roughness = roughness;
		scene.Library.Add(made);
	};
	material("stone", vec4(0.62f, 0.6f, 0.58f, 1.0f), 0.0f, 0.8f);
	material("gold", vec4(1.0f, 0.72f, 0.25f, 1.0f), 1.0f, 0.25f);
	scene.Library.Add(Assets::Shapes::Plane("floor", 30.0f, "stone"));
	scene.Library.Add(Assets::Shapes::Sphere("ball", 0.5f, 48, "gold"));

	scene.Create("Sky").Add<World::EnvironmentComponent>();
	scene.Create("Floor").Add<World::MeshComponent>()->Mesh = "floor";
	World::Entity& ball = scene.Create("Ball");
	ball.SetLocal({ .Position = vec3(0.0f, 0.5f, 0.0f) });
	ball.Add<World::MeshComponent>()->Mesh = "ball";

	Render::ViewSetup view;
	view.Width = 960;
	view.Height = 540;
	view.Camera.Position = vec3(1.6f, 1.2f, 2.4f);
	view.Camera.LookAt(vec3(0.0f, 0.45f, 0.0f));

	Render::SceneRenderer renderer(*device);
	std::vector<uint8_t> pixels;
	RHI::Format format;
	std::string error;
	return renderer.Shoot(scene, view, pixels, format)
			&& Assets::Images::SavePng("picture.png", pixels, view.Width, view.Height, error)
		? 0
		: 1;
}
```

![A golden ball on a floor under a blue sky](images/picture.png)

| Component | What it is |
| --- | --- |
| `Mesh`, `Terrain` | Something to see |
| `Light` | A lamp, or a spot |
| `Environment` | Sky, sun, fog, water, exposure and colours |
| `ReflectionProbe` | What mirrors show around a place |
| `Decal` | A picture laid over what is below it |
| `Camera` | A view to go back to |
| `Body`, `Character`, `Collision`, `Sound` | What a [game](games.md) is made of. The renderer only shows where they are |
| `Effect`, `Data` | Kept, shown and exported. Nothing is simulated or played |

The sky is a gradient, a colour or a cube. `Assets::Panorama` makes a cube of a `.hdr` picture, and takes the sun out of it
to be the one that casts shadows. The light of the scene then comes from that sky.

How all this looks can be changed, down to every pass of the frame: see [Looks](looks.md).

## A view that moves

`Shoot` is for one finished picture. For a view that moves, keep a `ViewTargets` and call `Render` each frame. It holds the
textures of that view and what was learned from its last frames, so have one for each view, and draw its result where you
like:

```cpp
class View3D
{
public:
	void Render(World::Scene& scene)
	{
		if (!UI::Open)
			Controls.Update(Eye, UI::DeltaTime());

		Render::ViewSetup setup;
		setup.Camera = Eye;
		setup.Settings.Smooth = Render::AntiAliasing::FXAA;
		setup.Width = static_cast<uint32_t>(Window::Size.x);
		setup.Height = static_cast<uint32_t>(Window::Size.y);
		setup.Time = static_cast<float>(UI::Time());
		setup.Delta = UI::DeltaTime();

		Painter.Render(scene, Targets, setup);
		Draw2D::DrawQuad(vec3(0.0f), Window::Size, Targets.Flat[Targets.OutputAt], vec4(1.0f));
	}

private:
	IzEngine::Render::SceneRenderer Painter{ *Renderer::Device() };
	IzEngine::Render::ViewTargets Targets;
	Camera Eye;
	CameraController Controls;
};
```

[Example.cpp](../src/Examples/Example.cpp) is a whole program around it, for both APIs.

| Field of `ViewSetup` | What it is |
| --- | --- |
| `Camera` | Place, direction, field of view, and how near and far it sees |
| `Width`, `Height` | Of the picture, which need not be those of the window |
| `Settings` | What is drawn: see [the list](automation.md#what-a-picture-can-be-told) |
| `Time`, `Delta` | For what moves by itself, such as water, and for what gets used to the light |
| `Selected`, `Lines` | Entities to outline, and lines to draw into the scene |
| `Finish` | Draws over the picture before it is shown |

`SceneRenderer::Pick` says which entities are seen in a part of the picture.

## Speed

- Entities that share a mesh and a material are drawn together, in 3D as in 2D.
- What is outside the view, or hidden behind something large, is not drawn.
- Sun shadows are kept from frame to frame and drawn again only when something in them has changed.
- Shaders are compiled on other threads. `SceneRenderer::Prepare(scene)` does it ahead, for a loading screen.
- `SceneRenderer::Stats` counts what was drawn, and `Device::Timers` has the time each pass took on the graphics card. The
  **Statistics** panel of the Editor shows both, and the script step `measure` writes them down.

## What DirectX 9 leaves out

The 3D renderer works on both. On DirectX 9 these are missing:

- Smoothing over several frames. It smooths the edges of the finished picture instead
- Shadows of point and spot lamps
- Lamps on glass and other see-through surfaces
- Reflection probes
- More than 96 lamps at once

## Shaders

There is one HLSL source for both APIs, in `resources/shaders`, and it is compiled into the engine.
`RHI::Shaders::SetOverride` names a folder to read them from instead, for working on them. Shaders of your own need no
change there: [Looks](looks.md) says where they go.
