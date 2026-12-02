// SPDX-License-Identifier: MIT
// Copyright (c) 2021-2026 L'Atelier Artefact & Leo Becker
// adapted for Lampe by Leo Becker, 2026
//
// Widgets drawn on ImGui: pictogram buttons, a toggle switch, text with a background, scrolling text, separators, a
// framed group, aligned text, and ImGuiCanvas (a pan and zoom canvas). Ported from Stacato's
// src/Gui/Utilities/CustomWidgets.h. What changed:
// - in namespace Lampe; the names are Stacato's;
// - no glm: ImGuiCanvas speaks ImVec2 (its glm::vec3 overloads, whose z was never used, became ImVec2), and its
//   function bodies moved into CustomWidgets.cpp, so this header needs no ImGui math operators;
// - the time widgets (timeEntryWidgetSeconds, timeEntryWidgetMicroseconds) stayed in Stacato (D-258 point 5);
// - only <imgui.h> is included (imgui_internal.h was not needed here).
// Every function is called on the main thread, inside a frame, inside a window.

#pragma once

#include <imgui.h>

#include <cfloat>
#include <cstdint>

namespace Lampe {

void verticalProgressBar(float fraction, const ImVec2& size_arg);

class ToggleSwitch{
public:

	ToggleSwitch();

	bool draw(const char* ID, bool& data, const char* option1, const char* option2, ImVec2 size);

	double toggleTime_seconds = 0.0;
	const double travelTime_seconds = 0.1;
};

//—————————————————————————————————————
//			Pictogram Buttons
//—————————————————————————————————————

bool buttonCross(const char* id, float size = 0);

bool buttonPlay(const char* id, float size = 0);
bool buttonPause(const char* id, float size = 0);
bool buttonStop(const char* id, float size = 0);
bool buttonSTOP(const char* id, float size = 0);

bool buttonArrowLeft(const char* id, float size = 0);
bool buttonArrowRight(const char* id, float size = 0);

bool buttonArrowRightStop(const char* id, float size = 0);
bool buttonArrowLeftStop(const char* id, float size = 0);
bool buttonArrowDownStop(const char* id, float size = 0);

namespace ListManagerWidget{
	enum class Interaction{
		NONE,
		MOVE_UP,
		MOVE_DOWN,
		DELETE
	};
	Interaction draw(bool disableMoveUp, bool disableMoveDown, const char* ID = "", float buttonHeight = 0.0);
};

namespace UpDownButtons{
	enum class Interaction{
		NONE,
		UP,
		DOWN
	};
	Interaction draw(const char* ID = "", float butonSize = 0.0, bool disableUp = false, bool disableDown = false);
};

bool nextButton(const char* ID = "", float buttonSize = 0.0, bool withStop = false, ImDrawFlags drawFlags = ImDrawFlags_None);
bool previousButton(const char* ID = "", float buttonSize = 0.0, bool withStop = false, ImDrawFlags drawFlags = ImDrawFlags_None);

//—————————————————————————————————————
//			Background Text
//—————————————————————————————————————

void backgroundText(const char* text);
void backgroundText(const char* text, ImVec2 size);
void backgroundText(const char* text, ImVec4 backgroundColor);
void backgroundText(const char* text, ImVec2 size, ImVec4 backgroundColor);
void backgroundText(const char* text, ImVec4 backgroundColor, ImVec4 textColor);
void backgroundText(const char* text, ImVec2 size, ImVec4 backgroundColor, ImVec4 textColor, ImDrawFlags drawFlags = ImDrawFlags_RoundCornersAll);

bool textInputCustom(const char* ID, char* buffer, size_t bufferSize, ImVec2 size, ImGuiInputTextFlags flags);

void scrollingTextWithBackground(const char* ID, const char* text, ImVec2 size, ImVec4 backgroundColor, bool lock = false, float pausetime = 2.0, float velocity = 2.0);
void scrollingText(const char* ID, const char* text, float width, bool lock = false, float pauseTime = 2.0, float velocity = 2.0);


float verticalSeparator(float width, bool drawLine = true, bool allowMoving = true);
void verticalSeparatorNonResizeable(float width, float height);

void centeredText(const char* string, ImVec2 size);


bool customRoundedButton(const char* string, ImVec2 size, float rounding, ImDrawFlags whichCornersRounded);



// A group drawn on a background with an outline; one at a time (its state is global), never nested
void startFrame(ImVec4 backgroundColor, float outlineWidth, ImVec4 outlineColor, ImVec2 outerSize = ImVec2(0,0), ImDrawFlags drawFlags = ImDrawFlags_RoundCornersAll);
void endFrame();



enum class TextAlignement{
	LEFT_TOP,
	LEFT_MIDDLE,
	LEFT_BOTTOM,
	MIDDLE_TOP,
	MIDDLE_MIDDLE,
	MIDDLE_BOTTOM,
	RIGHT_TOP,
	RIGHT_MIDDLE,
	RIGHT_BOTTOM
};

void textAligned(const char* txt, ImVec2 position, TextAlignement alignement, ImVec2 minBounding = ImVec2(FLT_MIN, FLT_MIN), ImVec2 maxBounding = ImVec2(FLT_MAX, FLT_MAX));

void textAlignedBackground(const char* txt,
						   ImVec2 position,
						   TextAlignement alignement,
						   ImVec4 backgroundColor,
						   ImVec2 padding = ImGui::GetStyle().FramePadding,
						   float rounding = ImGui::GetStyle().FrameRounding,
						   ImDrawFlags drawFlags = ImDrawFlags_RoundCornersAll,
						   bool restrictToBounds = false,
						   ImVec2 minBounding = ImVec2(FLT_MIN, FLT_MIN),
						   ImVec2 maxBounding = ImVec2(FLT_MAX, FLT_MAX));

bool customButton(const char* txt, ImVec2 size, ImVec4 color, float rounding, ImDrawFlags drawFlags);



// A canvas with its own coordinates: dragged with the left or middle mouse button to pan, scrolled to zoom about the
// mouse. Between begin() (nullptr: nothing to draw, do not call end()) and end(), draw in canvas coordinates with the
// helpers or on drawing with canvasToScreen().
class ImGuiCanvas{
public:

	//screen space
	ImVec2 offset = ImVec2(0.0f, 0.0f);
	ImVec2 frameMin, frameMax, frameSize;

	float scaling = 1.0;
	bool showLabels = true; // drawLabel draws nothing when false (a "labels" view toggle)
	bool invertY = false; // When true: +X points right, +Y points UP (Cartesian coordinates)
	bool enablePan = true;
	bool panWithLeftMouse = true;
	bool panWithMiddleMouse = true;

	//canvas space
	ImVec2 canvasMin, canvasMax, canvasSize;

	ImDrawList* drawing = nullptr;

	ImVec2 canvasToScreen(ImVec2 in);
	ImVec2 screenToCanvas(ImVec2 in);

	ImVec2 screenSizeToCanvasSize(ImVec2 in);
	ImVec2 canvasSizeToScreenSize(ImVec2 in);
	float screenSizeToCanvasSize(float in);
	float canvasSizeToScreenSize(float in);

	void resetView(ImVec2 targetCenter = ImVec2(0.0f, 0.0f), float targetScaling = 100.0f);

	ImDrawList* begin(const char* id, ImVec2 size);
	void end();

	void drawGrid(float lineSpacing, uint32_t backgroundColor, uint32_t lineColor);
	void drawMeterGrid(float lineSpacingMeters, uint32_t backgroundColor, uint32_t gridColor, uint32_t axisColor);

	// Meter rulers along the bottom (X) and left (Y) edges of the frame, drawn after the scene so nothing hides them.
	// The label step is the smallest 1-2-5 multiple of the grid spacing that keeps neighbouring labels apart at the
	// current zoom. Returns the width of the left ruler, so overlays can start to its right.
	float drawMeterRulers(float lineSpacingMeters, ImU32 bandColor = 0xD0141414, ImU32 textColor = 0xFFA0A0A0, ImU32 tickColor = 0xFF606060);

	// Text on a dark backing, so a label stays readable over grid lines, paths and footprints (backingColor 0: none).
	// Every name, number and badge on a canvas goes through here, so showLabels hides them all at once
	void drawLabel(ImVec2 screenPos, ImU32 textColor, const char* text, ImU32 backingColor = 0xB0101010);

	void drawDatum(float axisLengthMeters = 1.0f, ImU32 colorX = 0xFF4444FF, ImU32 colorY = 0xFF44FF44, ImU32 centerColor = 0xFFFFFFFF);

	void rectFilled(ImVec2 center, ImVec2 size, float angle_rad, ImU32 color);
	void triangleFilled(ImVec2 center, ImVec2 size, float angle_rad, ImU32 color);
	void circleFilled(ImVec2 center, float size, ImU32 color);
	void arrow(ImVec2 from, ImVec2 to, ImU32 color, float thickness, bool scaleArrow = true);

	bool isDoubleClicked(ImVec2& canvasClickPos, ImGuiMouseButton button = ImGuiMouseButton_Left);

	// A button at point (canvas coordinates) that moves the point when dragged; true when it moved this frame
	bool dragHandle(const char* id, ImVec2& point, float handleSize);

};

}
