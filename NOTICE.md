# Notice

## Lampe

Lampe is under the MIT licence (`LICENSE`). Its files carry one of two headers:

- **Copied from Stacato's historical base**: "Copyright (c) 2021-2026 L'Atelier Artefact & Leo Becker". Lampe
  started as a copy of the generic GUI core of Stacato (Stage Control Automation Toolbox), developed 2021 to 2026
  with L'Atelier Artefact (France). A copied file that was changed for Lampe also says "adapted for Lampe by Leo
  Becker" with the year.
- **Written or rewritten for Lampe**, and files written by Leo Becker after 2026: "Copyright (c) 2026 Leo Becker".
  The GUI capture (`src/Capture.cpp`, `include/Lampe/Capture.hpp`), its script `tools/gui_capture.sh`, the example
  `tools/gui_capture_example.script` and `docs/GUI_CAPTURE.md` were written by Leo Becker for Stacato in 2026; they
  carry this header, and the script, the example and the document also say they were adapted for Lampe.

## Third-party libraries

Linked from `deps/` (submodules, except glad, which is checked in) and used under their own licences:

| Library | Folder | Authors | Licence |
|---|---|---|---|
| GLFW (the fork github.com/Guistac/glfw) | `deps/glfw` | Marcus Geelnard, Camilla Löwy; the fork's two commits by Leo Becker | zlib |
| glad 0.1.36 (generated OpenGL loader) | `deps/glad` | generator by David Herberth (MIT); `khrplatform.h` by The Khronos Group | MIT (generator); Khronos licence in `khrplatform.h`; the generated loader derives from the Khronos OpenGL registry (Apache 2.0) |
| Dear ImGui (docking branch) | `deps/imgui` | Omar Cornut | MIT |
| ImPlot | `deps/implot` | Evan Pezent | MIT |
| imgui-node-editor | `deps/imgui-node-editor` | Michał Cichoń | MIT |
| nativefiledialog-extended | `deps/nativefiledialog-extended` | Bernard Teo, Michael Labbe | zlib |
| stb | `deps/stb` | Sean Barrett | MIT or public domain (Unlicense), at the user's choice |

Each library's full licence text is in its folder.

## The demo's font

`lampe_demo` loads Roboto (`deps/imgui/misc/fonts/Roboto-Medium.ttf`, by Christian Robertson, Google, Apache 2.0),
a file of the Dear ImGui submodule; `deps/imgui/docs/FONTS.md` names its licence. Lampe itself ships no font or image:
the demo's test image is written by the demo at start.
