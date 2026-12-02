// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// Fonts. Lampe ships no font file: every path comes from the app, and named fonts are the app's. With no font
// loaded by the end of onStart, Lampe loads ImGui's own font at 13 times Lampe's scale.

#pragma once

#include <imgui.h>

namespace Lampe {

	// In onStart only (main thread). path: a TrueType or OpenType file, relative to the working directory or
	// absolute; size: in pixels before Lampe's scale (the font is loaded at size * scale(), oversampled 4 x 4).
	// The first font loaded is ImGui's default font. nullptr (and a log message): the file does not exist, or the
	// call came outside onStart.
	ImFont* loadFont(const char* path, float size);

}
