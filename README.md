# Lampe

A GUI toolkit in C++20: one window, the frame loop, and Dear ImGui with ImPlot, the node editor and a file dialog,
for macOS and Linux. An app gives Lampe a few callbacks and draws with ImGui directly. Lampe knows no app domain and
no ECS.

Alpha (0.x): an app pins a commit; the API settles once two apps use it. Lampe started as a copy of Stacato's GUI
core (see `NOTICE.md`).

## Use

```cpp
#include <Lampe/App.hpp>
#include <imgui.h>

int main(){
    Lampe::WindowSettings window;
    window.title = "My Tool";
    Lampe::App app;
    app.onFrame = []{
        ImGui::Begin("Hello");
        if(ImGui::Button("Quit")) Lampe::quit();
        ImGui::End();
    };
    return Lampe::run(window, app);   // 1: no display, 2: the window or OpenGL failed
}
```

In CMake: `add_subdirectory(path/to/Lampe)` and `target_link_libraries(my_tool PRIVATE Lampe::lampe)`.

`run()` blocks on the main thread. In order: GLFW, the file dialog and the `C` numeric locale, the window and
OpenGL, ImGui and ImPlot (docking on, the dark style scaled), `onStart`, a launch file to `onOpenFile` (macOS), the
frames (`onFrame` each), `onStop`, then everything is destroyed. `onCloseRequest` returning false keeps the window
open; the app calls `quit()` later. Lampe never changes the working directory and ships no font or asset file.

Lampe's messages go to the function given to `Lampe::setLogFunction` (`<Lampe/Log.hpp>`); with none, warnings and
errors go to stderr.

## Build and test

```bash
git submodule update --init
cmake -S . -B Build -G Ninja -DCMAKE_BUILD_TYPE=Debug
ninja -C Build
cd Build && ctest --output-on-failure
```

Linux needs the GTK 3 development package for the file dialog (`libgtk-3-dev`) and the X11 or Wayland packages
GLFW asks for.

| ctest entry | Checks |
|---|---|
| `lampe_build` | `lampe` and `lampe_demo` build; no include path names Stacato or Brezel; no Lampe file includes them or `pch.h` |
| `lampe_smoke` | `lampe_demo --frames 120 --background` opens, draws 120 frames and exits 0; skipped without a display |

`lampe_demo` alone opens the demo window (`--frames N` quits after N frames, `--background` does not take the
focus).

## Not tested yet

What the builds so far have not run. Each line names the build that left it open; a line goes once it has been run
(or moves into a ctest entry).

- Linux, x86 and arm (the GL ES 3.0 shaders, the GTK file dialog and the locale reset after it). Shell build.
- The no-display path: `run()` returning 1 and `lampe_smoke` reported as skipped (exit 77). Shell build.
- The macOS open-file path: a launch file reaching `onOpenFile` once, and a file opened while the app runs. Shell
  build.
- Several monitors: `WindowSettings::monitor`, the half placements on a second monitor, fullscreen on the window's
  own monitor and back. Shell build.
- A live resize (the frame drawn from the resize callback), the fullscreen switch, the trackpad deltas and
  `saveLayout`/`loadLayout`: the demo has controls for them, no test runs them. Shell build.

Known and left as is: the GLFW fork copies an opened file's path with `strcpy` into a 512-byte buffer without a
length check (`deps/glfw/src/cocoa_init.m:461`).

## Targets

`lampe` (alias `Lampe::lampe`) links `imgui` (with its GLFW and OpenGL 3 backends), `implot`, `glfw` and `glad`
publicly, `nfd` and `stb` privately. `imgui_node_editor` is built for an app that links it. The libraries are
submodules under `deps/` (glad is checked in), each pinned at one commit. `LAMPE_IMGUI_USER_CONFIG` names an app's
ImGui configuration file, set on the `imgui` target so that ImPlot and the node editor see it too.

## Licence

MIT (`LICENSE`); the origin of the files and the third-party licences are in `NOTICE.md`.
