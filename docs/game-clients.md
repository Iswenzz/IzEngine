# Game clients

A client is a DLL inside a game. The engine draws with the device that the game already has and makes none of its own.
[IW3SR](https://github.com/Iswenzz/IW3SR), a client for Call of Duty 4, is built this way.

This works for DirectX 9 games. For DirectX 11 the engine only makes its own device so far.

## Start

Give the engine the game's window and its device. From then on the 2D drawing, the HUD and ImGui are ready.

```cpp
void Attach(HWND window, IDirect3DDevice9* device)
{
	Window::Swap(window);
	Renderer::Initialize({ .Api = RHI::Api::DX9, .Native = device });
}
```

`Window` is the same class whether it opens a window or takes over a game's. In the game's own window procedure, ask it
with each message whether the engine keeps it:

```cpp
// What SetWindowLongPtr gave back when OnMessage took its place.
static WNDPROC GameProcedure = nullptr;

LRESULT CALLBACK OnMessage(HWND window, UINT message, WPARAM first, LPARAM second)
{
	if (message == WM_SIZE)
		Window::Size = vec2(LOWORD(second), HIWORD(second));
	if (Window::Intercept(window, message, first, second))
		return 0;
	return CallWindowProc(GameProcedure, window, message, first, second);
}
```

A program hears of every event by listening. `renderer.render` is the one to draw in.

```cpp
void Listen()
{
	Application::Listen(
		[](Event& event)
		{
			Draw();
			UI::Dispatch(event);
		});
}
```

## Hooks

`Hook` replaces a function of the game and keeps the original callable. `Update` sets the address and installs it.

```cpp
static HRESULT STDMETHODCALLTYPE OnEndScene(IDirect3DDevice9* device);
static HRESULT STDMETHODCALLTYPE OnReset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* parameters);

static Hook<HRESULT STDMETHODCALLTYPE(IDirect3DDevice9*)> EndScene(OnEndScene);
static Hook<HRESULT STDMETHODCALLTYPE(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*)> Reset(OnReset);

void HookDevice(IDirect3DDevice9* device)
{
	Reset.Update(VTABLE(device, 16));
	EndScene.Update(VTABLE(device, 42));
}

// The engine's frame goes over what the game has drawn. The game presents it.
static HRESULT STDMETHODCALLTYPE OnEndScene(IDirect3DDevice9* device)
{
	Renderer::Frame();
	return EndScene(device);
}

// DX9 refuses to reset while somebody still holds a texture of it.
static HRESULT STDMETHODCALLTYPE OnReset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* parameters)
{
	Renderer::BeforeReset();
	const HRESULT result = Reset(device, parameters);
	if (SUCCEEDED(result))
		Renderer::AfterReset();
	return result;
}
```

Other tools for the same job:

| Class | What it does |
| --- | --- |
| `Signature` | Finds an address by a pattern of bytes, or takes a fixed one |
| `Function` | Calls a function of the game by its address |
| `Memory` | Reads and writes memory, and places jumps, calls and no-operations |
| `Assembler` | Writes machine code at run time, for functions with unusual calling conventions |
| `PointerSwap` | Exchanges pointers of the game for some of your own, and puts them back |

## A HUD

Positions are in units, 480 to the height of the screen, counted from a point you choose. It scales to every screen.

```cpp
static void Draw()
{
	static Text speed("0", FONT_SPACERANGER, 0, -60, 1.4f, vec4(1.0f));
	speed.SetAnchor(Anchors::Bottom);

	speed.Value = "320";
	speed.Render();
}
```

`Menu` draws the settings of an element with ImGui, and `UI::HUDMenu` those of the whole HUD: its scale, its margins and
the switch to drag elements around. Elements save themselves: list them in your own class's `SERIALIZE` line.
[Rendering](rendering.md#layout) shows groups, sizes and how to write another kind.

## The game's own textures

A texture of the engine gives out its DirectX pointer, for ImGui or for a material of the game.

```cpp
void Logo()
{
	const Ref<RHI::Texture> logo = Textures::Load("Textures/logo.png");
	if (logo)
		ImGui::Image(reinterpret_cast<ImTextureID>(logo->Native()), ImVec2(128, 128));
}
```

If the device was lost for good and made anew, `IsAlive` is false and the picture has to be loaded again. A reset
alone does not do that.

## What else there is

| Part | Switch | What it does |
| --- | --- | --- |
| `Input`, `Bind` | | Keys and mouse, and key settings that can be saved |
| `VFS` | | Files from folders and zip archives under one tree |
| `Environment` | | The program's folders, and settings as JSON |
| `HTTP`, `WebSocket` | `BUILD_NETWORK` | Requests with progress, and connections that stay open |
| `Crash` | `BUILD_CRASH` | Reports with a window that asks before sending |
| `Browser` | `BUILD_CEF` | Web pages drawn into a texture |
| `OpenXR` | `BUILD_OPENXR` | The game in a headset |
| `PluginManager` | | DLLs that are loaded into the client: see [Plugins](plugins.md#in-your-own-program) |
