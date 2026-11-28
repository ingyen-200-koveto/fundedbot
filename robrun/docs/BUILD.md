# Building and running

Three binaries come out of the same sources.

| Binary | What it is |
|---|---|
| `robrun_ext.exe` | External build. Its own transparent topmost window, read-only process handle by default, nothing injected. |
| `robrun_int.dll` | Internal build. The menu is drawn inside RobRun's own swapchain; memory access is `memcpy` after a `VirtualQuery` check, so no process handle is opened at all. |
| `robrun_inject.exe` | `LoadLibrary` loader for the DLL. |

## Windows, Visual Studio

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Output lands in `build\Release\`. Dear ImGui v1.90.4 is fetched by CMake at
configure time, so the first configure needs network access.

## Linux, cross-compile with mingw-w64

```
sudo apt-get install -y mingw-w64
./build_mingw.sh
```

Output lands in `build-mingw/`. The script clones Dear ImGui v1.90.4 into
`third_party/` unless you pass an existing checkout as the first argument.
Everything is linked static, so the binaries have no runtime dependency
beyond what ships with Windows.

Both toolchains build the same 16 translation units plus ImGui; the only
difference is which linker produces the PE.

## Running the external build

```
robrun_ext.exe
```

Starts with the menu open. `INSERT` toggles it, `END` unloads. The console
window carries the attach line and one line per gated feature. Put
`settings.json` and `offsets.json` next to the exe.

## Running the internal build

```
robrun_inject.exe RobRun.exe robrun_int.dll
```

Both arguments are optional and default to exactly that. The DLL reads
`settings.json` and `offsets.json` from its own directory, not the game's
working directory, and appends to `robrun_int.log` beside itself. `INSERT`
toggles the menu, `END` unloads: that restores the two patched vtable slots
and the window procedure, waits for every hook body to return, then unmaps.

While the menu is open the window procedure swallows mouse and keyboard
messages so clicks land on the menu instead of the game. Closing it hands
input straight back.

## Which one to use

The internal build needs no offsets at all to put the menu on screen: the
hook goes on two fixed COM vtable slots, which are fixed by the interface
definition rather than by the game build. Use it while resolving offsets --
the CONFIG tab works from the first frame and the capability list tells you
what is still missing.

The external build touches nothing inside the process. Use it if the build
turns out to walk its own module list or check its own vtables.

## What has not been verified

Both binaries link clean and are PE32+ x64. Neither has been run against
RobRun: no Windows machine and no copy of the game was available here. The
first run is the real test, and `docs/RESOLVE.md` is the order to work in.
