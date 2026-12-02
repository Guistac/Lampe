# Lampe

A GUI toolkit in C++20: one window, the frame loop, and Dear ImGui with ImPlot, the node editor and a file dialog,
for macOS and Linux, plus a few widgets drawn on ImGui, fonts and textures. An app gives Lampe a few callbacks and
draws with ImGui directly. Lampe knows no app domain and no ECS.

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

Fonts and images come from the app (`<Lampe/Font.hpp>`, `<Lampe/Texture.hpp>`): `loadFont(path, size)` in `onStart`
only, the size scaled by `scale()`; with no font loaded, ImGui's own font at 13 times the scale. `loadTexture(path,
texture)` from `onStart` on, `freeTexture` by `onStop`, `texture.imguiId()` for `ImGui::Image`.

The other headers, each in `namespace Lampe`:

| Header | What |
|---|---|
| `CustomWidgets.hpp` | pictogram buttons (play, pause, stop, arrows, cross), `ToggleSwitch`, `verticalProgressBar`, text with a background, scrolling text, vertical separators, `startFrame`/`endFrame`, aligned text, `ImGuiCanvas` (pan and zoom, grid, rulers, shapes, a drag handle) |
| `Colors.hpp` | sixteen named `ImVec4` colours |
| `HelpMarker.hpp` | a grey "(?)" with a tooltip |
| `ProblemLine.hpp` | a list of problems as one red line, cut to its width, the list in a tooltip |
| `ReorderableList.hpp` | a list whose items are reordered by dragging |
| `KeyboardShortcut.hpp` | a key with exact modifiers (Ctrl, Cmd on macOS) |
| `FileDialog.hpp` | the system's open, open-several, save and folder dialogs (blocking) |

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
| `lampe_smoke` | `lampe_demo --frames 120 --background` opens, loads its font and test texture, draws 120 frames of its pages (the widget page included) and exits 0; exit 3 when anything logged an error; skipped without a display |
| `lampe_unit` | ImGui without a window: `KeyboardShortcut`'s modifiers (and Cmd on macOS), `ProblemLine`'s split and cut line, `FileDialog`'s bounded paths, `loadFont` and `loadTexture` refusing outside their time, and five fixes of the copied widgets read from the draw list and the items |

`lampe_demo` alone opens the demo window: the App page, the widget page ("Lampe Widgets"), ImGui's and ImPlot's
demos. `--frames N` quits after N frames, `--background` does not take the focus, `--font PATH` and `--image PATH`
replace the demo's font (Roboto, from ImGui's submodule, `deps/imgui/misc/fonts`) and its test image (a checkerboard
PNG the demo writes into the system's temporary folder at start). Lampe itself ships no font or image.

## Not tested yet

What the builds so far have not run. Each line names the build that left it open; a line goes once it has been run
(or moves into a ctest entry).

- Linux, x86 and arm (the GL ES 3.0 shaders, the GTK file dialog and the locale reset after it). Shell build. The
  widgets, fonts and textures on Linux. Widgets build.
- The no-display path: `run()` returning 1 and `lampe_smoke` reported as skipped (exit 77). Shell build.
- The macOS open-file path: a launch file reaching `onOpenFile` once, and a file opened while the app runs. Shell
  build.
- Several monitors: `WindowSettings::monitor`, the half placements on a second monitor, fullscreen on the window's
  own monitor and back. Shell build.
- A live resize (the frame drawn from the resize callback), the fullscreen switch, the trackpad deltas and
  `saveLayout`/`loadLayout`: the demo has controls for them, no test runs them. Shell build.
- The file dialogs: they need a person; the widget page has a button for each. Widgets build.
- Every mouse interaction on the widget page (pressing the buttons, dragging in `ReorderableList`, panning, zooming
  and the drag handle on `ImGuiCanvas`, dragging `verticalSeparator`, the `ToggleSwitch` animation, the tooltips):
  `lampe_smoke` draws them, nothing drives them. Widgets build.
- The look of the widget page: seen once by the builder on macOS (2026-12-02); `lampe_capture` (the capture build)
  checks its layout. Widgets build.
- `loadFont` in `onStart` with a missing file, and `loadTexture` with a file stb_image cannot read: the code paths
  exist, no test reaches them. Widgets build.

Known and left as is:

- The GLFW fork copies an opened file's path with `strcpy` into a 512-byte buffer without a length check
  (`deps/glfw/src/cocoa_init.m:461`).
- macOS: a command-line argument that does not start with `-` reaches `onOpenFile` as a launch file
  (`lampe_demo --frames 120` shows "Opened file: 120"): Cocoa reads the arguments as files to open. Seen in the
  widgets build; it comes from the shell.
- `textAligned` and `textAlignedBackground` default their lower bound to `FLT_MIN` (the smallest positive float,
  not the lowest), so a text at a negative screen position (a monitor left of or above the main one) is pushed to 0.
  Copied from Stacato.
- `FileDialog::FilePath` points `file` and `extension` into its own buffer: a copy points into the original. A dot
  in a folder name counts as the extension when the file has none. Copied from Stacato.
- `ReorderableList` and `startFrame`/`endFrame` keep one global state each: one at a time, never nested.
  `ToggleSwitch`'s constructor reads ImGui's time, so it is made once ImGui exists (in `onStart` or a frame).

## Targets

`lampe` (alias `Lampe::lampe`) links `imgui` (with its GLFW and OpenGL 3 backends), `implot`, `glfw` and `glad`
publicly, `nfd` and `stb` privately. `imgui_node_editor` is built for an app that links it. The libraries are
submodules under `deps/` (glad is checked in), each pinned at one commit. `LAMPE_IMGUI_USER_CONFIG` names an app's
ImGui configuration file, set on the `imgui` target so that ImPlot and the node editor see it too.

## Licence

MIT (`LICENSE`); the origin of the files and the third-party licences are in `NOTICE.md`.
