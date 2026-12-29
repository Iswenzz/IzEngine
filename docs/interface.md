# Interface

Windows, controls and themes, drawn with ImGui. A game client's menu and the Editor's panels are made of the same parts.

- [Start](#start)
- [Windows](#windows)
- [Controls](#controls)
- [Notifications](#notifications)
- [Theme](#theme)
- [Translating](#translating)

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

## Controls

Everything of ImGui can be used in a window. `Controls` adds the parts that the Editor's panels are made of:

| Call | What it draws |
| --- | --- |
| `IconButton(icon, tip, lit)`, `TextButton(icon, label, tip, lit)` | Buttons, also ones that show a state |
| `Search(id, text, hint)` | A field to search in. `Matches(text, search)` tells whether something fits |
| `Section(id, label, icon)` | A heading that folds |
| `BeginProperties(id)`, `EndProperties()` | A table with names on the left and values on the right |
| `Row(property, object, defaults)` | The right editor for any [property](scenes.md#a-component-of-your-own), with a button to put it back |
| `Values(parameters, json)` | The same for values that are kept as JSON |
| `Vector(id, values, step)` | Three numbers with the colours of their axes |
| `Tip(text)`, `Quiet(text)` | A hint under the mouse, and a line that does not ask for attention |

A class that describes its fields can so be edited without a line for each of them:

```cpp
class Sway
{
public:
	float Amount = 1.0f;
	bool Enabled = true;

	static const std::vector<Property>& Describe()
	{
		static const std::vector<Property> list = {
			{ .Name = "Enabled", .Type = PropertyType::Bool, .Access = AccessMember<&Sway::Enabled> },
			{ .Name = "Amount", .Access = AccessMember<&Sway::Amount>, .Max = 4.0f, .Help = "How far it moves" },
		};
		return list;
	}

	void Menu()
	{
		static const Sway defaults;
		if (!Controls::BeginProperties("##sway"))
			return;

		for (const Property& property : Describe())
			Controls::Row(property, this, &defaults);
		Controls::EndProperties();
	}
};
```

## Notifications

```cpp
void Saved()
{
	Notifications::Push("Settings saved", NotificationLevel::Success);
	Notifications::Push("An update is ready", NotificationLevel::Info, 10.0f, 0.0f, [] { UI::OpenWindow("Updates"); });
}
```

They stack up in `Notifications::Corner` and go by themselves after the seconds given. A click runs the last argument.

One that is given as a whole can have buttons and a bar. With `Notifications::Stays` it is there until it is dismissed:

```cpp
void Download(float done)
{
	static uint64_t shown = 0;
	if (!shown)
		shown = Notifications::Push({ .Message = "Downloading the map",
			.Duration = Notifications::Stays,
			.Buttons = { { "Cancel", [] { Log::WriteLine("Never mind"); } } } });

	if (Notification* download = Notifications::Find(shown))
		download->Progress = done;
	if (done >= 1.0f)
		Notifications::Dismiss(std::exchange(shown, 0));
}
```

In the Editor, a job with `JobDesc::InFront` has such a notification by itself.

## Theme

`Theme` has two presets: `Overlay` is dark and see-through, `Program` solid and compact. `UIDesc::Overlay` picks one.
`Theme::Apply` takes another style, and `Theme::Icon` gives an icon by its [Font Awesome](https://fontawesome.com) name.

Sizes are written for a screen at 100 %: `Theme::Px(12.0f)` is as large on any other. Text is drawn with FreeType at the
resolution of the screen.

## Translating

`UI::Text("menu.save", "Save")` is the English text, unless the program has set `UI::Translator`, a function that is given the
key and the English and answers with its own.
