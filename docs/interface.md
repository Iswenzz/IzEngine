# Interface

Windows, controls and themes, drawn with ImGui. A game client's menu and the Editor's panels are made of the same parts.

## Start

`Renderer::Initialize` takes a `UIDesc` beside the device. As it is, the interface lies over a game: F10 opens and closes
it. A program that is all interface turns that off:

```cpp
void Start()
{
	Window::Initialize({ .Title = "My tool" });
	Renderer::Initialize({ .VSync = true }, { .Overlay = false, .Docking = true, .Persist = false });
}
```

| Setting | Default | What it does |
| --- | --- | --- |
| `Overlay` | on | A key opens the interface, over whatever is drawn. Off, it is always open |
| `Docking` | off | Windows dock into each other and can be dragged out of the main one |
| `Persist` | on | Windows, theme and HUD are kept in `ui.json` |

## Windows

A window is a `Frame`. `UI::Add` gives it back its place of the last time and draws it as long as it is open:

```cpp
class Speedometer : public Frame
{
public:
	float Speed = 0.0f;

	Speedometer() : Frame("Speedometer")
	{
		Icon = "gauge";
		Side = DockSide::Right;
		SetRect(20, 20, 200, 80);
	}

	void OnRender() override
	{
		if (Begin())
			ImGui::Text("%.0f km/h", Speed);
		End();
	}
};

void AddWindows()
{
	UI::Add<Speedometer>();
	UI::OpenWindow("Speedometer");
}
```

`Side` is where it docks. Without docking, or with `DockSide::None`, its [placement](rendering.md) counts instead, so one
class works over a game and in an editor. `Docking::Space` draws the area to dock in, `Docking::Reset` puts every window
back to its side.

The arrows beside a group's close button put it away in a strip at the edge. A click on a name there slides the window out
over the others until something else is clicked, and its pin docks it again. `Docking::Collapse` and `Docking::Expand` do
the same, and `Docking::Save` keeps it with the layout.

A plugin adds its windows with `context.Add`, and they leave with it. In the Editor it derives them from `Panel`, a `Frame`
that is handed the Editor: see [Plugins](plugins.md).

`Docking::Footer` draws into the strip at the bottom, which then always stays and lies below the panels of every side. The
Editor shows its status there, beside the names of the panels that are put away.

## Theme

`Theme` has two presets: `Overlay` is dark and see-through, `Program` solid and compact. `UIDesc::Overlay` picks one.
`Theme::Apply` takes another style, and `Theme::Icon` gives an icon by its Font Awesome name.
