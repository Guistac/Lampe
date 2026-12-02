// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// lampe_demo's widget page: every widget of Lampe on one page, with the font and the texture the demo loaded.

#pragma once

#include <Lampe/Texture.hpp>

#include <imgui.h>

#include <string>

namespace Demo {

	struct WidgetPageAssets {
		ImFont* font = nullptr;          // from Lampe::loadFont; nullptr: not loaded
		std::string fontPath;
		Lampe::Texture texture;          // from Lampe::loadTexture; id 0: not loaded
		std::string imagePath;
	};

	// Writes a 64 x 64 checkerboard PNG at path with stb_image_write; false when it could not be written
	bool writeTestImage(const char* path);

	// Inside a frame: the window "Lampe Widgets"
	void drawWidgetPage(const WidgetPageAssets& assets);

}
