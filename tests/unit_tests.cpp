// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// lampe_unit: Lampe's unit tests. They run Dear ImGui without a window or OpenGL (a context, a built font atlas, a
// display size, frames with no rendering), so they need no display. Each test makes its own ImGui context.
//
//   KeyboardShortcut: the modifiers must match exactly; Cmd on macOS (ImGui's swap); getString().
//   ProblemLine: the split into problems; the clipped line (the suffix, the "...", a UTF-8 boundary), with the cases
//               of Stacato's tests/test_spline.cpp that were not here (the count, nothing fits, every width).
//   FileDialog: FilePath::set refuses a path that does not fit (fix (e)) and finds the file and extension;
//               FileTypeFilter cuts a text that does not fit.
//   Font, Texture: loadFont() refuses outside onStart, loadTexture() without an OpenGL context, each with an error.
//   CustomWidgets: the fixes of this build, read from the draw list and the items: (a) a pictogram stays white in
//               repeat mode, (b) the arrow buttons draw an arrow at size 0, (c) textAligned clamps y with
//               minBounding.y, (d) startFrame keeps a height given alone, (f) ImGuiCanvas::dragHandle sits on its
//               point in a scrolled window, (g) scrollingText's item takes its ID argument, not its text.
// Exit code: 0 when every check passed, 1 otherwise; each failure is printed with its line.

#include <Lampe/CustomWidgets.hpp>
#include <Lampe/FileDialog.hpp>
#include <Lampe/Font.hpp>
#include <Lampe/KeyboardShortcut.hpp>
#include <Lampe/Log.hpp>
#include <Lampe/ProblemLine.hpp>
#include <Lampe/Texture.hpp>

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace {

	int g_checks = 0;
	int g_failures = 0;
	const char* g_test = "";

	#define CHECK(condition) check((condition), #condition, __LINE__)
	void check(bool condition, const char* text, int line){
		g_checks++;
		if(condition) return;
		g_failures++;
		std::printf("FAIL %s, line %d: %s\n", g_test, line, text);
	}

	void checkEqual(const std::string& actual, const std::string& expected, int line){
		g_checks++;
		if(actual == expected) return;
		g_failures++;
		std::printf("FAIL %s, line %d: \"%s\" != \"%s\"\n", g_test, line, actual.c_str(), expected.c_str());
	}
	#define CHECK_EQUAL(actual, expected) checkEqual((actual), (expected), __LINE__)

	// An ImGui context without a window: the default font built, an 800 x 600 display, no ini file.
	struct HeadlessImGui {
		explicit HeadlessImGui(bool macOSBehaviors = false){
			ImGui::CreateContext();
			ImGuiIO& io = ImGui::GetIO();
			io.IniFilename = nullptr;
			io.DisplaySize = ImVec2(800.0f, 600.0f);
			io.DeltaTime = 1.0f / 60.0f;
			io.ConfigMacOSXBehaviors = macOSBehaviors;
			unsigned char* pixels = nullptr;
			int width = 0, height = 0;
			io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
		}
		~HeadlessImGui(){ ImGui::DestroyContext(); }

		// One frame with one window covering the display; body runs inside it
		void frame(const std::function<void()>& body){
			ImGui::NewFrame();
			ImGui::SetNextWindowPos(ImVec2(0, 0));
			ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
			ImGui::Begin("test", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
			body();
			ImGui::End();
			ImGui::EndFrame();
		}

		void key(ImGuiKey key, bool down){ ImGui::GetIO().AddKeyEvent(key, down); }
	};

	// The vertices a draw call adds to the current window's draw list
	std::vector<ImDrawVert> verticesOf(const std::function<void()>& draw){
		ImDrawList* drawList = ImGui::GetWindowDrawList();
		int before = drawList->VtxBuffer.Size;
		draw();
		return std::vector<ImDrawVert>(drawList->VtxBuffer.Data + before, drawList->VtxBuffer.Data + drawList->VtxBuffer.Size);
	}

	using Shortcut = Lampe::KeyboardShortcut;
	using Mod = Lampe::KeyboardShortcut::Modifier;

	// Holds the modifiers from one frame, presses key in the next and returns which shortcuts trigger then
	std::vector<bool> triggeredBy(std::vector<ImGuiKey> modifiers, ImGuiKey key, std::vector<Shortcut> shortcuts, bool macOS = false){
		HeadlessImGui imgui(macOS);
		for(ImGuiKey modifier : modifiers) imgui.key(modifier, true);
		imgui.frame([]{});
		imgui.key(key, true);
		std::vector<bool> result;
		imgui.frame([&]{ for(Shortcut& shortcut : shortcuts) result.push_back(shortcut.isTriggered()); });
		return result;
	}

	void testKeyboardShortcut(){
		g_test = "KeyboardShortcut";
		Shortcut ctrlS(ImGuiKey_S);                                  // CTRL_CMD by default
		Shortcut ctrlShiftS(ImGuiKey_S, Mod::CTRL_CMD, Mod::SHIFT);
		Shortcut plainS(ImGuiKey_S, Mod::NONE);
		Shortcut altS(ImGuiKey_S, Mod::ALT);

		std::vector<bool> r = triggeredBy({ImGuiMod_Ctrl}, ImGuiKey_S, {ctrlS, ctrlShiftS, plainS, altS});
		CHECK(r[0] && !r[1] && !r[2] && !r[3]);

		r = triggeredBy({ImGuiMod_Ctrl, ImGuiMod_Shift}, ImGuiKey_S, {ctrlS, ctrlShiftS, plainS, altS});
		CHECK(!r[0] && r[1] && !r[2] && !r[3]);

		r = triggeredBy({}, ImGuiKey_S, {ctrlS, ctrlShiftS, plainS, altS});
		CHECK(!r[0] && !r[1] && r[2] && !r[3]);

		r = triggeredBy({ImGuiMod_Alt}, ImGuiKey_S, {ctrlS, ctrlShiftS, plainS, altS});
		CHECK(!r[0] && !r[1] && !r[2] && r[3]);

		// another key does not trigger it
		r = triggeredBy({ImGuiMod_Ctrl}, ImGuiKey_D, {ctrlS});
		CHECK(!r[0]);

		// macOS: the backend sends Cmd as Super, ImGui swaps it to Ctrl, so Cmd+S triggers CTRL_CMD and Ctrl+S does not
		r = triggeredBy({ImGuiMod_Super}, ImGuiKey_S, {ctrlS}, true);
		CHECK(r[0]);
		r = triggeredBy({ImGuiMod_Ctrl}, ImGuiKey_S, {ctrlS}, true);
		CHECK(!r[0]);

		// held: true in the frame of the press only (until the key repeat starts)
		{
			HeadlessImGui imgui;
			Shortcut shortcut(ImGuiKey_S);
			imgui.key(ImGuiMod_Ctrl, true);
			imgui.frame([]{});
			imgui.key(ImGuiKey_S, true);
			bool first = false, second = true;
			imgui.frame([&]{ first = shortcut.isTriggered(); });
			imgui.frame([&]{ second = shortcut.isTriggered(); });
			CHECK(first && !second);
		}

	#if defined(__APPLE__)
		CHECK_EQUAL(std::string(ctrlShiftS.getString()), "Cmd Shift S");
	#else
		CHECK_EQUAL(std::string(ctrlShiftS.getString()), "Ctrl Shift S");
	#endif
		CHECK_EQUAL(std::string(altS.getString()), "Alt S");
		CHECK_EQUAL(std::string(Shortcut(ImGuiKey_F1, Mod::NONE).getString()), "???");
	}

	void testProblemLine(){
		g_test = "ProblemLine";
		using namespace Lampe::ProblemLine;
		std::vector<std::string> problems = splitProblems("first\n\nsecond\nthird\n");
		CHECK(problems.size() == 3);
		if(problems.size() == 3) CHECK(problems[0] == "first" && problems[1] == "second" && problems[2] == "third");
		CHECK(splitProblems("").empty());
		CHECK(splitProblems("\n\n").empty());
		// the last line kept without a trailing newline (Stacato's test_spline)
		problems = splitProblems("first\nsecond\n\nthird");
		CHECK(problems.size() == 3);
		if(problems.size() == 3) CHECK(problems[2] == "third");

		// one unit of width per byte
		auto bytes = [](const char* begin, const char* end){ return float(end - begin); };
		CHECK_EQUAL(clippedLine("P: ", {}, 100.0f, bytes), "");
		CHECK_EQUAL(clippedLine("P: ", {"abcdef"}, 100.0f, bytes), "P: abcdef");
		CHECK_EQUAL(clippedLine("P: ", {"abcdef", "x"}, 100.0f, bytes), "P: abcdef (+1 more)");
		// 18 wide: " (+1 more)" is 10 and "..." 3, so 5 bytes of "P: abcdef" stay
		CHECK_EQUAL(clippedLine("P: ", {"abcdef", "x"}, 18.0f, bytes), "P: ab... (+1 more)");
		// never inside a UTF-8 character: "m/s" then the two bytes of "²"; 4 bytes would split it
		CHECK_EQUAL(clippedLine("", {"m/s\xC2\xB2 too fast"}, 7.0f, bytes), "m/s...");

		// The cases of Stacato's test_spline (test_uniform_warnings_clipped_line) that the checks above lack:
		// the count of two or more others
		CHECK_EQUAL(clippedLine("P: ", {"abcdef", "x", "y"}, 100.0f, bytes), "P: abcdef (+2 more)");
		// a width too small for anything: "..." and the count stay
		CHECK_EQUAL(clippedLine("P: ", {"abcdef", "x"}, 5.0f, bytes), "... (+1 more)");
		// never inside a UTF-8 character at any width, the cut landing before, on and after "²" (bytes 14 and 15; the
		// sweep starts at 0, test_spline's at 20, where the cut no longer reaches it): the widths at which a lead byte
		// 0xC2 is not followed by its 0xB2
		std::string splitAt;
		for(float width = 0.0f; width < 100.0f; width += 1.0f){
			const std::string line = clippedLine("", {"limit 0.50 m/s\xC2\xB2 exceeded on X"}, width, bytes);
			for(size_t i = 0; i < line.size(); i++){
				if((unsigned char)line[i] != 0xC2) continue;
				if(i + 1 >= line.size() || (unsigned char)line[i + 1] != 0xB2) splitAt += std::to_string((int)width) + " ";
			}
		}
		CHECK_EQUAL(splitAt, "");
	}

	void testFileDialogPaths(){
		g_test = "FileDialog";
		using namespace Lampe::FileDialog;
		int errors = 0, warnings = 0;
		Lampe::setLogFunction([&](Lampe::LogLevel level, const char*){
			if(level == Lampe::LogLevel::Error) errors++;
			if(level == Lampe::LogLevel::Warning) warnings++;
		});

		FilePath path;
		CHECK(path.set("/home/user/show.file.txt"));
		CHECK_EQUAL(std::string(path.path), "/home/user/show.file.txt");
		CHECK(path.file != nullptr && std::string(path.file) == "show.file.txt");
		CHECK(path.extension != nullptr && std::string(path.extension) == "txt");

		CHECK(path.set("noslash"));
		CHECK(path.file == nullptr && path.extension == nullptr);

		// (e): 511 bytes fit, 512 do not: refused, empty, logged
		std::string fits(511, 'a');
		CHECK(path.set(fits.c_str()));
		CHECK(std::strlen(path.path) == 511);
		std::string tooLong(512, 'b');
		CHECK(!path.set(tooLong.c_str()));
		CHECK(path.path[0] == 0 && path.file == nullptr && path.extension == nullptr);
		CHECK(errors == 1);
		CHECK(!path.set(nullptr));

		FileTypeFilter filter(std::string(200, 'T').c_str(), "png,jpg");
		CHECK(std::strlen(filter.fileTypeString) == 127);
		CHECK_EQUAL(std::string(filter.extensionsString), "png,jpg");
		CHECK(warnings == 1);

		Lampe::setLogFunction(nullptr);
	}

	void testFontAndTextureRefusals(){
		g_test = "Font and Texture";
		int errors = 0;
		Lampe::setLogFunction([&](Lampe::LogLevel level, const char*){ if(level == Lampe::LogLevel::Error) errors++; });
		HeadlessImGui imgui;
		CHECK(Lampe::loadFont("any.ttf", 15.0f) == nullptr);   // not in onStart: run() is not running
		CHECK(errors == 1);
		Lampe::Texture texture;
		texture.width = 7;
		CHECK(!Lampe::loadTexture("any.png", texture));          // no OpenGL context
		CHECK(texture.width == 7 && texture.id == 0);           // left as it was
		CHECK(errors == 2);
		Lampe::setLogFunction(nullptr);
	}

	bool isWhite(ImU32 color){ return color == IM_COL32(255, 255, 255, 255); }
	bool isPictogramGray(ImU32 color){ return color == ImU32(ImColor(0.5f, 0.5f, 0.5f, 1.0f)); }

	void testCustomWidgetFixes(){
		g_test = "CustomWidgets";
		HeadlessImGui imgui;

		// (a) a play button in repeat mode (an item flag, not disabled) keeps a white pictogram; disabled, it is grey
		bool whiteInRepeat = false, grayInRepeat = false, grayWhenDisabled = false;
		imgui.frame([&]{
			ImGui::PushButtonRepeat(true);
			for(const ImDrawVert& v : verticesOf([]{ Lampe::buttonPlay("##play"); })){
				if(isWhite(v.col)) whiteInRepeat = true;
				if(isPictogramGray(v.col)) grayInRepeat = true;
			}
			ImGui::PopButtonRepeat();
			ImGui::BeginDisabled();
			for(const ImDrawVert& v : verticesOf([]{ Lampe::buttonPlay("##playDisabled"); }))
				if(isPictogramGray(v.col)) grayWhenDisabled = true;
			ImGui::EndDisabled();
		});
		CHECK(whiteInRepeat && !grayInRepeat);
		CHECK(grayWhenDisabled);

		// (b) at size 0 the arrows are arrows: the white pictogram is the head's height, 0.4 of the button (Stacato's
		// computed it from size 0 and filled the whole button white)
		float leftSpan = 0.0f, rightSpan = 0.0f;
		imgui.frame([&]{
			auto whiteSpan = [](const std::vector<ImDrawVert>& vertices){
				float minY = FLT_MAX, maxY = -FLT_MAX;
				for(const ImDrawVert& v : vertices) if(isWhite(v.col)){ minY = std::min(minY, v.pos.y); maxY = std::max(maxY, v.pos.y); }
				return maxY > minY ? maxY - minY : 0.0f;
			};
			leftSpan = whiteSpan(verticesOf([]{ Lampe::buttonArrowLeft("##left"); }));
			rightSpan = whiteSpan(verticesOf([]{ Lampe::buttonArrowRight("##right"); }));
		});
		float frameHeight = 0.0f;
		imgui.frame([&]{ frameHeight = ImGui::GetFrameHeight(); });
		CHECK(leftSpan > frameHeight * 0.3f && leftSpan < frameHeight * 0.6f);
		CHECK(rightSpan > frameHeight * 0.3f && rightSpan < frameHeight * 0.6f);

		// (c) a text placed at y 10 with a lower bound at y 100 (and x 0) is drawn from y 100 down
		float minY = FLT_MAX;
		imgui.frame([&]{
			for(const ImDrawVert& v : verticesOf([]{
				Lampe::textAligned("Hi", ImVec2(50.0f, 10.0f), Lampe::TextAlignement::LEFT_TOP, ImVec2(0.0f, 100.0f), ImVec2(800.0f, 600.0f));
			})) minY = std::min(minY, v.pos.y);
		});
		CHECK(minY >= 99.5f && minY < 100.0f + ImGui::GetFontSize());

		// (d) startFrame given only a height (100) is at least that high
		float frameBoxHeight = 0.0f;
		imgui.frame([&]{
			Lampe::startFrame(ImVec4(0, 0, 0, 1), 1.0f, ImVec4(1, 1, 1, 1), ImVec2(0.0f, 100.0f));
			ImGui::Text("x");
			Lampe::endFrame();
			frameBoxHeight = ImGui::GetItemRectSize().y;
		});
		CHECK(frameBoxHeight >= 99.5f);

		// (f) in a window scrolled by 100, the drag handle's button is centred on its point
		Lampe::ImGuiCanvas canvas;
		ImVec2 point(1.0f, 1.0f);
		float scroll = 0.0f;
		ImVec2 handleCenter, pointOnScreen;
		for(int frame = 0; frame < 3; frame++){
			imgui.frame([&]{
				if(frame == 1) ImGui::SetScrollY(100.0f);
				ImVec2 start = ImGui::GetCursorPos();
				if(canvas.begin("##canvas", ImVec2(400.0f, 300.0f))){
					canvas.end();
					canvas.dragHandle("##handle", point, 10.0f);
					handleCenter = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5f,
					                      (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f);
					pointOnScreen = canvas.canvasToScreen(point);
				}
				ImGui::SetCursorPos(ImVec2(start.x, start.y + 300.0f));
				ImGui::Dummy(ImVec2(1.0f, 2000.0f));   // content to scroll
				scroll = ImGui::GetScrollY();
			});
		}
		CHECK(scroll == 100.0f);
		CHECK(std::abs(handleCenter.x - pointOnScreen.x) < 0.5f && std::abs(handleCenter.y - pointOnScreen.y) < 0.5f);

		// (g) two scrolling texts with the same text and different IDs are two items, each with its own ID
		ImGuiID firstId = 0, secondId = 0, expectedFirst = 0, expectedSecond = 0;
		imgui.frame([&]{
			Lampe::scrollingText("##first", "the same text, longer than its box", 40.0f);
			firstId = ImGui::GetItemID();
			Lampe::scrollingText("##second", "the same text, longer than its box", 40.0f);
			secondId = ImGui::GetItemID();
			expectedFirst = ImGui::GetID("##first");
			expectedSecond = ImGui::GetID("##second");
		});
		CHECK(firstId != secondId);
		CHECK(firstId == expectedFirst && secondId == expectedSecond);
	}

}

int main(){
	testKeyboardShortcut();
	testProblemLine();
	testFileDialogPaths();
	testFontAndTextureRefusals();
	testCustomWidgetFixes();
	std::printf("lampe_unit: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures == 0 ? 0 : 1;
}
