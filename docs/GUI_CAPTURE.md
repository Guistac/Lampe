# GUI capture

**Code**: `include/Lampe/Capture.hpp`, `src/Capture.cpp`, `tools/gui_capture.sh`
**Origin**: adapted for Lampe by Leo Becker, 2026, from Stacato's `docs/reference/GUI_CAPTURE.md` (2026-11-18).

A development tool. A running Lampe app writes, on request, a PNG of its main window (or of one ImGui window) and a
text dump of the layout: the windows, every item with its label, rectangle and state, every piece of drawn text
with its position and colour, and the results of automatic layout checks. It lets an agent (or a script) look at
the GUI without a screen capture: macOS screen capture needs a permission that a terminal session often does not
have, and the app's own framebuffer needs none. When the app allows it, it can also drive the GUI with scripted
mouse and key input (section 5) and check the result. Every Lampe app has it: `run()` makes its calls; the app
calls nothing unless it allows input or names custom-drawn things.

## 1. Turning it on

The capture is off unless the environment variable `LAMPE_GUI_CAPTURE_DIR` names a directory. With it set, the
app logs `GUI capture on: requests in <dir>` (at `Info`, through Lampe's log function) and looks for
`<dir>/request` every tenth frame, from frame 30 on.

```bash
LAMPE_GUI_CAPTURE_DIR=/tmp/lampe-gui Build/lampe_demo &
```

The capture does not change what the GUI does, except the
optional focus of one window (it selects that window's dock tab, as a click on the tab would) and scripted input
(section 5). It runs on the main thread in one frame; reading the framebuffer stalls that frame for a few
milliseconds.

Two more variables, both off by default:

| Variable | Effect |
| :-- | :-- |
| `LAMPE_GUI_BACKGROUND=1` | the main window opens without taking the focus (`run()` sets `WindowSettings::takeFocus` to false): it stays behind the active application, which keeps the keyboard and the front (a test instance next to someone working). It still renders and answers requests. |
| `LAMPE_GUI_INPUT=1` | allows scripted input (section 5), and only while the app's guard allows it |

A test instance next to a running one: start it with its own capture directory, and stop it by its process id
(`kill <pid>`; the reply names the pid), never by a name pattern that also matches the other instance. On macOS,
give the app no command-line argument without a leading `-`: Cocoa takes it for a file to open (`onOpenFile`).

## 2. Asking for a capture

```bash
LAMPE_GUI_CAPTURE_DIR=/tmp/lampe-gui tools/gui_capture.sh [-f] [-o] [-n] [-c] [-w] [-p] [-d] [-t s] [window name]
```

| Option | Effect |
| :-- | :-- |
| window name | crop the PNG to that window and limit the dump to it and its children; exact name, then the name before `##`, then a case-insensitive part of the name |
| `-f` | focus the window first (selects its dock tab), wait three frames, then capture |
| `-o` | outline the reported items in the PNG: magenta, red for the items a check names |
| `-n` | the PNG in framebuffer pixels (2x on Retina) instead of ImGui points |
| `-c` | also list the items scrolled out of view |
| `-w` | the window list only (no items, no text) |
| `-p` | no PNG |
| `-d` | no dump |
| `-i step` | a scripted input step, run before the capture (repeatable, in order; section 5) |
| `-s file` | scripted input steps from a file, one per line, `#` comments |
| `-t s` | how long to wait for the app (default 10 s, 30 s with input) |

The script writes `request` (key=value lines: `seq`, `window`, `focus`, `png`, `dump` = full, windows or none,
`pixels` = native, `outline`, `clipped`, `text`, and one `step` per input step), waits for `done` with the same
`seq`, and prints it: the process id and start time of the instance that answered, one `input=` line per step and
one `expect=` line per check (section 5), the paths of `capture.png` and `layout.txt`, the check counts and any notes
(a window not found, a window not shown).

## 3. The dump (`layout.txt`)

All coordinates are relative to the PNG's top left, in points (or framebuffer pixels with `-n`), so a position in
the dump is a position in the image. The header ends with the `# input state` line (section 5).

```
CHECKS 0 CLIP-X, 0 TEXT-CUT, 0 LABEL-CUT, 0 OVERLAP, 1 DUP-ID, 0 OFF-SCREEN
  DUP-ID 0x202D8A44 (no label) at 11,252 and "green" at 163,629 in "Lampe Widgets"

LAYOUT
W "Lampe Widgets" 0,0 1092x1009 content 1051x1911 scrollY 0/953 focused
  "Disabled" 11,320 104x29 [ ]
  T "Last pressed: (none)" 12,473 163x20
  T "green" 168,640 45x14
```

(The DUP-ID above is a real one, found by the first capture of the demo's widget page: the colour swatches used
their colour names as IDs, and the swatch "green" took the ID of `backgroundText("green")`.)

- `W` lines: a window, its position and size, its content size and scroll when it scrolls, and its state
  (`docked`, `docked-hidden-tab`, `collapsed`, `popup`, `tooltip`, `modal`, `focused`, `other-platform-window`).
  Children are indented under their parent.
- Item lines: every item with an ID that ImGui registered this frame (buttons, inputs, sliders, tree nodes, tabs,
  selectables, invisible buttons, menu items, and the custom-drawn things named with `Capture::nameItem`): the
  label up to `##`, position, size, and `[x]` / `[ ]`, `open` / `closed`, `input`, `active`, `hovered`, `named`.
  Items scrolled out of view are counted, not listed, unless `-c`. Tabs carry no label in ImGui's hooks: they show
  as `(no label)`, and scripted input finds them by their tab name.
- `T` lines: drawn text, one run per line of one draw call, with position, size, the colour when it is not the
  default text colour, and `cut` when glyphs are clipped (`cut on-purpose` inside a box that Lampe's scrolling texts
  mark as cut by design). This covers custom drawing (`ImDrawList::AddText`,
  `CustomWidgets`) as well as ImGui widgets.

## 4. The checks

| Check | Meaning | Known false positives |
| :-- | :-- | :-- |
| CLIP-X | a visible item extends past the left or right edge of its clip rectangle (window, column, child) by more than 1.5 pt, in a window without a horizontal scrollbar | an item deliberately wider than its column |
| TEXT-CUT | drawn text lost more than 15 % of a glyph to clipping at the left or right (or at the top or bottom in a window that does not scroll); text in a box a Lampe widget marks as cut on purpose (`scrollingText`, `scrollingTextWithBackground`) is skipped | an app's own text meant to be clipped (a canvas label at the canvas edge): the mark is private to Lampe's widgets for now |
| LABEL-CUT | an item's label is wider than the item; labels that look like identifiers (`StopAll`, `play_to_end`) and named items are skipped, since they are never drawn | a label drawn with a smaller font than the default |
| OVERLAP | two items in one window cross without one containing the other (pairs without labels and pairs with a named item are skipped) | items placed over a canvas on purpose |
| DUP-ID | one ID submitted twice in a frame at different places (the second item does not react) | none known |
| OFF-SCREEN | a shown top-level window leaves its viewport | none known |

Not detected: text cut at a glyph boundary. ImGui does not draw a glyph that starts beyond the clip rectangle, so
nothing clipped is left behind, and the distance to the edge does not separate the cases (measured: complete
labels end 0.5 to 3.6 pt before their clip edge, cut ones 4 to 4.5). A test that cares about a string compares the
whole expected string (`expect`, section 5).

## 5. Scripted input

Driving a GUI can be dangerous (a button may start a machine), so input needs two things: `LAMPE_GUI_INPUT=1`,
set by whoever starts the app, and a guard set by the app, `Lampe::Capture::setInputGuard(fn)`, which says when
driving it is safe (a tool behind hardware might allow it in a simulation only). With both, a request can carry
steps that drive the GUI with the mouse and keys before the capture. Without them the steps are refused and only
the capture is made; the reply says why: `input=refused: needs LAMPE_GUI_INPUT=1; capture only`, or
`input=refused: input refused by the application's guard; capture only` (no guard set, or the guard said no). The
guard is checked on every frame of a script: a script after which the guard says no is stopped there
(`input=stopped: input refused by the application's guard`). `lampe_demo` sets a guard that always allows input:
nothing is behind its buttons.

```bash
tools/gui_capture.sh -p -i 'click "##play"' -i 'expect "Last pressed: buttonPlay"' "Lampe Widgets"
tools/gui_capture.sh -f -s tools/gui_capture_example.script "Lampe Widgets"
```

Targets, in points (the dump's coordinates):

| Target | Point |
| :-- | :-- |
| `"label"` | the centre of the first visible item with that label (the full label or the part before `##`); tabs by their name |
| `"label" [window] dx,dy` | the same, only in that window (and its children), plus an offset |
| `[window] x,y` | a point in that window, from its top left (the window PNG's coordinates) |
| `x,y` | a point in the main window (the full PNG's coordinates) |

A window is named as for the capture; a child window by a part of its name (`[Lampe Widgets/##separatorDemo]`), an
open menu by `[##Menu]`, a context popup by `[##Popup]`. Active windows are matched first. An item without a drawn
label is named by its whole label, ID included (`"##play"`).
`tools/gui_capture_example.script` is a worked example on the demo's widget page (a pictogram button, a toggle
switch, a text field, the mouse wheel), each step checked with `expect`.

| Step | Does |
| :-- | :-- |
| `move T`, `hover T` | move the mouse (`hover` then waits two frames) |
| `click [T]`, `rclick [T]`, `mclick [T]`, `dclick [T]` | move (when T is given), press and release; `dclick` twice |
| `down [left\|right\|middle]`, `up [...]` | press or release where the mouse is |
| `drag T`, `rdrag T`, `mdrag T` | press where the mouse is, move to T over eight frames (past ImGui's drag threshold), release |
| `wheel dy [dx]` | scroll, in lines (+ is up) |
| `key chord`, `keydown chord`, `keyup chord` | keys by ImGui's names, with `ctrl`, `shift`, `alt`, `super` (`cmd`): `key Delete`, `key ctrl+z` |
| `text chars` | type characters (into the active text field) |
| `wait n` | wait n frames |
| `snap name` | after two frames, write `capture-name.png` and `layout-name.txt` (as the request asks: window, PNG, dump) |
| `expect "text"` | pass when the text is drawn anywhere on screen (part of a run) within 30 frames; else `FAILED`, and the script goes on |

One step runs per frame, its target resolved when it starts (an earlier step may have moved things). A target not
there yet (a popup opening, a window appearing) is waited for up to 30 frames; then, and on any other error, the
script stops (`input=stopped: ...`) and the capture is made of the state reached. A step that needs an item which
exists only in the expected state (a clear button shown only while a filter is set) is a check as well as `expect`. Buttons and keys still held at the
end are released, and the final capture comes two frames later. The reply ends with `result=pass`,
`result=<n> expect FAILED` or `result=script stopped`.

While a script runs, the real mouse's events are dropped (the injected ones are marked `AddedByTestEngine`), so a
hand on the mouse does not disturb it; the keyboard is left alone. A click lands where it would for a hand: when
another window covers the target, the reply says `covered by window "..."`. When a click does nothing, the dump's
`# input state` line says who holds the mouse and the keyboard (the active and hovered IDs, the keyboard window,
whether keyboard navigation turned mouse hover off). One case met: after `key Escape` closes a menu, ImGui keeps the
keyboard on the closed menu, and the next click only gives the focus back to the window under it. Keep coordinate targets for places that
are certainly empty: after a pan or a zoom, a point on the canvas may lie on a node.

Custom-drawn things (canvas nodes, pins, plot handles) have no ImGui item. `Lampe::Capture::nameItem(label, min, max)`,
called inside the window while it is drawn, gives one a name and a rectangle: it shows in the dump (`named`) and
scripts can target it. It takes no input, and does nothing unless a capture or a script collects items.

## 6. How it works

- Items come from ImGui's test engine hooks: `IMGUI_ENABLE_TEST_ENGINE` is defined on the `imgui` target
  (PUBLIC, so every file that includes `imgui_internal.h`, ImPlot and the node editor included, sees the same
  flags), and `src/Capture.cpp` defines the four hook functions, in the global namespace as ImGui requires. An app
  that links ImGui from Lampe gets the hooks with `lampe`; it must not define them itself. ImGui calls them only while `ImGuiContext::TestEngineHookItems` is true, which the capture sets for
  its one frame. Outside a capture the cost is one branch per item.
- Text comes from the finished draw lists: every glyph is a quad whose top-left UV is the glyph's place in the font
  atlas, so a lookup in the atlas gives back the character, and the quad gives its place, size and colour. ImGui's CPU
  clipping moves the bottom-right UV, which shows how much of a glyph was cut. Images and plots (other textures) are
  skipped.
- Pixels come from `glReadPixels` on the back buffer after `ImGui_ImplOpenGL3_RenderDrawData()` and before the swap,
  read for the crop only, flipped, and averaged down to points.
- Input: steps become ImGui input events (`AddMousePosEvent`, `AddMouseButtonEvent`, `AddMouseWheelEvent`,
  `AddKeyEvent`, `AddInputCharactersUTF8`), queued by the capture (called by `run()`) between the platform backend's
  `NewFrame` and `ImGui::NewFrame()`, after the backend's own events, which are dropped for the mouse. Item hooks stay on
  while a script runs, so each step resolves its target from the previous frame's items.
- Order in a frame (`src/Gui.cpp`): the backends' `NewFrame`, the scripted input, `ImGui::NewFrame()`, the request
  poll, `onFrame`, `ImGui::Render()` and the backend's draw, the capture's read, the swap.
- Limits: only the main platform window is in the PNG (a window dragged out into its own platform window is listed
  and marked `other-platform-window`); text is grouped by line and gap, so two labels very close together on one line
  can merge into one run.
