// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// The GUI capture for development: a PNG of the main window's framebuffer and a text dump of the ImGui layout
// (windows, item rectangles, labels, states, drawn text) with automatic layout checks, written on request; and, when
// the app allows it, scripted mouse and key input before the capture.
//
// Off unless the environment variable LAMPE_GUI_CAPTURE_DIR names a directory. run() then looks for <dir>/request
// every tenth frame; tools/gui_capture.sh writes one and waits for <dir>/done. LAMPE_GUI_BACKGROUND=1 opens the main
// window without taking the focus (WindowSettings::takeFocus false). Everything runs on the main thread, called by
// run(); the app calls only the two functions below. Protocol and output: docs/GUI_CAPTURE.md.
// Ported from Stacato's src/AppBackend/Gui/GuiCapture.h.

#pragma once

#include <functional>

struct ImVec2;

namespace Lampe::Capture {

// Inside an ImGui window, for custom-drawn things (canvas nodes, pins, plot handles): an item with this label and
// screen rectangle in the dump, which scripted input can name ("label" target). It takes no input and is skipped by
// LABEL-CUT and OVERLAP. Does nothing unless a capture or a script is collecting items.
void nameItem(const char* label, const ImVec2& min, const ImVec2& max);

// Main thread, any time: scripted input runs only while LAMPE_GUI_INPUT=1 is set and this guard returns true, checked
// on every frame of a script. The app decides when driving its GUI is safe. Without a guard, input is refused.
void setInputGuard(std::function<bool()> guard);

}
