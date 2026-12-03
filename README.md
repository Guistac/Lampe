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
OpenGL, ImGui and ImPlot (docking on, the dark style scaled), a launch file to `onOpenFile` (macOS, once), `onStart`,
then the frames: each pass resets the trackpad deltas, polls the events, draws the frame (`onFrame`), calls
`onAfterFrame` and tests for quit, so `onAfterFrame` also follows the last frame; then `onStop`, the textures Lampe
made that the app did not free, and everything else is destroyed. Files opened while the app runs reach `onOpenFile` from the first pass on, never during `onStart`. A
frame drawn during a live resize (macOS blocks the loop meanwhile) calls `onFrame` only. `onCloseRequest` returning
false keeps the window open; the app calls `quit()` later. Lampe never changes the working directory and ships no font or asset file.

Lampe's messages go to the function given to `Lampe::setLogFunction` (`<Lampe/Log.hpp>`); with none, warnings and
errors go to stderr.

Fonts and images come from the app (`<Lampe/Font.hpp>`, `<Lampe/Texture.hpp>`): `loadFont(path, size)` in `onStart`
only, the size scaled by `scale()`; with no font loaded, ImGui's own font at 13 times the scale. `loadTexture(path,
texture)` from `onStart` on reads an image file. `updateTexture(texture, pixels, width, height, stride, layout)`, from
`onStart` to `onStop`, as often as every frame, makes a texture from pixels in memory (`PixelLayout::Gray8`, `RGB24`
or `RGBA32`, any width, any stride that holds a row), updates it in place while its size and layout stay, and gives it
new storage under the same id when they change; grey is drawn grey. `texture.imguiId()` for `ImGui::Image`.
`freeTexture` deletes a texture; Lampe frees the textures it made and the app did not, after `onStop`, so a texture
need not be freed. After `run()` returns, a `Texture` value names nothing.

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
| `Capture.hpp` | the GUI capture (below): `nameItem` for custom-drawn things, `setInputGuard` to allow scripted input |

## GUI capture

For development, every Lampe app can write a PNG of its window and a text dump of its layout (windows, items,
drawn text, six automatic layout checks) on request, without a screen capture: it reads its own framebuffer. Off
unless `LAMPE_GUI_CAPTURE_DIR` names a directory; `tools/gui_capture.sh` sends a request and prints the reply.
`LAMPE_GUI_BACKGROUND=1` keeps the window behind the active application. Scripted mouse and key input needs
`LAMPE_GUI_INPUT=1` and a guard set by the app (`Lampe::Capture::setInputGuard`); without a guard, input is refused.

```bash
LAMPE_GUI_CAPTURE_DIR=/tmp/lampe-gui LAMPE_GUI_INPUT=1 LAMPE_GUI_BACKGROUND=1 Build/lampe_demo &
LAMPE_GUI_CAPTURE_DIR=/tmp/lampe-gui tools/gui_capture.sh -f "Lampe Widgets"
LAMPE_GUI_CAPTURE_DIR=/tmp/lampe-gui tools/gui_capture.sh -f -s tools/gui_capture_example.script "Lampe Widgets"
kill <the pid the reply names>
```

The protocol, the dump, the checks and the steps: `docs/GUI_CAPTURE.md`. ImGui is built with
`IMGUI_ENABLE_TEST_ENGINE` (PUBLIC on the `imgui` target); Lampe defines ImGui's four test engine hooks, so an app
must not define them.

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
| `lampe_smoke` | `lampe_demo --frames 120 --background` opens, loads its font and test texture, draws 120 frames of its pages (the widget page included, with its three textures from memory updated every frame, one of them changing size and one changing layout at frame 60, one left for `run()` to free) and exits 0; exit 3 when anything logged an error; skipped without a display |
| `lampe_capture` | `lampe_demo` without a frame limit, with the capture on and the window in the background, in a fresh temporary folder (no `imgui.ini`): one capture request for the widget page, focused first, answered within 20 s; the demo stopped by its pid; the PNG and the dump exist and the dump's checks are all 0 on that page (ImGui's and ImPlot's demos are not checked); skipped without a display |
| `lampe_unit` | ImGui without a window: `KeyboardShortcut`'s modifiers (and Cmd on macOS), `ProblemLine`'s split and cut line, `FileDialog`'s bounded paths, `loadFont` and `loadTexture` refusing outside their time, `updateTexture`'s refusals (a null pointer, sizes of zero or less, a stride too small for a row, an unknown layout, beyond 2^31 bytes, no OpenGL context) each with its log line, `freeTexture` outside `run()`, `bytesPerPixel`, the unpack plan for a stride (`Detail::planUnpack`, exact alignments and row lengths, and a sweep that each plan steps exactly the stride), and six fixes of the copied widgets read from the draw list and the items (the sixth, `scrollingText`'s ID, from the capture build) |

`lampe_demo` alone opens the demo window: the App page, the widget page ("Lampe Widgets"), ImGui's and ImPlot's
demos. `--frames N` quits after N frames, `--background` does not take the focus, `--font PATH` and `--image PATH`
replace the demo's font (Roboto, from ImGui's submodule, `deps/imgui/misc/fonts`) and its test image (a checkerboard
PNG the demo writes into the system's temporary folder at start); an argument without a leading `-` is accepted as a
file to open (macOS). The widget page also makes three textures from memory every frame with `updateTexture`: 333
grey pixels a row, 101 RGB pixels in a 305-byte stride, 63 RGBA pixels in a 280-byte stride, red, green and blue in
order, a white bar moving through each; every 60 frames the grey one changes its height and the RGBA one turns grey
and back. The demo frees two of them in `onStop` and leaves the third to `run()`. The demo logs each `onOpenFile` call, before or after `onStart`, and at the end its frames
against its `onAfterFrame` calls. Lampe itself ships no font or image. The demo's
input guard always allows scripted input (nothing is behind its buttons; input still needs `LAMPE_GUI_INPUT=1`).

## Not tested yet

What the builds so far have not run. Each line names the build that left it open; a line goes once it has been run
(or moves into a ctest entry).

- Linux on arm (the GL ES 3.0 shaders), and on any Linux the GTK file dialog and the locale reset after it. Shell
  build. On x86 Lampe alone was built and its four tests run once (2026-12-02, Debian 13, clang 19, GNOME through
  Xwayland: 62 of 62, ctest 4 of 4), after `Texture.hpp` got its `<cstdint>`; until then Lampe alone did not compile
  on Linux. In Docker (Ubuntu 24.04, clang, xvfb, Mesa 25.2.8) on arm64 in Debug and Release and on x86 in Debug,
  Lampe alone built with no warning and its four tests passed (2026-12-03, texture-pixels build); on arm64 that ran
  the `#version 300 es` shaders, but in Mesa's desktop OpenGL 4.5 context, not in an OpenGL ES 3.0 one.
- The no-display path: `run()` returning 1 and `lampe_smoke` reported as skipped (exit 77). Shell build. The same
  for `lampe_capture`. Capture build.
- Several monitors: `WindowSettings::monitor`, the half placements on a second monitor, fullscreen on the window's
  own monitor and back. Shell build.
- A live resize (the frame drawn from the resize callback), the fullscreen switch, the trackpad deltas and
  `saveLayout`/`loadLayout`: the demo has controls for them, no test runs them. Shell build.
- `onAfterFrame` after a quit from `onCloseRequest` (the close button). Run-order build.
- The file dialogs: they need a person; the widget page has a button for each. Widgets build.
- Most mouse interactions on the widget page (dragging in `ReorderableList`, panning, zooming and the drag handle on
  `ImGuiCanvas`, dragging `verticalSeparator`, the `ToggleSwitch` animation, the tooltips): `lampe_smoke` draws them,
  nothing drives them. `tools/gui_capture_example.script` drives a pictogram button, the toggle switch, the text
  field and the mouse wheel, run by hand once (capture build, 2026-12-02, `result=pass`); it is not a ctest entry.
  Widgets build.
- The look of the widget page below its first screen (the page scrolls; `lampe_capture` checks the first screen
  only, the part shown without scrolling). Seen once by the builder on macOS, scrolled by the example script
  (2026-12-02). Capture build.
- The capture on Linux on arm (`glReadPixels` from GL ES 3.0). Capture build. On x86 `lampe_capture` passed
  (2026-12-02), so the GNU linker finds the four hooks in `liblampe.a`.
- The guard refusing input (`input refused by the application's guard`, at the request and in the middle of a
  script): the demo's guard always allows it. The refusal without `LAMPE_GUI_INPUT=1` was run by hand. Capture build.
- A capture of a window dragged out into its own platform window, `pixels=native`, `outline` and `nameItem`: the
  code is Stacato's, run there, not in Lampe. Capture build.
- `loadFont` in `onStart` with a missing file, and `loadTexture` with a file stb_image cannot read: the code paths
  exist, no test reaches them. Widgets build.

- `updateTexture` in a real OpenGL ES 3.0 context (a Raspberry Pi): the grey swizzle, the sized formats and the
  unpack state were seen right on macOS (OpenGL 4.1) and in Mesa's desktop context only. Texture-pixels build.
- `updateTexture` refusing a picture larger than `GL_MAX_TEXTURE_SIZE`, and putting back a pixel unpack buffer an app
  had bound: the code paths exist, nothing reaches them. Texture-pixels build.
- A `Texture` value kept past `run()` and used in a second `run()` of the same process, and `freeTexture` through a
  copy of a value: the serial keeps either from deleting a texture OpenGL gave the same id; no test runs `run()`
  twice or copies a value. Texture-pixels build.
- The cost of `updateTexture` at camera sizes and rates (a megapixel grey picture, 8 to 16 textures, every frame):
  the demo's pictures are small; nothing measured. Texture-pixels build.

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
