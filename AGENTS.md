# For an AI that works on this code

IzEngine is a modular C++23 engine for game clients, tools, an Editor and games. [docs/structure.md](docs/structure.md)
says where things are and what may know what.

## Before you write

- Every capability has one home in the engine. Look for it first: a second window, dialog, theme or plugin system is wrong.
- Everything optional is a kind in the `Registry`, and the engine's own parts are made the way a plugin would make them.
- Every part can be switched off in CMake. A client for a game must not get packages it does not use.
- Only `Platform/` and `Backend/` call the system, a graphics API or a library. The rest works everywhere.
- The engine never names a plugin.

## Style

- `.clang-format` decides the layout: tabs, 120 columns, braces on their own line. Blank lines between the steps of a
  function.
- Classes have static functions rather than free ones in a namespace. Functions of one file are `static` there.
- Structs with plain data stand above the class that uses them, never inside it.
- Definitions go into the `.cpp`. Only templates stay in headers.
- Few comments, one or two lines, and only for what the code cannot say: a limit from outside, or why it is not done
  another way. For a function above its definition in the `.cpp`, for a field behind it on the same line.
- Files are split by subject. Tests are in `__test__` beside what they test, and their names are sentences.
- No console windows. A program has a plain `main`.

## Trying it

```powershell
cmake --preset x64-windows-editor -B build
cmake --build build --config Release
ctest --test-dir build -C Release
cmake --install build --config Release
```

The Editor is `build/bin/Release/IzEngine.exe`. With `--batch` it runs a script without a window, and with `--mcp` it gives
you tools: open a scene, change it, take pictures, build a game's code, press Play, walk and see what is there. See
[docs/automation.md](docs/automation.md).

- A change of the renderer needs `Render.Pictures`, on DX9 and DX11.
- A new component or call for games goes into [tests/features](tests/features/Checks.cpp), or its test fails.
- Never loosen a test to pass it.
- A change that somebody can notice needs its page in [docs](docs/README.md). Every code sample there has to compile.

## Commits

Only when asked. One for each topic, titled `Area: Sentence`, with a few `- ` lines below. Never undo with
`git checkout` or `git restore`.
