// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// Between App.cpp (run(), the loop, the app's callbacks) and Gui.cpp (the window, ImGui, the frame).
// Rewritten from Stacato's AppBackend/Gui/Gui_Private.h. Main thread only.

#pragma once

#include <Lampe/App.hpp>

namespace Lampe::Detail {

	// Gui.cpp. After glfwInit: the window, glad, the ImGui and ImPlot contexts, docking, the dark style scaled and
	// the backends. False: the window or OpenGL failed; everything it made is destroyed again.
	bool initialize(const WindowSettings& settings);
	// Gui.cpp. Frames are drawn only between these two calls (the resize callback draws too).
	void beginFrames();
	void endFrames();
	// Gui.cpp. One frame: NewFrame, submitFrame(), Render, swap, the platform windows, the fullscreen switch.
	void drawFrame();
	// Gui.cpp. The backends, the contexts and the window.
	void terminate();
	// Gui.cpp
	float guiScale();
	bool isMainWindowFullscreen();
	void requestFullscreenToggle();

	// App.cpp. Called by drawFrame() between NewFrame and Render: onFrame, then a queued layout.
	void submitFrame();
	// App.cpp. Called by drawFrame() when the window's close button was pressed.
	void onWindowCloseRequest();
	// App.cpp. True while the app's onStart runs (loadFont() is allowed only then).
	bool isStarting();
	// Font.cpp. Called by run() after onStart: ImGui's own font at 13 times the scale when the app loaded none.
	void loadDefaultFontIfNone();
	// App.cpp. Called by GLFW's trackpad callbacks.
	void addTrackpadZoom(double zoom);
	void addTrackpadRotation(double rotation);

}
