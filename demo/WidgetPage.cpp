// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// lampe_demo's widget page. Each section names the Lampe calls it shows; the state of the page lives in this file.

#include "WidgetPage.hpp"

#include <Lampe/Colors.hpp>
#include <Lampe/CustomWidgets.hpp>
#include <Lampe/FileDialog.hpp>
#include <Lampe/HelpMarker.hpp>
#include <Lampe/KeyboardShortcut.hpp>
#include <Lampe/ProblemLine.hpp>
#include <Lampe/ReorderableList.hpp>

// stb_image_write's HDR path uses sprintf, which macOS's SDK marks deprecated; the demo writes PNG only
#if defined(__clang__)
	#pragma clang diagnostic push
	#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#if defined(__clang__)
	#pragma clang diagnostic pop
#endif

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Demo {

namespace {

	struct PageState {
		// buttons
		bool disableButtons = false;
		bool repeatButtons = false;
		std::string lastButton = "(none)";
		// toggle and progress
		std::unique_ptr<Lampe::ToggleSwitch> toggle;   // its constructor reads ImGui's time: made in the first frame
		bool toggleValue = true;
		float progress = 0.6f;
		// text input
		char textBuffer[64] = "Edit me";
		std::string lastTextCommit = "(none)";
		// separators
		float leftColumnWidth = 220.0f;
		// shortcut
		Lampe::KeyboardShortcut shortcut{ImGuiKey_K, Lampe::KeyboardShortcut::Modifier::CTRL_CMD};
		int shortcutCount = 0;
		// file dialogs
		std::string fileResult = "(none)";
		// reorderable list
		std::vector<std::string> listItems{"Alpha", "Bravo", "Charlie", "Delta", "Echo", "Foxtrot"};
		std::string listSelection = "(none)";
		// canvas
		Lampe::ImGuiCanvas canvas;
		bool canvasViewReset = false;
		ImVec2 handlePoint{1.5f, 1.0f};
		// problem line
		std::string problems = "Point 2 is past the end of the curve\nThe speed exceeds 2.5 m/s at 10.000 s\nThe acceleration exceeds 1.0 m/s² at 12.500 s";
	};

	PageState& state(){
		static PageState s;
		return s;
	}

	void note(const char* text){
		ImGui::SameLine();
		ImGui::TextDisabled("%s", text);
	}

	void sectionAssets(const WidgetPageAssets& assets){
		ImGui::SeparatorText("Font, texture, colours: loadFont, loadTexture, Colors");

		if(assets.font){
			ImGui::PushFont(assets.font);
			ImGui::Text("Roboto through Lampe::loadFont: the quick brown fox, 0123456789");
			ImGui::PopFont();
		}
		else ImGui::TextColored(Lampe::Colors::red, "No font loaded (%s)", assets.fontPath.c_str());
		ImGui::TextDisabled("%s", assets.fontPath.c_str());

		if(assets.texture.id != 0){
			float side = ImGui::GetFrameHeight() * 3.0f;
			ImGui::Image(assets.texture.imguiId(), ImVec2(side, side));
			ImGui::SameLine();
			ImGui::Text("%d x %d texture\n%s", assets.texture.width, assets.texture.height, assets.imagePath.c_str());
		}
		else ImGui::TextColored(Lampe::Colors::red, "No texture loaded (%s)", assets.imagePath.c_str());

		const std::pair<const char*, const ImVec4*> colors[] = {
			{"white", &Lampe::Colors::white}, {"transparentWhite", &Lampe::Colors::transparentWhite},
			{"gray", &Lampe::Colors::gray}, {"darkGray", &Lampe::Colors::darkGray},
			{"veryDarkGray", &Lampe::Colors::veryDarkGray}, {"almostBlack", &Lampe::Colors::almostBlack},
			{"black", &Lampe::Colors::black}, {"blue", &Lampe::Colors::blue},
			{"green", &Lampe::Colors::green}, {"darkGreen", &Lampe::Colors::darkGreen},
			{"yellow", &Lampe::Colors::yellow}, {"darkYellow", &Lampe::Colors::darkYellow},
			{"orange", &Lampe::Colors::orange}, {"red", &Lampe::Colors::red},
			{"darkRed", &Lampe::Colors::darkRed}, {"transparent", &Lampe::Colors::transparent},
		};
		// the swatches' IDs are the colour names: their own ID scope keeps them apart from backgroundText("green")
		ImGui::PushID("swatches");
		int i = 0;
		for(const auto& [name, color] : colors){
			if(i++ % 8 != 0) ImGui::SameLine();
			ImGui::ColorButton(name, *color, ImGuiColorEditFlags_AlphaPreviewHalf);
		}
		ImGui::PopID();
	}

	void sectionButtons(){
		PageState& s = state();
		ImGui::SeparatorText("Pictogram buttons");
		ImGui::Checkbox("Disabled", &s.disableButtons);
		ImGui::SameLine();
		ImGui::Checkbox("Repeat mode", &s.repeatButtons);
		note("(fix (a): in repeat mode the pictograms stay white)");

		ImGui::BeginDisabled(s.disableButtons);
		ImGui::PushButtonRepeat(s.repeatButtons);
		auto pressed = [&](bool p, const char* name){ if(p) s.lastButton = name; ImGui::SameLine(); };
		pressed(Lampe::buttonCross("##cross"), "buttonCross");
		pressed(Lampe::buttonPlay("##play"), "buttonPlay");
		pressed(Lampe::buttonPause("##pause"), "buttonPause");
		pressed(Lampe::buttonStop("##stop"), "buttonStop");
		pressed(Lampe::buttonSTOP("##STOP"), "buttonSTOP");
		pressed(Lampe::buttonArrowLeft("##arrowLeft"), "buttonArrowLeft");
		pressed(Lampe::buttonArrowRight("##arrowRight"), "buttonArrowRight");
		pressed(Lampe::buttonArrowLeftStop("##arrowLeftStop"), "buttonArrowLeftStop");
		pressed(Lampe::buttonArrowRightStop("##arrowRightStop"), "buttonArrowRightStop");
		pressed(Lampe::buttonArrowDownStop("##arrowDownStop"), "buttonArrowDownStop");
		ImGui::NewLine();

		pressed(Lampe::previousButton("##previousStop", 0.0f, true, ImDrawFlags_RoundCornersLeft), "previousButton with stop");
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() - ImGui::GetStyle().ItemSpacing.x + 1.0f);
		pressed(Lampe::previousButton("##previous", 0.0f, false, ImDrawFlags_RoundCornersNone), "previousButton");
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() - ImGui::GetStyle().ItemSpacing.x + 1.0f);
		pressed(Lampe::nextButton("##next", 0.0f, false, ImDrawFlags_RoundCornersNone), "nextButton");
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() - ImGui::GetStyle().ItemSpacing.x + 1.0f);
		pressed(Lampe::nextButton("##nextStop", 0.0f, true, ImDrawFlags_RoundCornersRight), "nextButton with stop");
		ImGui::NewLine();

		switch(Lampe::ListManagerWidget::draw(false, false, "##listManager", ImGui::GetFrameHeight())){
			case Lampe::ListManagerWidget::Interaction::DELETE:    s.lastButton = "ListManagerWidget delete"; break;
			case Lampe::ListManagerWidget::Interaction::MOVE_UP:   s.lastButton = "ListManagerWidget up"; break;
			case Lampe::ListManagerWidget::Interaction::MOVE_DOWN: s.lastButton = "ListManagerWidget down"; break;
			case Lampe::ListManagerWidget::Interaction::NONE: break;
		}
		ImGui::SameLine();
		switch(Lampe::UpDownButtons::draw("##upDown", ImGui::GetFrameHeight() * 0.75f)){
			case Lampe::UpDownButtons::Interaction::UP:   s.lastButton = "UpDownButtons up"; break;
			case Lampe::UpDownButtons::Interaction::DOWN: s.lastButton = "UpDownButtons down"; break;
			case Lampe::UpDownButtons::Interaction::NONE: break;
		}
		ImGui::SameLine();
		if(Lampe::customRoundedButton("customRoundedButton", ImVec2(ImGui::CalcTextSize("customRoundedButton").x + ImGui::GetFrameHeight() * 2.0f, ImGui::GetFrameHeight()),
		                              ImGui::GetFrameHeight() * 0.5f, ImDrawFlags_RoundCornersAll)) s.lastButton = "customRoundedButton";
		ImGui::SameLine();
		if(Lampe::customButton("customButton", ImVec2(0, 0), Lampe::Colors::darkGreen, ImGui::GetStyle().FrameRounding,
		                       ImDrawFlags_RoundCornersAll)) s.lastButton = "customButton";
		ImGui::PopButtonRepeat();
		ImGui::EndDisabled();

		ImGui::Text("Last pressed: %s", s.lastButton.c_str());
	}

	void sectionToggleAndProgress(){
		PageState& s = state();
		ImGui::SeparatorText("ToggleSwitch, verticalProgressBar");
		if(!s.toggle) s.toggle = std::make_unique<Lampe::ToggleSwitch>();
		float h = ImGui::GetFrameHeight();
		if(s.toggle->draw("##toggle", s.toggleValue, "On", "Off", ImVec2(h * 3.0f, h * 2.0f))) s.toggleValue = !s.toggleValue;
		ImGui::SameLine();
		Lampe::verticalProgressBar(s.progress, ImVec2(h * 0.75f, h * 2.0f));
		ImGui::SameLine();
		ImGui::BeginGroup();
		ImGui::Text("Toggle: %s", s.toggleValue ? "On" : "Off");
		ImGui::SetNextItemWidth(h * 6.0f);
		ImGui::SliderFloat("##progress", &s.progress, 0.0f, 1.0f, "%.2f");
		ImGui::EndGroup();
	}

	void sectionText(){
		PageState& s = state();
		ImGui::SeparatorText("Text: backgroundText, centeredText, textInputCustom, scrollingText");
		float h = ImGui::GetFrameHeight();

		Lampe::backgroundText("backgroundText");
		ImGui::SameLine();
		Lampe::backgroundText("green", Lampe::Colors::green);
		ImGui::SameLine();
		Lampe::backgroundText("sized", ImVec2(h * 4.0f, h), Lampe::Colors::darkRed);
		ImGui::SameLine();
		Lampe::backgroundText("colours", Lampe::Colors::yellow, Lampe::Colors::black);

		Lampe::centeredText("centeredText in a box", ImVec2(h * 10.0f, h));
		ImGui::SameLine();
		if(Lampe::textInputCustom("##textInput", s.textBuffer, sizeof(s.textBuffer), ImVec2(h * 6.0f, h * 1.2f), ImGuiInputTextFlags_AutoSelectAll))
			s.lastTextCommit = s.textBuffer;
		ImGui::SameLine();
		ImGui::Text("Committed: %s", s.lastTextCommit.c_str());

		Lampe::scrollingTextWithBackground("##scrollBackground", "scrollingTextWithBackground: a text longer than its box scrolls, then pauses",
		                                   ImVec2(h * 8.0f, h), Lampe::Colors::veryDarkGray);
		ImGui::SameLine();
		Lampe::scrollingText("##scroll", "scrollingText: the same without a background, also longer than its width", h * 8.0f);
	}

	void sectionLayout(){
		PageState& s = state();
		ImGui::SeparatorText("verticalSeparator, verticalSeparatorNonResizeable, startFrame and endFrame");
		float h = ImGui::GetFrameHeight();

		ImGui::BeginChild("##separatorDemo", ImVec2(0, h * 3.0f), ImGuiChildFlags_Border);
		ImGui::BeginChild("##left", ImVec2(s.leftColumnWidth, 0));
		ImGui::TextWrapped("Left column: drag the line to resize it.");
		ImGui::EndChild();
		ImGui::SameLine();   // verticalSeparator measures the height left on the line it is called on
		s.leftColumnWidth += Lampe::verticalSeparator(h * 0.5f);
		if(s.leftColumnWidth < h * 3.0f) s.leftColumnWidth = h * 3.0f;
		ImGui::BeginChild("##right", ImVec2(0, 0));
		ImGui::Text("Right");
		Lampe::verticalSeparatorNonResizeable(h * 0.5f, h);
		ImGui::Text("fixed separator");
		ImGui::EndChild();
		ImGui::EndChild();

		Lampe::startFrame(Lampe::Colors::almostBlack, 1.0f, Lampe::Colors::gray, ImVec2(0, h * 2.5f));
		ImGui::Text("startFrame with only a height");
		ImGui::Text("(fix (d): the frame keeps its height)");
		Lampe::endFrame();
	}

	void sectionAlignedText(){
		ImGui::SeparatorText("textAligned, textAlignedBackground");
		float h = ImGui::GetFrameHeight();
		ImGui::Dummy(ImVec2(h * 16.0f, h * 4.0f));
		ImVec2 min = ImGui::GetItemRectMin();
		ImVec2 max = ImGui::GetItemRectMax();
		ImDrawList* drawing = ImGui::GetWindowDrawList();
		drawing->AddRect(min, max, ImGui::GetColorU32(ImGuiCol_Border));
		ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
		drawing->AddCircleFilled(center, 3.0f, ImGui::GetColorU32(ImGuiCol_PlotLinesHovered));

		Lampe::textAligned("RIGHT_BOTTOM", center, Lampe::TextAlignement::RIGHT_BOTTOM);
		Lampe::textAligned("LEFT_TOP", center, Lampe::TextAlignement::LEFT_TOP);
		Lampe::textAlignedBackground("RIGHT_TOP", ImVec2(max.x - 2.0f, min.y + 2.0f), Lampe::TextAlignement::RIGHT_TOP, Lampe::Colors::blue);
		// placed above the box, kept inside it by the bounds (fix (c): y clamps to minBounding.y)
		Lampe::textAligned("clamped into the box", ImVec2(min.x + 4.0f, min.y - h * 2.0f), Lampe::TextAlignement::LEFT_TOP, min, max);
		Lampe::textAlignedBackground("restricted", ImVec2(max.x + h * 4.0f, max.y), Lampe::TextAlignement::RIGHT_BOTTOM,
		                             Lampe::Colors::darkRed, ImGui::GetStyle().FramePadding, ImGui::GetStyle().FrameRounding,
		                             ImDrawFlags_RoundCornersAll, true, min, max);
	}

	void sectionHelpAndProblems(){
		PageState& s = state();
		ImGui::SeparatorText("beginHelpMarker, beginHelpTooltip, ProblemLine");
		if(Lampe::beginHelpMarker("(?)")){
			ImGui::TextWrapped("beginHelpMarker: a grey marker that opens this tooltip, twenty lines of text wide.");
			Lampe::endHelpMarker();
		}
		ImGui::SameLine();
		ImGui::Button("Hover me");
		if(ImGui::IsItemHovered() && Lampe::beginHelpTooltip()){
			ImGui::TextWrapped("beginHelpTooltip: the same tooltip on the app's own item.");
			Lampe::endHelpTooltip();
		}
		Lampe::ProblemLine::drawProblemLine("Refused: ", Lampe::ProblemLine::splitProblems(s.problems));
		ImGui::TextDisabled("(one line, cut to the width; hover it for the list)");
	}

	void sectionShortcutAndFiles(){
		PageState& s = state();
		ImGui::SeparatorText("KeyboardShortcut, FileDialog");
		if(s.shortcut.isTriggered()) s.shortcutCount++;
		ImGui::Text("Press %s: %d times", s.shortcut.getString(), s.shortcutCount);

		Lampe::FileDialog::FilePath path;
		if(ImGui::Button("Open...")){
			if(Lampe::FileDialog::load(path)) s.fileResult = path.path;
		}
		ImGui::SameLine();
		if(ImGui::Button("Open images...")){
			std::vector<Lampe::FileDialog::FilePath> paths;
			Lampe::FileDialog::FileTypeFilter filter("Images", "png,jpg,jpeg");
			if(Lampe::FileDialog::loadMultiple(paths, filter)) s.fileResult = std::to_string(paths.size()) + " files, first " + paths.front().path;
		}
		ImGui::SameLine();
		if(ImGui::Button("Save as...")){
			if(Lampe::FileDialog::save(path, "untitled.txt")) s.fileResult = path.path;
		}
		ImGui::SameLine();
		if(ImGui::Button("Folder...")){
			if(Lampe::FileDialog::openFolder(path)) s.fileResult = path.path;
		}
		ImGui::TextWrapped("Picked: %s", s.fileResult.c_str());
	}

	void sectionReorderableList(){
		PageState& s = state();
		ImGui::SeparatorText("ReorderableList");
		float itemHeight = ImGui::GetFrameHeight();
		float listHeight = (itemHeight + ImGui::GetStyle().ItemSpacing.y) * 4.0f;
		if(Lampe::ReorderableList::begin("##reorderable", ImVec2(ImGui::GetFrameHeight() * 12.0f, listHeight))){
			for(const std::string& item : s.listItems){
				if(Lampe::ReorderableList::beginItem(itemHeight)){
					if(Lampe::ReorderableList::isItemSelected()) s.listSelection = item;
					ImVec2 min = ImGui::GetItemRectMin();
					ImVec2 max = ImGui::GetItemRectMax();
					ImGui::GetWindowDrawList()->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg), ImGui::GetStyle().FrameRounding);
					ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetStyle().FramePadding.x);
					ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetStyle().FramePadding.y);
					ImGui::TextUnformatted(item.c_str());
					Lampe::ReorderableList::endItem();
				}
			}
			Lampe::ReorderableList::end();
		}
		int from, to;
		if(Lampe::ReorderableList::wasReordered(from, to)){
			std::string moved = s.listItems[from];
			s.listItems.erase(s.listItems.begin() + from);
			s.listItems.insert(s.listItems.begin() + to, moved);
		}
		ImGui::SameLine();
		ImGui::TextWrapped("Drag an item to move it (Escape cancels).\nSelected: %s", s.listSelection.c_str());
	}

	void sectionCanvas(){
		PageState& s = state();
		ImGui::SeparatorText("ImGuiCanvas");
		ImGui::Checkbox("Labels", &s.canvas.showLabels);
		ImGui::SameLine();
		ImGui::Checkbox("+Y up", &s.canvas.invertY);
		ImGui::SameLine();
		if(ImGui::Button("Reset view")) s.canvasViewReset = false;
		note("drag to pan, scroll to zoom, drag the handle");

		Lampe::ImGuiCanvas& canvas = s.canvas;
		float height = ImGui::GetFrameHeight() * 12.0f;
		ImGui::SetNextItemAllowOverlap();   // the handle, submitted after the canvas, takes the mouse over it
		if(ImDrawList* drawing = canvas.begin("##canvas", ImVec2(ImGui::GetContentRegionAvail().x, height))){
			if(!s.canvasViewReset){
				canvas.resetView(ImVec2(1.0f, 0.5f), 80.0f);
				s.canvasViewReset = true;
			}
			canvas.drawMeterGrid(0.5f, 0xFF1A1A1A, 0xFF303030, 0xFF606060);
			canvas.drawDatum(1.0f);
			canvas.rectFilled(ImVec2(2.5f, 0.5f), ImVec2(1.0f, 0.5f), 0.4f, ImColor(0.2f, 0.4f, 0.8f, 0.8f));
			canvas.triangleFilled(ImVec2(-1.0f, 1.0f), ImVec2(0.6f, 0.4f), 1.2f, ImColor(0.8f, 0.6f, 0.1f, 0.9f));
			canvas.circleFilled(ImVec2(-1.0f, -0.5f), 0.25f, ImColor(0.3f, 0.7f, 0.3f, 0.9f));
			canvas.arrow(ImVec2(0.0f, 0.0f), s.handlePoint, ImColor(0.9f, 0.9f, 0.9f, 1.0f), 0.04f);
			canvas.drawLabel(canvas.canvasToScreen(ImVec2(2.5f, 0.5f)), 0xFFFFFFFF, "rectFilled");
			canvas.drawMeterRulers(0.5f);
			canvas.end();
			(void)drawing;
			ImVec2 cursor = ImGui::GetCursorPos();
			canvas.dragHandle("##handle", s.handlePoint, ImGui::GetFrameHeight() * 0.5f);
			ImGui::SetCursorPos(cursor);
		}
		ImGui::Text("Handle at %.2f, %.2f; scale %.1f px per unit", s.handlePoint.x, s.handlePoint.y, canvas.scaling);
	}

}


bool writeTestImage(const char* path){
	const int side = 64, cell = 8;
	unsigned char pixels[side * side * 4];
	for(int y = 0; y < side; y++){
		for(int x = 0; x < side; x++){
			bool light = ((x / cell) + (y / cell)) % 2 == 0;
			unsigned char* p = &pixels[(y * side + x) * 4];
			p[0] = light ? 230 : (unsigned char)(40 + x * 3);
			p[1] = light ? 230 : 60;
			p[2] = light ? 230 : (unsigned char)(40 + y * 3);
			p[3] = 255;
		}
	}
	return stbi_write_png(path, side, side, 4, pixels, side * 4) != 0;
}


void drawWidgetPage(const WidgetPageAssets& assets){
	// first use: beside the App page, inside the main window (a window larger than it would get a window of its own)
	const ImGuiViewport* main = ImGui::GetMainViewport();
	float margin = ImGui::GetFontSize();
	ImVec2 pos(main->WorkPos.x + ImGui::GetFontSize() * 18.0f, main->WorkPos.y + margin);
	ImVec2 size(std::min(ImGui::GetFontSize() * 52.0f, main->WorkPos.x + main->WorkSize.x - pos.x - margin),
	            main->WorkSize.y - 2.0f * margin);
	ImGui::SetNextWindowPos(pos, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
	if(ImGui::Begin("Lampe Widgets")){
		sectionAssets(assets);
		sectionButtons();
		sectionToggleAndProgress();
		sectionText();
		sectionLayout();
		sectionAlignedText();
		sectionHelpAndProblems();
		sectionShortcutAndFiles();
		sectionReorderableList();
		sectionCanvas();
	}
	ImGui::End();
}

}
