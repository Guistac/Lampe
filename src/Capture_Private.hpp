// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// The capture's calls made by run() and the frame (App.cpp, Gui.cpp). Main thread only. Capture.cpp.

#pragma once

struct ImVec2;

namespace Lampe::Capture {

	// Lampe's widgets, inside a window while it is drawn: text in this screen rectangle is cut at its edges on
	// purpose (a scrolling text), so the TEXT-CUT check skips the text runs that overlap it in this window. Does
	// nothing unless a capture or a script is collecting items. Private to Lampe for now: an app's own clipped text
	// (a canvas label at the canvas edge) stays a known false positive (docs/GUI_CAPTURE.md section 4).
	void markClippedText(const ImVec2& min, const ImVec2& max);

	// App.cpp, before the window is made: LAMPE_GUI_BACKGROUND=1 is set (run() then sets takeFocus to false)
	bool backgroundRequested();

	// Gui.cpp, once after the ImGui context exists: reads LAMPE_GUI_CAPTURE_DIR
	void initialize();

	// Gui.cpp, every frame after the platform backend's NewFrame and before ImGui::NewFrame(): queues the scripted
	// input events of this frame
	void onBeforeNewFrame();

	// Gui.cpp, every frame after ImGui::NewFrame(): polls for a request, applies focus, arms the item hooks
	void onFrameBegin();

	// Gui.cpp, every frame after ImGui_ImplOpenGL3_RenderDrawData() and before the buffer swap: reads the framebuffer
	// and writes the outputs when a request is armed for this frame
	void onFrameRendered();

}
