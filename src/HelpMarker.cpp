// SPDX-License-Identifier: MIT
// Copyright (c) 2021-2026 L'Atelier Artefact & Leo Becker
// adapted for Lampe by Leo Becker, 2026
//
// Ported from Stacato's src/Gui/Utilities/HelpMarker.cpp: the unused include of Fonts.h left.

#include <Lampe/HelpMarker.hpp>
#include <Lampe/Colors.hpp>

#include <imgui.h>

namespace Lampe {

	bool beginHelpMarker(const char* displayText) {
		ImGui::PushStyleColor(ImGuiCol_Text, Colors::gray);
		ImGui::Text("%s", displayText);
		ImGui::PopStyleColor();
		if (ImGui::IsItemHovered()) {
			ImGui::SetNextWindowSize(ImVec2(ImGui::GetTextLineHeight() * 20.0f, 0));
			ImGui::BeginTooltip();
			return true;
		}
		return false;
	}

	void endHelpMarker() {
		ImGui::EndTooltip();
	}

	bool beginHelpTooltip() {
		ImGui::SetNextWindowSize(ImVec2(ImGui::GetTextLineHeight() * 20.0f, 0));
		ImGui::BeginTooltip();
		return true;
	}

	void endHelpTooltip() {
		ImGui::EndTooltip();
	}

}
