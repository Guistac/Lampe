// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// The arithmetic of updateTexture() that needs no OpenGL (Texture.cpp), here so that lampe_unit can check it, and
// the end of run()'s call into Texture.cpp. Main thread only.

#pragma once

#include <Lampe/Texture.hpp>

#include <string>

namespace Lampe::Detail {

	// How rows of pixels in memory reach OpenGL. With unsigned bytes, OpenGL reads a row every
	// roundUp(rowLength * bytesPerPixel, alignment) bytes, rowLength 0 meaning the width.
	struct UnpackPlan {
		std::string refusal;     // empty: the picture can be uploaded; else why not, for the log
		int rowBytes = 0;        // width * bytesPerPixel: the bytes of one row
		int alignment = 1;       // GL_UNPACK_ALIGNMENT: 1, 2, 4 or 8
		int rowLength = 0;       // GL_UNPACK_ROW_LENGTH in pixels; 0: the width
		bool packRows = false;   // the stride cannot be said with the two: the rows are copied together first
		                         // (alignment 1, rowLength 0)
	};

	// Checks the sizes and finds the unpack state for them: the width itself as the row length with the largest
	// alignment that gives the stride, else a longer row length with the largest alignment that gives it, else
	// packRows. Refuses a size of zero or less, a stride below rowBytes, and a row or a picture beyond 2^31 bytes.
	UnpackPlan planUnpack(int width, int height, int stride, PixelLayout layout);

	// Called by run() after onStop, the OpenGL context still there: deletes every texture Lampe made that the app
	// has not freed, and forgets them; returns how many.
	int freeAllTextures();

}
