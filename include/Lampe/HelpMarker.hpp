// SPDX-License-Identifier: MIT
// Copyright (c) 2021-2026 L'Atelier Artefact & Leo Becker
// adapted for Lampe by Leo Becker, 2026
//
// A grey text that opens a tooltip when hovered. Ported from Stacato's src/Gui/Utilities/HelpMarker.h, in namespace
// Lampe.
//
//   if(Lampe::beginHelpMarker("(?)")){ ImGui::Text("..."); Lampe::endHelpMarker(); }

#pragma once

namespace Lampe {

	// Draws displayText in grey; true when it is hovered: a tooltip 20 lines wide is open, close it with endHelpMarker()
	bool beginHelpMarker(const char* displayText);
	void endHelpMarker();

	// Opens the same tooltip without a marker (call when the app's own item is hovered); always true
	bool beginHelpTooltip();
	void endHelpTooltip();

}
