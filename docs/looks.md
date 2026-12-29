# Looks

How a picture looks is not built into the engine. The passes of a frame, how light falls, what a material shows, how
light becomes colour and what is done to the picture at the end are all parts with a name, and a game can swap any of
them. The engine's own look is made of the same parts.

![The same scene as it comes, as a cartoon and as an old console](images/looks.png)

- [A shader](#a-shader)
- [Where shaders are read from](#where-shaders-are-read-from)
- [A pass](#a-pass)
- [A pipeline](#a-pipeline)
- [Speed](#speed)

| To change | Write | Pick it in |
| --- | --- | --- |
| What a material shows, its shape or its holes | A **surface** shader | A material's `Shader`, or the scene's `Surface` for all others |
| How light falls | A **lighting** shader | The scene's `Lighting`, or a material's `Lighting` for it alone |
| How light becomes a colour of the screen | A **tone** shader | The scene's `Tone` |
| The finished picture | An **effect** | The scene's `Effects`, in the order they run |
| The steps of a frame | A **pass**, or a whole **pipeline** | The scene's `Pipeline` |

The scene's settings are those of its `Environment`, under Look. Where it names nothing, the pipeline's own choice counts,
and then the engine's. To try one, open **World Settings**, unfold **Look** and pick a `Pipeline`.

[Looks](../src/Plugins/Looks) is a plugin with the two looks above, `Toon` and `Retro`, in about 200 lines. It is made to
be copied.

## A shader

It is one file. The functions in it say what it is, the comment at its top is its help, and each `uniform` is a value
that the Editor shows and that can differ from scene to scene.

```hlsl
// Light in two flat steps.
uniform float Edge = 0.3; // 0..1 Where the light stops
uniform color Tint = float3(1.0, 0.95, 0.85); // What it is tinted with

float3 Direct(Surface surface, float3 V, Light light)
{
	float lit = step(Edge, dot(surface.Normal, light.Direction) * light.Shadow);
	float3 paint = surface.Albedo + surface.Metal * surface.MetalPart;
	return paint * Tint * light.Color * lit * light.Power;
}
```

A value is a `float`, `float2`, `float3`, `float4`, `color`, `color4`, `int`, `bool` or `texture`. `0..1` at the start of
its comment is its range.

| Kind | Functions, one or more of them |
| --- | --- |
| Surface | `Material Read(Varyings input)`<br>`bool Cut(Varyings input)`<br>`void Move(inout float3 world, inout float3 normal, VertexInput input, float time)`<br>`void Vertex(inout Varyings output, VertexInput input)` |
| Lighting | `float3 Direct(Surface surface, float3 V, Light light)`<br>`float3 Ambient(Surface surface, float3 V)`<br>`float Reach(Surface surface, float3 L)`<br>`float3 Finish(Surface surface, float3 V, float3 color)` |
| Tone | `float3 Curve(float3 color)` |
| Effect | `float3 Apply(float3 color, float2 uv)`<br>`float3 Draw(float2 uv)` |

- `Read` may begin with `Standard(input)`, which is the material as the engine would have made it, and change that.
- `Cut` is true where there is a hole. Shadows have the hole too.
- `Move` changes the shape. Shadows follow, and if it uses the time they are drawn anew each frame.
- `Vertex` changes what goes from the corners to the pixels. `Custom` is there to pass something of your own.
- `Reach` says how much of a light gets to a surface. Where it is 0, the light is left out
  and no shadow is looked up.
- A lighting shader without one of its functions uses the engine's for it.
- `Apply` changes one pixel and costs next to nothing, since all of them run in the pass of the tone curve. `Draw` may read
  others with `PictureAt(uv)`, and takes a pass of its own. Both have `DepthAt(uv)`, in metres, and `NormalAt(uv)`.

[Surface.hlsl](../resources/shaders/Surface.hlsl) has `Material` and `Varyings`,
[Lighting.hlsli](../resources/shaders/Lighting.hlsli) has `Surface` and `Light`, and
[Common.hlsli](../resources/shaders/Common.hlsli) all that is the same for a frame. The engine's own shaders are
beside them and are good to start from: `Physical`, `Filmic`, `Neutral`, `Linear`, and `Grid`, the floor of a new scene.

A shader has to work on both APIs, and DirectX 9 has less room. A surface shader gets three textures and a lighting shader
one. All the lighting shaders of a scene share 56 registers: a vector takes one, and four single numbers share one.

## Where shaders are read from

- `shaders.zip` beside the DLL of a plugin. `iz_plugin` in its `CMakeLists.txt` packs the `Shaders` folder of its sources
  into it.
- The `Shaders` folder beside an open scene, or in the project while the scene has no file.
- Any other: `Assets::ShaderParts::Load("Mine", folder)`, or `Add` with the text itself.

Each can be a folder or a zip file of its name in lowercase, so that `shaders.zip` does for `Shaders`. With both, a file
in the folder goes before the one in the zip file. A packaged game has the shaders of its scene in a `shaders.zip`.

The Editor looks once a second whether one of them changed, and shows it at once. Elsewhere call
`Assets::ShaderParts::Refresh()`. A shader with a fault is left out, the rest of the scene is still drawn, and the log
says what is wrong, with the line in your file.

An AI has `list_looks` for this: all pipelines and shaders with their values, and with `check` what the compiler has
against each. It writes a file into the `Shaders` folder and sets it in the scene or in a material.

## A pass

A pass says which pictures it reads and which it writes. One whose pictures nobody reads is not drawn, and neither is one
that reads what nobody has written.

```cpp
#include "Engine/Plugins/Plugin.hpp"
#include "Engine/Renderer/3D/Frame.hpp"

using namespace IzEngine;

// Draws Scan.hlsl over the finished picture.
class ScanPass : public Render::Pass
{
public:
	ScanPass()
	{
		Reads = { "Output", "Depth" };
		Writes = { "Output" };
	}

	void Draw(Render::Frame& frame) override
	{
		frame.SetTarget(frame.Colors());
		frame.Device.SetTexture(0, frame.Get("Depth"), Render::Frame::Exact);
		frame.DrawScreen(frame.Screen("Scan.hlsl"), Render::Frame::ScreenState(RHI::BlendMode::Alpha));
	}

	// Compiled ahead, so that the first frame does not wait for it.
	void Programs(Render::Frame&, std::vector<RHI::ProgramDesc>& programs) override
	{
		programs.push_back(Render::Frame::ScreenDesc("Scan.hlsl"));
	}
};

void AddScan(PluginContext& context)
{
	context.Add(Render::PassAddition{ .Name = "Scan",
		.Place = Render::PassPlace::After,
		.Of = "Effects",
		.Make = [] { return CreateScope<ScanPass>(); } });
}
```

`Scan.hlsl` is a whole program and lies in the same `Shaders` folder. Names that `Common.hlsli` has, such as `Far` and `Time`,
are taken.

```hlsl
#include "Common.hlsli"

#ifdef PIXEL_STAGE
TEXTURE2D(DepthMap, 0);

float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	bool dark = LinearDepth(SAMPLE_LEVEL(DepthMap, input.UV, 0).r) < 1000.0 && frac(input.UV.y * 60.0) > 0.5;
	return float4(0.0, 0.0, 0.0, dark ? 0.4 : 0.0);
}
#endif
```

`Place` can also be `Before`, or `Instead` to take the place of a pass.

The pictures of the engine are `Color`, `Normal`, `Surface`, `Light`, `Velocity`, `Depth`, `Scene` for the light of the
frame and `Output` for its colours. A pass adds one of its own with `frame.Keep` and `frame.Give`. A name with a `?` after
it is one it can do without.

[`Frame`](../src/Engine/Renderer/3D/Frame.hpp) has what every renderer needs, so a pass does not start from nothing: what
is in view, drawing it, the shadows of the sun and of lamps, the lamps sorted by where they shine, the sky, textures and
targets.

## A pipeline

It is a list of passes and the shaders that go with it.

```cpp
void AddFlat(PluginContext& context)
{
	context.Add(Render::Pipeline{ .Name = "Flat",
		.Help = "Two steps of light and nothing that glows",
		.Build =
			[](Render::PassList& list)
		{
			Render::Pipelines::Find("Default")->Build(list);
			list.Remove("Bloom");
			list.Remove("Occlusion");
		},
		.Lighting = { "TwoSteps", { { "Edge", 0.4f } } } });
}
```

| Pipeline | |
| --- | --- |
| `Default` | Writes down what each pixel is made of, then lights it once. Best with many lamps |
| `Forward` | Lights each mesh as it is drawn. Less memory, but no decals and no ambient occlusion |

A pipeline can start from an empty list as well, and have not one pass of the engine in it.

These are the names of the engine's passes, in their order, for `Of` and `Remove`:

| Pipeline | Passes |
| --- | --- |
| `Default` | `Sun shadows`, `Lamp shadows`, `Sort lights`, `Surfaces`, `Keep depth`, `Decals`, `Occlusion`, `Lighting`, `Sky`, `Water`, `Transparent`, `Collision`, `Smoothing`, `Exposure`, `Bloom`, `Tone`, `Effects`, `Edges`, `Overlays` |
| `Forward` | `Sun shadows`, `Lamp shadows`, `Sort lights`, `Lit surfaces`, `Keep depth`, `Sky`, `Water`, `Transparent`, `Collision`, `Exposure`, `Bloom`, `Tone`, `Effects`, `Edges`, `Overlays` |

## Speed

- What is not picked is not compiled into a shader, so it costs nothing.
- Each combination in use is a program of its own. `SceneRenderer::Prepare(scene)` compiles those of a scene on other
  threads. With `true` it waits for them, which is right for a loading screen.
- Materials with the same shader and the same pictures are still drawn together.

A program that unloads plugins has to call `SceneRenderer::Forget()` before one leaves, in `PluginOptions::Leaving`. The
Editor does.
