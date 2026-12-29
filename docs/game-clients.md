# Game clients

A client is a DLL inside a game. The engine draws with the device that the game already has and makes none of its own.
[IW3SR](https://github.com/Iswenzz/IW3SR), a client for Call of Duty 4, is built this way.

This works for DirectX 9 games, 32-bit and 64-bit. For DirectX 11 the engine only makes its own device so far.

- [Start](#start)
- [Hooks](#hooks)
- [Finding things in a game](#finding-things-in-a-game)
- [A HUD](#a-hud)
- [The game's own textures](#the-games-own-textures)
- [Network](#network)
- [One DLL and its plugins](#one-dll-and-its-plugins)
- [Files of older versions](#files-of-older-versions)
- [What else there is](#what-else-there-is)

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

## Finding things in a game

A pattern of bytes finds a function again after the game was updated. `?` stands for a byte that may differ.

```cpp
void Find()
{
	Signature speed("game.exe", "D9 05 ? ? ? ? D8 0D");
	if (!speed)
	{
		Log::WriteLine(Channel::Error, "This version of the game is not known");
		return;
	}
	// The address that the instruction names, two bytes after its start.
	const float now = Memory::Get<float>(speed.Offset(2).DeRef());
	Log::WriteLine("{}", now);

	Function<int(const char*)> print = 0x4FCBC0;
	print("Hello from the client");
}
```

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

## Network

With `BUILD_NETWORK`. A request does not make the game wait:

```cpp
void News()
{
	HTTPRequest request = HTTP::Get("https://example.com/news.json",
		[](const HTTPResponse& response)
		{
			if (response.Success)
				Log::WriteLine("{}", response.Body);
			else
				Log::WriteLine(Channel::Warning, "No news: {}", response.Error);
		});
	request.TimeoutSeconds = 5;
	request.Send();
}
```

`OnProgress` and `OnData` are for large files, `HTTP::Post` sends something, and `WebSocket` keeps a connection open with
`OnOpen`, `OnMessage`, `OnError` and `OnClose`.

## One DLL and its plugins

With the toolchain `x86-windows-client.cmake` or `x64-windows-client.cmake` the packages are inside your client's DLL.
Two things stay in files of their own: Chromium, for `BUILD_CEF`, and for `BUILD_CRASH` the program
`crashpad_handler.exe`, which writes the report from outside.

There must be one ImGui for the client and its plugins, because it keeps its windows in memory of its own. So the client
gives its functions to them. Name the client, and the target that its plugins link to:

```cmake
add_library(Client SHARED main.cpp)
target_link_libraries(Client PUBLIC IzEngine)

add_library(Client.API INTERFACE)
target_link_libraries(Client.API INTERFACE Client)
target_compile_definitions(Client.API INTERFACE API=IMPORT)
iz_share_imgui(Client Client.API)
```

## Files of older versions

An update usually copies the new files over the old ones, so a file that your client no longer has stays with the
players. Name such files before `add_subdirectory(engine)`:

```cmake
set(APPLICATION_RETIRED imgui.dll implot.dll libcurl.dll)
```

The client takes them out of its `Bin` folder when it starts, those names and nothing else. A file that is still in use
goes the next time. `iz_install_retired(<folder>)` does the same where you install, or your next release has them again.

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
| `MCP::Server` | | Tools for an AI: see [Automation](automation.md#in-a-program-of-your-own) |

The switches, and the packages behind them, are in [Modules](modules.md).
