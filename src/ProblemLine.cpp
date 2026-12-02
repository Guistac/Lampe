// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// Moved from Stacato's src/Gui/Utilities/ProblemLine.cpp (see the header); the code of the functions kept is unchanged
// (one comment naming Stacato's trajectory card removed).

#include <Lampe/ProblemLine.hpp>

#include <algorithm>

namespace Lampe::ProblemLine {

std::vector<std::string> splitProblems(const std::string& text) {
    std::vector<std::string> problems;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t end = text.find('\n', start);
        std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (!line.empty()) problems.push_back(std::move(line));
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return problems;
}

std::string clippedLine(const std::string& prefix, const std::vector<std::string>& problems, float width,
                        const std::function<float(const char*, const char*)>& measure) {
    if (problems.empty()) return {};
    std::string suffix;
    if (problems.size() > 1) suffix = " (+" + std::to_string(problems.size() - 1) + " more)";
    std::string first = prefix + problems.front();
    const std::string whole = first + suffix;
    if (measure(whole.data(), whole.data() + whole.size()) <= width) return whole;
    const char* ellipsis = "...";
    const float tailWidth = measure(ellipsis, ellipsis + 3) + measure(suffix.data(), suffix.data() + suffix.size());
    size_t length = first.size();
    while (length > 0 && measure(first.data(), first.data() + length) + tailWidth > width) --length;
    while (length > 0 && (static_cast<unsigned char>(first[length]) & 0xC0) == 0x80) --length;  // a UTF-8 boundary (m/s²)
    return first.substr(0, length) + ellipsis + suffix;
}

namespace {

float imguiWidth(const char* begin, const char* end) {
    return ImGui::CalcTextSize(begin, end).x;
}

}  // namespace

void drawProblemTooltip(const std::vector<std::string>& problems) {
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 40.0f);
    for (const auto& problem : problems) ImGui::BulletText("%s", problem.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

void drawProblemLine(const char* prefix, const std::vector<std::string>& problems) {
    if (problems.empty()) return;
    const float width = std::max(40.0f, ImGui::GetContentRegionAvail().x);
    const std::string line = clippedLine(prefix, problems, width, imguiWidth);
    ImGui::PushStyleColor(ImGuiCol_Text, REFUSAL_COLOR);
    ImGui::TextUnformatted(line.c_str());
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) drawProblemTooltip(problems);
}

}
