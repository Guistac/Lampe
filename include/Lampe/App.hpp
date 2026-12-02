// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// The app entry: one blocking call that opens the main window, runs the frames and closes. The frame is a callback
// so that the window keeps drawing while it is resized (macOS blocks the event loop during a resize).
// Rewritten from Stacato's AppBackend/Gui/Gui.h, Gui_Private.h and the loop of AppBackend/Application.cpp.

#pragma once

#include <functional>
#include <string>

namespace Lampe {

enum class Placement {
	WorkArea,    // the work area of the monitor (the screen without the menu bar or the task bar)
	LeftHalf,    // the left half of the work area
	RightHalf,   // the right half of the work area
	Fullscreen,  // fullscreen on the monitor
	Custom       // x, y, width and height below, in screen coordinates
};

struct WindowSettings {
	std::string title = "Lampe";
	int monitor = 0;                    // index into the monitor list; out of range: the primary monitor
	Placement placement = Placement::WorkArea;
	int x = 0, y = 0, width = 1280, height = 720;   // Custom only
	bool decorated = true;
	bool takeFocus = true;              // false: the window opens behind the active application (also set by
	                                    // LAMPE_GUI_BACKGROUND=1, the GUI capture's, Capture.hpp)
	bool viewports = true;              // ImGui windows can leave the main window
	bool vsync = true;
	float scale = 0.0f;                 // 0: Lampe's default, 1.4 on macOS and Linux
	const char* iniFile = "imgui.ini";  // nullptr: ImGui keeps no ini file; copied by run()
};

// Every callback runs on the main thread. An empty callback is skipped.
struct App {
	std::function<void()> onStart;                    // ImGui exists, no frame yet
	std::function<void()> onFrame;                    // every frame, between NewFrame and Render
	std::function<void()> onAfterFrame;               // after each frame of the loop, the last one included (a
	                                                  // quit asked inside a frame); never after a frame drawn
	                                                  // during a live resize
	std::function<bool()> onCloseRequest;             // the close button; true: close now; empty: close
	std::function<void(const char* path)> onOpenFile; // macOS: a file opened with the app (at launch: once,
	                                                  // before onStart, ImGui exists); later files from the first
	                                                  // frame on, never during onStart
	std::function<void()> onStop;                     // after the last frame, before ImGui is destroyed
};

// Main thread, one at a time. Returns 0 after the last frame; 1: no display (glfwInit failed, no callback called);
// 2: the window or OpenGL failed after glfwInit (no callback called).
int run(const WindowSettings& window, const App& app);

// Main thread, any time: run() returns after this frame.
void quit();

// The GUI scale run() applied to ImGui's style.
float scale();

bool isFullscreen();

// Main thread: switches at the end of this frame, on the monitor the window is on.
void toggleFullscreen();

// The trackpad's zoom and rotation of this frame (macOS; 0 elsewhere), summed over the frame's events and reset to 0
// at each frame start.
float trackpadZoomDelta();
float trackpadRotationDelta();

// ImGui's ini string: the docking and the windows' positions and sizes.
std::string saveLayout();

// Applied at the end of the current frame (after onFrame, before Render).
void loadLayout(const std::string& ini);

}
