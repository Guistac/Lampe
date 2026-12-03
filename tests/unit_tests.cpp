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
//   Texture from pixels: updateTexture() refuses a null pointer, a size of zero or less, a stride that cannot hold a
//               row, an unknown layout and (with good arguments) a missing OpenGL context, each with its log line,
//               the texture left as it was; freeTexture() outside run() only zeroes; bytesPerPixel(); the unpack
//               plan (Detail::planUnpack, src/Texture_Private.hpp): the alignment and row length for each stride,
//               and the rows packed when neither can say it.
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

#include "Texture_Private.hpp"   // Lampe's src/: the unpack plan

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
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

	void testTextureFromPixels(){
		g_test = "Texture from pixels";
		using Lampe::PixelLayout;
		int errors = 0;
		std::string lastMessage;
		Lampe::setLogFunction([&](Lampe::LogLevel level, const char* message){
			if(level == Lampe::LogLevel::Error) errors++;
			lastMessage = message;
		});
		HeadlessImGui imgui;
		unsigned char pixels[64] = {};

		// a value that must stay as it was after each refusal
		Lampe::Texture texture;
		texture.width = 7;
		texture.height = 5;
		texture.layout = PixelLayout::RGB24;
		auto unchanged = [&]{
			return texture.width == 7 && texture.height == 5 && texture.id == 0 && texture.serial == 0 && texture.layout == PixelLayout::RGB24;
		};
		auto refused = [&](const void* data, int width, int height, int stride, PixelLayout layout, const char* expected, int line){
			int errorsBefore = errors;
			lastMessage.clear();
			bool result = Lampe::updateTexture(texture, data, width, height, stride, layout);
			check(!result, "updateTexture refused", line);
			check(errors == errorsBefore + 1, "one error logged", line);
			checkEqual(lastMessage, expected, line);
			check(unchanged(), "texture left as it was", line);
		};

		refused(nullptr, 4, 4, 4, PixelLayout::Gray8, "Texture not updated: no pixels (a null pointer)", __LINE__);
		refused(pixels, 0, 4, 4, PixelLayout::Gray8, "Texture not updated: a size of 0 x 4 pixels", __LINE__);
		refused(pixels, 4, 0, 4, PixelLayout::Gray8, "Texture not updated: a size of 4 x 0 pixels", __LINE__);
		refused(pixels, -3, 4, 4, PixelLayout::RGBA32, "Texture not updated: a size of -3 x 4 pixels", __LINE__);
		refused(pixels, 4, -1, 16, PixelLayout::RGBA32, "Texture not updated: a size of 4 x -1 pixels", __LINE__);
		refused(pixels, 5, 2, 14, PixelLayout::RGB24,
		        "Texture not updated: a stride of 14 bytes cannot hold a row of 15 bytes (5 pixels times 3)", __LINE__);
		refused(pixels, 333, 2, 0, PixelLayout::Gray8,
		        "Texture not updated: a stride of 0 bytes cannot hold a row of 333 bytes (333 pixels times 1)", __LINE__);
		refused(pixels, 4, 4, -16, PixelLayout::RGBA32,
		        "Texture not updated: a stride of -16 bytes cannot hold a row of 16 bytes (4 pixels times 4)", __LINE__);
		refused(pixels, 4, 4, 16, (PixelLayout)7, "Texture not updated: an unknown pixel layout (7)", __LINE__);
		refused(pixels, 1 << 30, 1, INT32_MAX, PixelLayout::RGBA32, "Texture not updated: a row of 4294967296 bytes, beyond 2^31", __LINE__);
		refused(pixels, 1024, 1 << 20, 4096, PixelLayout::RGBA32,
		        "Texture not updated: a picture of 4294967296 bytes, beyond 2^31", __LINE__);
		// good arguments, no OpenGL context: run() is not running
		refused(pixels, 4, 4, 4, PixelLayout::Gray8,
		        "Texture not updated: no OpenGL context (call it while Lampe::run() runs)", __LINE__);
		CHECK(errors == 12);

		// freeTexture() outside run(): nothing Lampe knows, so the value is only zeroed, as often as it is called
		Lampe::Texture notMade;
		notMade.id = 42;
		notMade.serial = 3;
		notMade.width = 10;
		Lampe::freeTexture(notMade);
		CHECK(notMade.id == 0 && notMade.serial == 0 && notMade.width == 0);
		Lampe::freeTexture(notMade);
		CHECK(notMade.id == 0);
		CHECK(errors == 12);

		CHECK(Lampe::bytesPerPixel(PixelLayout::Gray8) == 1);
		CHECK(Lampe::bytesPerPixel(PixelLayout::RGB24) == 3);
		CHECK(Lampe::bytesPerPixel(PixelLayout::RGBA32) == 4);
		CHECK(Lampe::bytesPerPixel((PixelLayout)7) == 0);

		Lampe::setLogFunction(nullptr);
	}

	void testUnpackPlan(){
		g_test = "Unpack plan";
		using Lampe::PixelLayout;
		using Lampe::Detail::planUnpack;
		// the plan for a picture: rowBytes, alignment, rowLength, packRows; OpenGL then steps
		// roundUp(max(rowLength, width) * bytesPerPixel, alignment) bytes from row to row, which must be the stride
		auto plan = [](int width, int stride, PixelLayout layout){
			Lampe::Detail::UnpackPlan p = planUnpack(width, 10, stride, layout);
			char text[96];
			std::snprintf(text, sizeof(text), "%s row %d align %d length %d%s", p.refusal.empty() ? "ok" : p.refusal.c_str(),
			              p.rowBytes, p.alignment, p.rowLength, p.packRows ? " packed" : "");
			return std::string(text);
		};
		// tight rows: the largest alignment that the row is a multiple of
		CHECK_EQUAL(plan(333, 333, PixelLayout::Gray8), "ok row 333 align 1 length 0");     // 333 grey bytes: odd
		CHECK_EQUAL(plan(334, 334, PixelLayout::Gray8), "ok row 334 align 2 length 0");
		CHECK_EQUAL(plan(64, 64, PixelLayout::Gray8), "ok row 64 align 8 length 0");
		CHECK_EQUAL(plan(5, 15, PixelLayout::RGB24), "ok row 15 align 1 length 0");
		CHECK_EQUAL(plan(4, 12, PixelLayout::RGB24), "ok row 12 align 4 length 0");
		CHECK_EQUAL(plan(63, 252, PixelLayout::RGBA32), "ok row 252 align 4 length 0");
		CHECK_EQUAL(plan(64, 256, PixelLayout::RGBA32), "ok row 256 align 8 length 0");
		// a stride the alignment alone reaches from the row
		CHECK_EQUAL(plan(333, 336, PixelLayout::Gray8), "ok row 333 align 8 length 0");
		CHECK_EQUAL(plan(333, 334, PixelLayout::Gray8), "ok row 333 align 2 length 0");
		CHECK_EQUAL(plan(5, 16, PixelLayout::RGB24), "ok row 15 align 8 length 0");
		CHECK_EQUAL(plan(63, 256, PixelLayout::RGBA32), "ok row 252 align 8 length 0");
		// a longer row length: 340 grey bytes; 6 RGB pixels (18 bytes) rounded to 4 give 20; 70 RGBA pixels are 280
		CHECK_EQUAL(plan(333, 340, PixelLayout::Gray8), "ok row 333 align 4 length 340");
		CHECK_EQUAL(plan(333, 341, PixelLayout::Gray8), "ok row 333 align 1 length 341");
		CHECK_EQUAL(plan(5, 20, PixelLayout::RGB24), "ok row 15 align 4 length 6");
		CHECK_EQUAL(plan(5, 24, PixelLayout::RGB24), "ok row 15 align 8 length 8");
		CHECK_EQUAL(plan(63, 280, PixelLayout::RGBA32), "ok row 252 align 8 length 70");
		CHECK_EQUAL(plan(63, 276, PixelLayout::RGBA32), "ok row 252 align 4 length 69");
		// neither: an RGB stride of 19 (6 pixels are 18, 7 are 21; 18 rounds to 18, 20 or 24) and the demo's 101 RGB
		// pixels in 305 bytes; an RGBA stride that is not a multiple of 4 past the alignment
		CHECK_EQUAL(plan(5, 19, PixelLayout::RGB24), "ok row 15 align 1 length 0 packed");
		CHECK_EQUAL(plan(101, 305, PixelLayout::RGB24), "ok row 303 align 1 length 0 packed");
		CHECK_EQUAL(plan(63, 258, PixelLayout::RGBA32), "ok row 252 align 1 length 0 packed");
		// a grey row is never packed: any stride is a row length with alignment 1
		std::string packedGray;
		for(int stride = 333; stride < 400; stride++) if(planUnpack(333, 10, stride, PixelLayout::Gray8).packRows) packedGray += std::to_string(stride) + " ";
		CHECK_EQUAL(packedGray, "");
		// every plan that is not packed steps exactly the stride, for every width and stride up to 40 pixels
		std::string wrong;
		for(PixelLayout layout : {PixelLayout::Gray8, PixelLayout::RGB24, PixelLayout::RGBA32}){
			int bytes = Lampe::bytesPerPixel(layout);
			for(int width = 1; width <= 40; width++){
				for(int stride = width * bytes; stride <= width * bytes + 40; stride++){
					Lampe::Detail::UnpackPlan p = planUnpack(width, 3, stride, layout);
					if(!p.refusal.empty() || p.rowBytes != width * bytes){ wrong += "refused "; continue; }
					if(p.packRows) continue;
					int length = p.rowLength == 0 ? width : p.rowLength;
					int step = (length * bytes + p.alignment - 1) / p.alignment * p.alignment;
					if(step != stride || length < width) wrong += std::to_string(width) + "/" + std::to_string(stride) + " ";
				}
			}
		}
		CHECK_EQUAL(wrong, "");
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
	testTextureFromPixels();
	testUnpackPlan();
	testCustomWidgetFixes();
	std::printf("lampe_unit: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures == 0 ? 0 : 1;
}
