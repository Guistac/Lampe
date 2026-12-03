// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// OpenGL textures for ImGui::Image: loaded from an image file, or made and updated from pixels in memory (a camera
// picture, many times a second). The file loader (Texture.cpp) is ported from Stacato's
// src/Gui/Assets/Images.cpp; Stacato's icons stay in Stacato.
//
// Lampe knows every texture it made until freeTexture(); run() deletes the ones still known after onStop, before
// the OpenGL context goes, so an app that does not free a texture leaks nothing. After run() has returned, an app's
// Texture value names nothing: a later run() may give its id to another texture. The value is then good only for
// freeTexture(), which zeroes it and deletes nothing, and for updateTexture(), which makes a new texture.

#pragma once

#include <imgui.h>

#include <cstdint>

namespace Lampe {

	// Pixels in memory, one byte per channel, row 0 first (drawn at the top).
	enum class PixelLayout {
		Gray8,    // one byte per pixel: a grey value, drawn grey (not red)
		RGB24,    // three bytes per pixel: R, G, B, drawn opaque
		RGBA32    // four bytes per pixel: R, G, B, A
	};

	// Any thread, any time. 1, 3 or 4; 0 for a value outside the enum.
	int bytesPerPixel(PixelLayout layout);

	struct Texture {
		int width = 0;
		int height = 0;
		unsigned id = 0;   // the OpenGL texture name; 0: none
		PixelLayout layout = PixelLayout::RGBA32;   // the layout it was made with; loadTexture(): RGBA32
		uint64_t serial = 0;   // Lampe's: tells this texture from a later one OpenGL gave the same id; not changed by the app
		ImTextureID imguiId() const { return (ImTextureID)(intptr_t)id; }
	};

	// Main thread, while Lampe::run() runs (from onStart on). Loads a PNG, JPEG, BMP, TGA, GIF (first frame), PSD,
	// HDR or PNM file as RGBA with linear filtering and clamped edges. false (and a log message): no file, a format
	// stb_image cannot read, or no OpenGL context; out is left as it was. A texture out held before is not freed
	// here (run() frees it at its end).
	bool loadTexture(const char* path, Texture& out);

	// Main thread, while Lampe::run() runs (from onStart to onStop), as often as every frame. Makes the texture from
	// the pixels when it holds none Lampe knows; updates it in place when width, height and layout are the ones it
	// has; gives it new storage of the new size or layout, under the same id, when either changed. stride: the
	// bytes from the start of one row to the next, at least width * bytesPerPixel(layout); any width (a row of 333
	// grey bytes) and any larger stride are accepted. Linear filtering and clamped edges, as loadTexture(). The
	// pixels are read during the call only. OpenGL's unpack state (GL_UNPACK_ALIGNMENT, GL_UNPACK_ROW_LENGTH) and
	// the bound 2D texture are put back as they were. false (and a log message; texture left as it was): pixels is
	// null, a size is zero or negative, the stride cannot hold a row, the picture is larger than OpenGL allows, or
	// there is no OpenGL context.
	bool updateTexture(Texture& texture, const void* pixels, int width, int height, int stride, PixelLayout layout);

	// Main thread, any time. Deletes a texture Lampe made and still knows (from loadTexture() or updateTexture()) and
	// zeroes the value. Any other value (a zero id, a texture freed already through a copy of the value, one run()
	// freed at its end, one Lampe did not make) is only zeroed.
	void freeTexture(Texture& texture);

}
