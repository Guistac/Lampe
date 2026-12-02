// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// An image file loaded into an OpenGL texture, for ImGui::Image. The loader (Texture.cpp) is ported from Stacato's
// src/Gui/Assets/Images.cpp; Stacato's icons stay in Stacato.

#pragma once

#include <imgui.h>

#include <cstdint>

namespace Lampe {

	struct Texture {
		int width = 0;
		int height = 0;
		unsigned id = 0;   // the OpenGL texture name; 0: none
		ImTextureID imguiId() const { return (ImTextureID)(intptr_t)id; }
	};

	// Main thread, while Lampe::run() runs (from onStart on). Loads a PNG, JPEG, BMP, TGA, GIF (first frame), PSD,
	// HDR or PNM file as RGBA with linear filtering and clamped edges. false (and a log message): no file, a format
	// stb_image cannot read, or no OpenGL context; out is left as it was.
	bool loadTexture(const char* path, Texture& out);

	// Main thread, before run() returns (onStop at the latest). Deletes the texture and zeroes out; a zero id is
	// left alone.
	void freeTexture(Texture& texture);

}
