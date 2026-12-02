// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// One style for a list of problems (refusals, errors): one red line "<prefix><first problem> (+n more)", never
// wrapped, cut with "..." to the width it has, the full list as bullets in a tooltip on hover; a panel's height does
// not change with the number of problems. Moved from Stacato's src/Gui/Utilities/ProblemLine.h (D-197 there) by its
// author and relicensed under MIT: the split into problems and the one drawn line. The badge over a plot, the time a
// refusal stays shown, namesTime and focusedProblems belong to Stacato's curve editor and stayed there.

#pragma once

#include <imgui.h>

#include <functional>
#include <string>
#include <vector>

namespace Lampe::ProblemLine {

// The colour of a refusal or an error
inline const ImVec4 REFUSAL_COLOR(0.95f, 0.35f, 0.3f, 1.0f);

// ===== Text (any thread, no ImGui) =====

// A validation text split into its problems, one per line (empty lines dropped)
std::vector<std::string> splitProblems(const std::string& text);

// The one line: prefix and the first problem, cut on a UTF-8 boundary with "..." so that it and " (+n more)" fit in
// width as measure gives it (measure(begin, end) is the width of that text); empty when there is no problem
std::string clippedLine(const std::string& prefix, const std::vector<std::string>& problems, float width,
                        const std::function<float(const char*, const char*)>& measure);

// ===== Drawing. Main thread =====

// The full list as bullets, in a tooltip (call when the line is hovered)
void drawProblemTooltip(const std::vector<std::string>& problems);

// The line as an ImGui item at the cursor, clipped to the content region's width, the tooltip on hover (also when the
// item is disabled); nothing when there is no problem
void drawProblemLine(const char* prefix, const std::vector<std::string>& problems);

}
