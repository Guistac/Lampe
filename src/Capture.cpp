// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// The GUI capture for development (Capture.hpp, docs/GUI_CAPTURE.md, tools/gui_capture.sh). Ported from Stacato's
// src/AppBackend/Gui/GuiCapture.cpp (2026-11-18). What changed: in namespace Lampe::Capture; Lampe's log function in
// place of the Logger; the LAMPE_GUI_* variables; the dump's first line "# Lampe GUI capture"; the refusals name
// LAMPE_GUI_INPUT=1 and the application's guard instead of Stacato's simulation; the background window is a
// WindowSettings change made by run() (backgroundRequested) instead of GLFW hints; no pch.h, every include named.
//
// Three sources, all read in the one frame of a capture, on the main thread:
// - Items: ImGui's test engine hooks (IMGUI_ENABLE_TEST_ENGINE, PUBLIC on the imgui target). ImGui calls them for
//   every item with an ID while ImGuiContext::TestEngineHookItems is true, which this file sets for that frame.
// - Text: read back from the finished draw lists. Every glyph ImGui draws (ImGui widgets and custom drawing alike)
//   is a quad whose top-left UV is that glyph's place in the font atlas, so the quads give back the characters,
//   their position and colour. A glyph cut by ImGui's CPU clipping keeps its top-left UV but not its bottom-right
//   one, which marks the text as cut.
// - Pixels: glReadPixels from the back buffer after ImGui's render, before the swap (no screen-recording permission
//   needed).
//
// The four test engine hooks are defined in this file, in the global namespace, as ImGui requires. They sit in the
// same object file as the capture's frame calls, which run() uses, so a static link always finds them.

#include <Lampe/Capture.hpp>

#include "Capture_Private.hpp"
#include "Log_Private.hpp"

#include <glad/glad.h>
#include <imgui.h>
#include <imgui_internal.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
// stb_image_write's HDR path uses sprintf, which macOS's SDK marks deprecated; the capture writes PNG only
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#include <stb_image_write.h>
#pragma GCC diagnostic pop

#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace{

	struct Request{
		int seq = 0;
		std::string window;		// empty: the whole main window
		bool focus = false;		// bring `window` to the front (selects its dock tab) and wait a few frames
		bool png = true;
		enum class Dump{ None, Windows, Full } dump = Dump::Full;
		bool native = false;	// PNG in framebuffer pixels (Retina: 2x) instead of ImGui points
		bool outline = false;	// draw the reported item rectangles into the PNG
		bool clipped = false;	// also list items scrolled out of view
		bool text = true;		// list the drawn text
		std::vector<std::string> steps;	// scripted input, one "step=" line each, run before the capture
	};

	struct Item{
		ImGuiID id = 0;
		ImGuiWindow* window = nullptr;
		ImRect rect;
		ImRect clip;
		std::string label;
		ImGuiItemStatusFlags flags = 0;
		bool hasInfo = false;
		bool flagged = false;	// named by a check, drawn red in an outlined PNG
	};

	// One run of drawn text: glyphs on one line of one draw call, in drawing order
	struct TextRun{
		ImRect rect;
		std::string text;
		ImU32 color = 0;
		float size = 0;
		bool cutX = false;		// a glyph clipped at the left or right (ImGui's CPU clipping or the scissor rectangle)
		bool cutY = false;		// a glyph clipped at the top or bottom (often a row scrolled half out of view)
	};

	enum class State{ Idle, Focusing, Scripting, Armed };

	// Status flag of an item named by Capture::nameItem (a custom-drawn thing): its label is a name, not drawn text
	constexpr ImGuiItemStatusFlags namedOnlyFlag = 1 << 30;

	bool enabled = false;
	std::filesystem::path directory;
	std::string startedAt;
	int pollCountdown = 0;
	State state = State::Idle;
	int focusFramesLeft = 0;
	Request request;
	std::string requestNote;
	bool collecting = false;
	std::vector<Item> items;

	// Boxes whose text is cut on purpose (Capture::markClippedText), collected with the items
	struct ClippedArea{ ImGuiWindow* window = nullptr; ImRect rect; };
	std::vector<ClippedArea> clippedAreas;

	bool cutOnPurpose(const ImGuiWindow* w, const ImRect& r){
		for(const ClippedArea& a : clippedAreas) if(a.window == w && a.rect.Overlaps(r)) return true;
		return false;
	}

	constexpr int pollIntervalFrames = 10;
	constexpr int focusSettleFrames = 3;
	constexpr int warmUpFrames = 30;		// the docking layout settles over the first frames
	constexpr size_t maxItems = 20000;
	constexpr size_t maxRunsPerWindow = 600;

	std::string trim(const std::string& s){
		size_t b = s.find_first_not_of(" \t\r\n");
		if(b == std::string::npos) return {};
		size_t e = s.find_last_not_of(" \t\r\n");
		return s.substr(b, e - b + 1);
	}

	bool parseBool(const std::string& v){ return v == "1" || v == "true" || v == "yes" || v == "on"; }

	Request parseRequest(const std::filesystem::path& path){
		Request r;
		std::ifstream in(path);
		std::string line;
		while(std::getline(in, line)){
			size_t eq = line.find('=');
			if(eq == std::string::npos) continue;
			std::string key = trim(line.substr(0, eq));
			std::string value = trim(line.substr(eq + 1));
			if(key == "seq") r.seq = std::atoi(value.c_str());
			else if(key == "window") r.window = value;
			else if(key == "focus") r.focus = parseBool(value);
			else if(key == "png") r.png = parseBool(value);
			else if(key == "dump"){
				if(value == "0" || value == "none") r.dump = Request::Dump::None;
				else if(value == "windows") r.dump = Request::Dump::Windows;
				else r.dump = Request::Dump::Full;
			}
			else if(key == "pixels") r.native = (value == "native");
			else if(key == "outline") r.outline = parseBool(value);
			else if(key == "clipped") r.clipped = parseBool(value);
			else if(key == "text") r.text = parseBool(value);
			else if(key == "step" && !value.empty()) r.steps.push_back(value);
		}
		return r;
	}

	// The part of an ImGui label that is drawn: everything before "##"
	std::string visibleLabel(const std::string& label){
		size_t p = label.find("##");
		return p == std::string::npos ? label : label.substr(0, p);
	}

	// "StopAll", "play_to_end": an ID passed as a label (InvisibleButton, custom-drawn widgets), never drawn as text
	bool looksLikeIdentifier(const std::string& s){
		bool lowerThenUpper = false, underscore = false;
		for(size_t i = 0; i < s.size(); i++){
			unsigned char c = (unsigned char)s[i];
			if(!(std::isalnum(c) || c == '_')) return false;
			if(c == '_') underscore = true;
			if(i > 0 && std::isupper(c) && std::islower((unsigned char)s[i-1])) lowerThenUpper = true;
		}
		return lowerThenUpper || underscore;
	}

	std::string quoteText(const std::string& s, size_t maxLength = 60){
		if(s.empty()) return "(no label)";
		std::string out = "\"";
		size_t n = 0;
		for(char c : s){
			if(n++ >= maxLength){ out += "..."; break; }
			if(c == '"') out += "\\\"";
			else if(c == '\n') out += "\\n";
			else if((unsigned char)c < 0x20) out += '?';
			else out += c;
		}
		return out + "\"";
	}

	bool containsNoCase(const std::string& haystack, const std::string& needle){
		auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
			[](char a, char b){ return std::tolower((unsigned char)a) == std::tolower((unsigned char)b); });
		return it != haystack.end();
	}

	// Exact name, then the name before "##", then a case-insensitive substring; plain child windows (named
	// "Parent/Child_1234ABCD") last, by substring
	ImGuiWindow* findWindow(const std::string& name){
		// Active windows first (closed popups and windows not drawn this frame stay in the list), then any
		ImGuiContext& g = *GImGui;
		for(int pass = 0; pass < 2; pass++){
			ImGuiWindow* visible = nullptr;
			ImGuiWindow* partial = nullptr;
			ImGuiWindow* child = nullptr;
			for(ImGuiWindow* w : g.Windows){
				if(pass == 0 && !w->Active && !w->WasActive) continue;
				std::string n = w->Name;
				if(n == name) return w;
				bool plainChild = (w->Flags & ImGuiWindowFlags_ChildWindow) && !w->DockNode;
				if(!visible && !plainChild && visibleLabel(n) == name) visible = w;
				if(!partial && !plainChild && containsNoCase(n, name)) partial = w;
				if(!child && plainChild && containsNoCase(n, name)) child = w;
			}
			if(ImGuiWindow* w = visible ? visible : partial ? partial : child) return w;
		}
		return nullptr;
	}

	void focusWindow(ImGuiWindow* w){
		if(w->DockNode && w->DockNode->TabBar) w->DockNode->TabBar->NextSelectedTabId = w->TabId;
		ImGui::FocusWindow(w);
	}

	void arm(){
		items.clear();
		clippedAreas.clear();
		items.reserve(4096);
		collecting = true;
		GImGui->TestEngineHookItems = true;
		state = State::Armed;
	}

	void disarm(){
		collecting = false;
		GImGui->TestEngineHookItems = false;
		state = State::Idle;
	}

	bool isWindowShown(const ImGuiWindow* w){
		if(!w->Active || w->Hidden) return false;
		if(w->DockNode && !w->DockTabIsVisible) return false;
		return true;
	}

	bool isVisible(const Item& it){
		return it.hasInfo ? (it.flags & ImGuiItemStatusFlags_Visible) != 0 : it.rect.Overlaps(it.clip);
	}

	//------------------------------------------------------------------ text from the draw lists

	struct GlyphKey{
		uint32_t u, v;
		bool operator==(const GlyphKey& o) const { return u == o.u && v == o.v; }
	};
	struct GlyphKeyHash{ size_t operator()(const GlyphKey& k) const { return (size_t(k.u) << 1) ^ k.v; } };
	struct GlyphInfo{ const ImFont* font; const ImFontGlyph* glyph; };

	uint32_t bits(float f){ uint32_t b; std::memcpy(&b, &f, sizeof(b)); return b; }

	std::unordered_map<const ImDrawList*, std::vector<TextRun>> extractText(const ImDrawData* drawData){
		std::unordered_map<const ImDrawList*, std::vector<TextRun>> out;
		if(!drawData) return out;
		ImFontAtlas* atlas = ImGui::GetIO().Fonts;
		std::unordered_map<GlyphKey, GlyphInfo, GlyphKeyHash> glyphs;
		for(const ImFont* font : atlas->Fonts)
			for(const ImFontGlyph& gl : font->Glyphs)
				if(gl.Visible) glyphs.emplace(GlyphKey{bits(gl.U0), bits(gl.V0)}, GlyphInfo{font, &gl});

		for(int l = 0; l < drawData->CmdListsCount; l++){
			const ImDrawList* list = drawData->CmdLists[l];
			std::vector<TextRun>& runs = out[list];
			for(const ImDrawCmd& cmd : list->CmdBuffer){
				if(cmd.UserCallback || cmd.GetTexID() != atlas->TexID) continue;
				const ImDrawIdx* idx = list->IdxBuffer.Data + cmd.IdxOffset;
				const ImDrawVert* vtx = list->VtxBuffer.Data + cmd.VtxOffset;
				TextRun* run = nullptr;
				float runEndX = 0, runTop = 0;
				for(unsigned int i = 0; i + 2 < cmd.ElemCount; i += 3){
					const ImDrawVert& a = vtx[idx[i]];
					auto found = glyphs.find(GlyphKey{bits(a.uv.x), bits(a.uv.y)});
					if(found == glyphs.end()) continue;
					const ImDrawVert& b = vtx[idx[i + 1]];
					const ImDrawVert& c = vtx[idx[i + 2]];
					if(b.pos.y != a.pos.y || c.pos.x != b.pos.x) continue; // not a glyph quad's first triangle
					const ImFontGlyph& gl = *found->second.glyph;
					const ImFont* font = found->second.font;
					// CPU clipping moves the bottom-right UV in: the share of the glyph still drawn, per axis
					float keptU = gl.U1 != gl.U0 ? (c.uv.x - gl.U0) / (gl.U1 - gl.U0) : 1.0f;
					float keptV = gl.V1 != gl.V0 ? (c.uv.y - gl.V0) / (gl.V1 - gl.V0) : 1.0f;
					float scale;
					if(keptU > 0.999f && gl.X1 > gl.X0) scale = (c.pos.x - a.pos.x) / (gl.X1 - gl.X0);
					else if(keptV > 0.999f && gl.Y1 > gl.Y0) scale = (c.pos.y - a.pos.y) / (gl.Y1 - gl.Y0);
					else scale = run ? run->size / font->FontSize : 1.0f;
					float size = font->FontSize * scale;
					const ImFontGlyph* space = font->FindGlyphNoFallback(' ');
					float spaceAdvance = (space ? space->AdvanceX : font->FontSize * 0.25f) * scale;
					float originX = a.pos.x - gl.X0 * scale;
					float top = a.pos.y - gl.Y0 * scale;
					ImRect quad(a.pos, c.pos);
					ImRect clip(cmd.ClipRect.x, cmd.ClipRect.y, cmd.ClipRect.z, cmd.ClipRect.w);
					i += 3; // the quad's second triangle
					if(((a.col >> IM_COL32_A_SHIFT) & 0xFF) == 0) continue;
					if(!clip.Overlaps(quad)) continue; // scissored out entirely
					// Cut means a visible part is lost: more than the glyph's transparent padding (about 15 %)
					ImRect shown = quad; shown.ClipWithFull(clip);
					float shownW = quad.GetWidth() > 0 ? shown.GetWidth() / quad.GetWidth() : 1.0f;
					float shownH = quad.GetHeight() > 0 ? shown.GetHeight() / quad.GetHeight() : 1.0f;
					bool cutX = std::min(keptU, shownW) < 0.85f;
					bool cutY = std::min(keptV, shownH) < 0.85f;

					bool sameLine = run && std::fabs(top - runTop) < 0.3f * size && std::fabs(run->size - size) < 0.5f && run->color == a.col;
					float gap = originX - runEndX;
					if(!sameLine || gap < -0.5f * size || gap > 2.5f * spaceAdvance){
						if(runs.size() >= maxRunsPerWindow) break;
						runs.push_back(TextRun{});
						run = &runs.back();
						run->rect = quad;
						run->color = a.col;
						run->size = size;
						runTop = top;
					}else if(gap > 0.5f * spaceAdvance){
						run->text += ' ';
					}
					char utf8[5];
					run->text += ImTextCharToUtf8(utf8, gl.Codepoint);
					run->rect.Add(quad);
					run->cutX |= cutX;
					run->cutY |= cutY;
					runEndX = originX + gl.AdvanceX * scale;
				}
			}
		}
		// Not detected: text cut at a glyph boundary. ImGui does not draw a glyph that starts beyond the clip
		// rectangle, so nothing clipped is left behind; the pen's distance to the edge does not tell either
		// (measured 2026-11-18: complete labels end 0.5 to 3.6 points before their clip edge, cut ones 4 to 4.5).
		return out;
	}

	//------------------------------------------------------------------ PNG

	struct Image{
		int width = 0;
		int height = 0;
		std::vector<unsigned char> rgb;
		void set(int x, int y, unsigned char r, unsigned char g, unsigned char b){
			if(x < 0 || y < 0 || x >= width || y >= height) return;
			unsigned char* p = &rgb[(size_t(y) * width + x) * 3];
			p[0] = r; p[1] = g; p[2] = b;
		}
		void rect(int x0, int y0, int x1, int y1, unsigned char r, unsigned char g, unsigned char b){
			for(int x = x0; x <= x1; x++){ set(x, y0, r, g, b); set(x, y1, r, g, b); }
			for(int y = y0; y <= y1; y++){ set(x0, y, r, g, b); set(x1, y, r, g, b); }
		}
	};

	// Reads the crop rectangle (ImGui points, relative to the main viewport) from the back buffer, top row first
	bool readFramebuffer(const ImRect& crop, float scaleX, float scaleY, int framebufferHeight, Image& out){
		int px0 = (int)std::floor(crop.Min.x * scaleX);
		int px1 = (int)std::ceil(crop.Max.x * scaleX);
		int py0 = (int)std::floor(crop.Min.y * scaleY);
		int py1 = (int)std::ceil(crop.Max.y * scaleY);
		int w = px1 - px0, h = py1 - py0;
		if(w <= 0 || h <= 0) return false;
		std::vector<unsigned char> rgba(size_t(w) * h * 4);
		GLint previousReadFramebuffer = 0;
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFramebuffer);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
		glReadBuffer(GL_BACK);
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glReadPixels(px0, framebufferHeight - py1, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
		glBindFramebuffer(GL_READ_FRAMEBUFFER, previousReadFramebuffer);
		out.width = w;
		out.height = h;
		out.rgb.resize(size_t(w) * h * 3);
		for(int y = 0; y < h; y++){
			const unsigned char* src = &rgba[size_t(h - 1 - y) * w * 4]; // GL rows run bottom to top
			unsigned char* dst = &out.rgb[size_t(y) * w * 3];
			for(int x = 0; x < w; x++){ dst[x*3] = src[x*4]; dst[x*3+1] = src[x*4+1]; dst[x*3+2] = src[x*4+2]; }
		}
		return true;
	}

	// Framebuffer pixels down to ImGui points: a box filter for whole factors (Retina 2x), nearest otherwise
	Image downscale(const Image& in, float scaleX, float scaleY){
		Image out;
		out.width = std::max(1, (int)std::lround(in.width / scaleX));
		out.height = std::max(1, (int)std::lround(in.height / scaleY));
		out.rgb.resize(size_t(out.width) * out.height * 3);
		int fx = (int)std::lround(scaleX), fy = (int)std::lround(scaleY);
		bool whole = std::fabs(scaleX - fx) < 0.01f && std::fabs(scaleY - fy) < 0.01f && fx >= 1 && fy >= 1;
		for(int y = 0; y < out.height; y++){
			for(int x = 0; x < out.width; x++){
				unsigned char* dst = &out.rgb[(size_t(y) * out.width + x) * 3];
				if(whole){
					int sum[3] = {0, 0, 0}, n = 0;
					for(int dy = 0; dy < fy; dy++){
						int sy = y * fy + dy; if(sy >= in.height) break;
						for(int dx = 0; dx < fx; dx++){
							int sx = x * fx + dx; if(sx >= in.width) break;
							const unsigned char* s = &in.rgb[(size_t(sy) * in.width + sx) * 3];
							sum[0] += s[0]; sum[1] += s[1]; sum[2] += s[2]; n++;
						}
					}
					for(int c = 0; c < 3; c++) dst[c] = (unsigned char)(n ? sum[c] / n : 0);
				}else{
					int sx = std::min(in.width - 1, (int)(x * scaleX));
					int sy = std::min(in.height - 1, (int)(y * scaleY));
					const unsigned char* s = &in.rgb[(size_t(sy) * in.width + sx) * 3];
					dst[0] = s[0]; dst[1] = s[1]; dst[2] = s[2];
				}
			}
		}
		return out;
	}

	//------------------------------------------------------------------ layout dump and checks

	struct Checks{
		std::vector<std::string> lines;
		int clipX = 0, textCut = 0, labelCut = 0, overlap = 0, duplicateId = 0, offScreen = 0;
	};

	std::string flagText(const Item& it){
		std::string s;
		if(it.flags & ImGuiItemStatusFlags_Checkable) s += (it.flags & ImGuiItemStatusFlags_Checked) ? " [x]" : " [ ]";
		if(it.flags & ImGuiItemStatusFlags_Openable) s += (it.flags & ImGuiItemStatusFlags_Opened) ? " open" : " closed";
		if(it.flags & namedOnlyFlag) s += " named";
		if(it.flags & ImGuiItemStatusFlags_Inputable) s += " input";
		if(it.id == GImGui->ActiveId) s += " active";
		if(it.id == GImGui->HoveredIdPreviousFrame) s += " hovered";
		return s;
	}

	std::string colorText(ImU32 c){
		char b[16];
		std::snprintf(b, sizeof(b), "#%02X%02X%02X", (c >> IM_COL32_R_SHIFT) & 0xFF, (c >> IM_COL32_G_SHIFT) & 0xFF, (c >> IM_COL32_B_SHIFT) & 0xFF);
		return b;
	}

	class Dumper{
	public:
		Dumper(const Request& r, ImVec2 origin, float outScale) : req(r), origin(origin), outScale(outScale) {
			ImGuiContext& g = *GImGui;
			for(ImGuiWindow* w : g.Windows){ windowIds.insert(w->ID); windowIds.insert(w->MoveId); }
			defaultTextColor = ImGui::GetColorU32(ImGuiCol_Text);
		}

		std::string pt(ImVec2 p) const {
			char b[48]; std::snprintf(b, sizeof(b), "%d,%d", (int)std::lround((p.x - origin.x) * outScale), (int)std::lround((p.y - origin.y) * outScale)); return b;
		}
		std::string size(ImVec2 s) const {
			char b[48]; std::snprintf(b, sizeof(b), "%dx%d", (int)std::lround(s.x * outScale), (int)std::lround(s.y * outScale)); return b;
		}
		std::string len(float v) const { return std::to_string((int)std::lround(v * outScale)); }

		bool isWindowItem(const Item& it) const { return windowIds.count(it.id) != 0; }

		const std::vector<TextRun>* textOf(const ImGuiWindow* w) const {
			auto it = texts.find(w->DrawList);
			return it == texts.end() ? nullptr : &it->second;
		}

		void runChecks(const std::vector<ImGuiWindow*>& scope){
			std::unordered_set<ImGuiWindow*> inScope(scope.begin(), scope.end());
			auto add = [&](std::string s){ if(checks.lines.size() < 80) checks.lines.push_back(std::move(s)); };

			// Per window: the reported, visible, non-window items
			std::map<ImGuiWindow*, std::vector<Item*>> byWindow;
			for(Item& it : items){
				if(!it.window || !inScope.count(it.window) || isWindowItem(it) || !isVisible(it)) continue;
				byWindow[it.window].push_back(&it);
			}

			for(auto& [w, list] : byWindow){
				std::string wname = quoteText(w->Name);
				// CLIP-X: partly cut at the left or right edge of its clip rectangle (columns, child windows, the window)
				if(!w->ScrollbarX){
					for(Item* it : list){
						float cut = std::max(it->rect.Max.x - it->clip.Max.x, it->clip.Min.x - it->rect.Min.x);
						if(cut > 1.5f && it->rect.Max.x > it->clip.Min.x && it->rect.Min.x < it->clip.Max.x){
							checks.clipX++; it->flagged = true;
							add("CLIP-X " + quoteText(visibleLabel(it->label)) + " in " + wname + " at " + pt(it->rect.Min) + " " + size(it->rect.GetSize()) + ": " + len(cut) + " cut by the clip edge");
						}
					}
				}
				// LABEL-CUT: the label is wider than the item (ImGui clips it); ID-like labels are never drawn
				for(Item* it : list){
					std::string text = visibleLabel(it->label);
					if(text.empty() || looksLikeIdentifier(text) || (it->flags & namedOnlyFlag)) continue;
					float tw = ImGui::CalcTextSize(text.c_str(), nullptr, true).x;
					if(tw > it->rect.GetWidth() + 1.0f){
						checks.labelCut++; it->flagged = true;
						add("LABEL-CUT " + quoteText(text) + " in " + wname + ": text " + len(tw) + " wide, item " + len(it->rect.GetWidth()));
					}
				}
				// OVERLAP: two items cross without one containing the other
				size_t n = std::min<size_t>(list.size(), 2000);
				int reported = 0;
				for(size_t i = 0; i < n && reported < 10; i++){
					for(size_t j = i + 1; j < n && reported < 10; j++){
						const ImRect& a = list[i]->rect; const ImRect& b = list[j]->rect;
						float ix = std::min(a.Max.x, b.Max.x) - std::max(a.Min.x, b.Min.x);
						float iy = std::min(a.Max.y, b.Max.y) - std::max(a.Min.y, b.Min.y);
						if(ix <= 1.0f || iy <= 1.0f) continue;
						if(a.Contains(b) || b.Contains(a)) continue;
						if(list[i]->label.empty() && list[j]->label.empty()) continue; // unnamed pairs (dock tab bar buttons) cannot be acted on
						if((list[i]->flags | list[j]->flags) & namedOnlyFlag) continue; // custom-drawn things lie on their canvas
						checks.overlap++; reported++; list[i]->flagged = list[j]->flagged = true;
						add("OVERLAP " + quoteText(visibleLabel(list[i]->label)) + " and " + quoteText(visibleLabel(list[j]->label)) + " in " + wname + " by " + size(ImVec2(ix, iy)) + " at " + pt(ImVec2(std::max(a.Min.x, b.Min.x), std::max(a.Min.y, b.Min.y))));
					}
				}
			}

			// TEXT-CUT: drawn text with glyphs clipped (CPU clipping in a frame, or the scissor rectangle)
			for(ImGuiWindow* w : scope){
				if(!isWindowShown(w)) continue;
				const std::vector<TextRun>* runs = textOf(w);
				if(!runs) continue;
				bool scrolls = w->ScrollMax.y > 0;
				for(const TextRun& r : *runs){
					if(!r.cutX && !(r.cutY && !scrolls)) continue; // a row half scrolled out of view is not a defect
					if(cutOnPurpose(w, r.rect)) continue; // a scrolling text, cut by design
					checks.textCut++;
					add("TEXT-CUT " + quoteText(r.text) + " in " + quoteText(w->Name) + " at " + pt(r.rect.Min) + " " + size(r.rect.GetSize()));
				}
			}

			// DUP-ID: one ID submitted twice in a frame at different places (the second one does not work)
			std::map<ImGuiID, const Item*> first;
			for(const Item& it : items){
				if(!it.window || !inScope.count(it.window) || isWindowItem(it)) continue;
				auto [pos, inserted] = first.emplace(it.id, &it);
				if(inserted) continue;
				const Item* a = pos->second;
				if(a->rect.Min.x == it.rect.Min.x && a->rect.Min.y == it.rect.Min.y) continue;
				checks.duplicateId++;
				char id[16]; std::snprintf(id, sizeof(id), "0x%08X", it.id);
				add(std::string("DUP-ID ") + id + " " + quoteText(a->label) + " at " + pt(a->rect.Min) + " and " + quoteText(it.label) + " at " + pt(it.rect.Min) + " in " + quoteText(it.window->Name));
			}

			// OFF-SCREEN: a shown top-level window not entirely inside its viewport
			for(ImGuiWindow* w : scope){
				if(w->ParentWindow || !w->Viewport || !isWindowShown(w)) continue;
				ImRect vr(w->Viewport->Pos, ImVec2(w->Viewport->Pos.x + w->Viewport->Size.x, w->Viewport->Pos.y + w->Viewport->Size.y));
				if(!vr.Contains(w->Rect())){
					checks.offScreen++;
					add("OFF-SCREEN " + quoteText(w->Name) + " at " + pt(w->Pos) + " " + size(w->Size) + " leaves its viewport");
				}
			}
		}

		// A plain BeginChild() region, as opposed to a docked window, a dock host or a top-level window
		static bool isPlainChild(const ImGuiWindow* w){
			return (w->Flags & ImGuiWindowFlags_ChildWindow) && !w->DockNode && !w->DockNodeAsHost;
		}

		// A dock host or dock space frame: structure only, its docked windows are what matters
		static bool isDockFrame(const ImGuiWindow* w){
			return w->DockNodeAsHost != nullptr || std::strstr(w->Name, "/DockSpace_") != nullptr || std::strncmp(w->Name, "WindowOverViewport_", 19) == 0;
		}

		void writeWindow(std::ostream& o, ImGuiWindow* w, int depth) const {
			ImGuiContext& g = *GImGui;
			bool full = req.dump == Request::Dump::Full;
			// In the window list, dock frames and plain children are not printed; their docked windows are
			bool printed = full ? !isDockFrame(w) : !(isPlainChild(w) || isDockFrame(w));
			int childDepth = depth;
			if(printed){
				std::string indent(size_t(depth) * 2, ' ');
				o << indent << "W " << quoteText(w->Name, 80) << " " << pt(w->Pos) << " " << size(w->Size);
				if(w->ContentSize.y > w->InnerRect.GetHeight() + 1 || w->ContentSize.x > w->InnerRect.GetWidth() + 1)
					o << " content " << size(w->ContentSize);
				if(w->ScrollMax.y > 0) o << " scrollY " << (int)w->Scroll.y << "/" << (int)w->ScrollMax.y;
				if(w->ScrollMax.x > 0) o << " scrollX " << (int)w->Scroll.x << "/" << (int)w->ScrollMax.x;
				if(w->DockNode) o << (w->DockTabIsVisible ? " docked" : " docked-hidden-tab");
				if(w->Collapsed) o << " collapsed";
				if(w->Flags & ImGuiWindowFlags_Popup) o << " popup";
				if(w->Flags & ImGuiWindowFlags_Tooltip) o << " tooltip";
				if(w->Flags & ImGuiWindowFlags_Modal) o << " modal";
				if(g.NavWindow == w) o << " focused";
				if(w->Viewport && w->Viewport != (ImGuiViewportP*)ImGui::GetMainViewport()) o << " other-platform-window";
				o << "\n";
				childDepth = depth + 1;
				if(full && isWindowShown(w)){
					int hidden = 0;
					for(const Item& it : items){
						if(it.window != w || isWindowItem(it)) continue;
						if(!isVisible(it) && !req.clipped){ hidden++; continue; }
						std::string text = visibleLabel(it.label);
						o << indent << "  " << (text.empty() ? std::string("(no label)") : quoteText(text)) << " " << pt(it.rect.Min) << " " << size(it.rect.GetSize()) << flagText(it);
						if(!isVisible(it)) o << " out-of-view";
						o << "\n";
					}
					if(hidden) o << indent << "  (" << hidden << " more items scrolled or clipped out of view)\n";
					if(req.text) if(const std::vector<TextRun>* runs = textOf(w)){
						for(const TextRun& r : *runs){
							o << indent << "  T " << quoteText(r.text, 120) << " " << pt(r.rect.Min) << " " << size(r.rect.GetSize());
							if(r.color != defaultTextColor) o << " " << colorText(r.color);
							if(r.cutX || r.cutY) o << (cutOnPurpose(w, r.rect) ? " cut on-purpose" : " cut");
							o << "\n";
						}
						if(runs->size() >= maxRunsPerWindow) o << indent << "  T (text cut at " << maxRunsPerWindow << " runs)\n";
					}
				}
			}
			if(!isWindowShown(w) && !isDockFrame(w)) return;
			for(ImGuiWindow* child : w->DC.ChildWindows)
				if((child->Active || child->DockNode) && !(child->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_Tooltip))) writeWindow(o, child, childDepth);
		}

		const Request& req;
		ImVec2 origin;
		float outScale;
		ImU32 defaultTextColor = 0;
		std::unordered_set<ImGuiID> windowIds;
		std::unordered_map<const ImDrawList*, std::vector<TextRun>> texts;
		Checks checks;
	};

	void collectSubtree(ImGuiWindow* w, std::vector<ImGuiWindow*>& out){
		out.push_back(w);
		for(ImGuiWindow* c : w->DC.ChildWindows) if(c->Active) collectSubtree(c, out);
	}

	// Writes capture[-tag].png and layout[-tag].txt; appends what it wrote to `doneLines` (the reply)
	void writeOutputs(const std::string& tag, std::vector<std::string>& doneLines){
		const std::string suffix = tag.empty() ? "" : "-" + tag;
		ImGuiContext& g = *GImGui;
		ImGuiViewportP* mainViewport = (ImGuiViewportP*)ImGui::GetMainViewport();
		ImDrawData* drawData = ImGui::GetDrawData();
		std::vector<std::string> notes;
		if(!requestNote.empty()) notes.push_back(requestNote);

		ImGuiWindow* target = nullptr;
		if(!request.window.empty()){
			target = findWindow(request.window);
			if(!target) notes.push_back("window " + quoteText(request.window) + " not found; captured the whole main window");
			else if(!isWindowShown(target)) notes.push_back("window " + quoteText(target->Name) + " is not shown this frame (hidden dock tab or collapsed); try focus=1");
		}
		bool targetShown = target && isWindowShown(target);

		// Crop in points relative to the main viewport
		ImVec2 display = drawData ? drawData->DisplaySize : g.IO.DisplaySize;
		ImVec2 fbScale = drawData ? drawData->FramebufferScale : g.IO.DisplayFramebufferScale;
		ImRect crop(ImVec2(0, 0), display);
		if(targetShown && target->Viewport == mainViewport){
			ImRect r = target->Rect();
			r.Translate(ImVec2(-mainViewport->Pos.x, -mainViewport->Pos.y));
			r.ClipWithFull(crop);
			if(r.GetWidth() >= 1 && r.GetHeight() >= 1) crop = r;
		}else if(targetShown){
			notes.push_back("window " + quoteText(target->Name) + " is in another platform window; the PNG shows the main window");
		}
		crop.Min.x = std::floor(crop.Min.x); crop.Min.y = std::floor(crop.Min.y);
		crop.Max.x = std::ceil(crop.Max.x); crop.Max.y = std::ceil(crop.Max.y);

		float outScale = request.native ? fbScale.x : 1.0f;
		ImVec2 origin(mainViewport->Pos.x + crop.Min.x, mainViewport->Pos.y + crop.Min.y);

		// Scope of the dump and the checks: the target's subtree, or every active window
		std::vector<ImGuiWindow*> scope;
		if(targetShown) collectSubtree(target, scope);
		else for(ImGuiWindow* w : g.Windows) if(w->Active) scope.push_back(w);

		Dumper dumper(request, origin, outScale);
		if(request.dump == Request::Dump::Full) dumper.texts = extractText(drawData);
		if(request.dump != Request::Dump::None) dumper.runChecks(scope);

		std::string pngInfo = "none";
		if(request.png){
			int fbH = (int)std::lround(display.y * fbScale.y);
			Image image;
			if(readFramebuffer(crop, fbScale.x, fbScale.y, fbH, image)){
				if(!request.native && (fbScale.x > 1.01f || fbScale.y > 1.01f)) image = downscale(image, fbScale.x, fbScale.y);
				if(request.outline){
					std::unordered_set<ImGuiWindow*> inScope(scope.begin(), scope.end());
					for(const Item& it : items){
						if(!it.window || !inScope.count(it.window) || dumper.isWindowItem(it) || !isVisible(it)) continue;
						int x0 = (int)std::lround((it.rect.Min.x - origin.x) * outScale), y0 = (int)std::lround((it.rect.Min.y - origin.y) * outScale);
						int x1 = (int)std::lround((it.rect.Max.x - origin.x) * outScale) - 1, y1 = (int)std::lround((it.rect.Max.y - origin.y) * outScale) - 1;
						if(it.flagged) image.rect(x0, y0, x1, y1, 255, 40, 40);
						else image.rect(x0, y0, x1, y1, 255, 0, 255);
					}
				}
				std::filesystem::path pngPath = directory / ("capture" + suffix + ".png");
				if(stbi_write_png(pngPath.string().c_str(), image.width, image.height, 3, image.rgb.data(), image.width * 3))
					pngInfo = pngPath.string() + " " + std::to_string(image.width) + "x" + std::to_string(image.height);
				else notes.push_back("writing the PNG failed");
			}else notes.push_back("empty crop rectangle, no PNG");
		}

		std::string dumpInfo = "none";
		if(request.dump != Request::Dump::None){
			std::filesystem::path dumpPath = directory / ("layout" + suffix + ".txt");
			std::ofstream o(dumpPath);
			o << "# Lampe GUI capture seq " << request.seq << ", ImGui frame " << g.FrameCount << "\n";
			o << "# display " << (int)display.x << "x" << (int)display.y << " pt, framebuffer scale " << fbScale.x
			  << ", coordinates in " << (request.native ? "framebuffer pixels" : "points") << " relative to the PNG's top left"
			  << " (screen point " << (int)origin.x << "," << (int)origin.y << ")\n";
			o << "# W window; items: label (part before ##), position, size, state; T drawn text: position, size, colour when\n"
			  << "# not the default text colour, cut when glyphs are clipped\n";
			for(const std::string& n : notes) o << "# note: " << n << "\n";
			// who holds the mouse and the keyboard: the usual reason a click or a key does nothing
			{
				char buf[320];
				std::snprintf(buf, sizeof(buf), "# input state: active id %08X%s, hovered id %08X, keyboard window \"%s\" (layer %s)%s%s\n",
							  g.ActiveId, g.ActiveId && g.ActiveIdWindow ? (std::string(" in \"") + g.ActiveIdWindow->Name + "\"").c_str() : "",
							  g.HoveredId, g.NavWindow ? g.NavWindow->Name : "none", g.NavLayer == ImGuiNavLayer_Menu ? "menu bar" : "main",
							  g.NavDisableMouseHover ? ", mouse hover off (keyboard navigation)" : "",
							  g.HoveredWindow ? (std::string(", mouse over \"") + g.HoveredWindow->Name + "\"").c_str() : ", mouse over no window");
				o << buf;
			}
			const Checks& c = dumper.checks;
			o << "\nCHECKS " << c.clipX << " CLIP-X, " << c.textCut << " TEXT-CUT, " << c.labelCut << " LABEL-CUT, " << c.overlap << " OVERLAP, "
			  << c.duplicateId << " DUP-ID, " << c.offScreen << " OFF-SCREEN\n";
			for(const std::string& l : c.lines) o << "  " << l << "\n";

			o << "\n" << (request.dump == Request::Dump::Full ? "LAYOUT" : "WINDOWS")
			  << " (docked-hidden-tab windows can be brought up with focus=1)\n";
			if(targetShown) dumper.writeWindow(o, target, 0);
			else for(ImGuiWindow* w : g.Windows)
				if(w->Active && !w->ParentWindow) dumper.writeWindow(o, w, 0);
			for(ImGuiWindow* w : g.Windows) // popups and tooltips hang off their parent window but are drawn on top
				if(w->Active && w->ParentWindow && (w->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_Tooltip)) && (!targetShown || w->RootWindow == target->RootWindow))
					dumper.writeWindow(o, w, 0);
			dumpInfo = dumpPath.string();
		}

		const std::string prefix = tag.empty() ? "" : "snap." + tag + ".";
		doneLines.push_back(prefix + "png=" + pngInfo);
		doneLines.push_back(prefix + "dump=" + dumpInfo);
		if(request.dump != Request::Dump::None){
			const Checks& c = dumper.checks;
			doneLines.push_back(prefix + "checks=" + std::to_string(c.clipX) + " CLIP-X, " + std::to_string(c.textCut) + " TEXT-CUT, "
				+ std::to_string(c.labelCut) + " LABEL-CUT, " + std::to_string(c.overlap) + " OVERLAP, " + std::to_string(c.duplicateId)
				+ " DUP-ID, " + std::to_string(c.offScreen) + " OFF-SCREEN");
		}
		for(const std::string& n : notes) doneLines.push_back(prefix + "note=" + n);
	}

	void writeDone(const std::vector<std::string>& doneLines){
		std::ofstream done(directory / "done.tmp");
		done << "seq=" << request.seq << "\n";
		done << "pid=" << getpid() << " started " << startedAt << "\n"; // which instance answered (a stale one is a common mistake)
		for(const std::string& l : doneLines) done << l << "\n";
		done.close();
		std::error_code ec;
		std::filesystem::rename(directory / "done.tmp", directory / "done", ec);
	}

	//------------------------------------------------------------------ scripted input
	//
	// Steps from the request, turned into ImGui input events one per frame, queued between the platform backend's
	// NewFrame and ImGui::NewFrame. While a script runs, the real mouse's events are dropped from the queue (ours
	// carry AddedByTestEngine), so a hand on the mouse does not disturb it; the keyboard is left alone. Allowed only
	// with LAMPE_GUI_INPUT=1 and while the guard set by the application (Capture::setInputGuard) holds, checked every
	// frame: a script after which the guard says no is stopped there.

	struct Action{
		enum class Kind{ Pos, Button, Wheel, Key, Text, Wait, Snap, Expect } kind = Kind::Wait;
		ImVec2 pos{};			// Pos: ImGui coordinates (absolute with multi-viewports)
		ImGuiID viewport = 0;
		int button = 0;
		bool down = false;		// Button, Key
		ImVec2 wheel{};
		ImGuiKey key = ImGuiKey_None;
		std::string text;		// Text: the characters; Snap: the tag; Expect: the text to find
		int frames = 0;			// Wait
	};

	std::function<bool()> inputGuard;
	size_t nextStep = 0;
	std::deque<Action> actions;
	int waitFrames = 0;
	bool scriptStopped = false;
	bool scriptFinishing = false;
	std::string pendingSnap;
	std::string pendingExpect;		// checked against the drawn text after this frame's render
	int expectFrames = 0;
	int expectStep = 0;
	int expectFailures = 0;
	std::vector<std::string> doneLines;
	ImVec2 mousePos{};
	ImGuiID mouseViewport = 0;
	bool mousePosKnown = false;
	bool buttonsDown[ImGuiMouseButton_COUNT] = {};
	std::vector<ImGuiKey> keysDown;

	constexpr int dragFrames = 8;
	constexpr int settleFrames = 2;		// before a snap or the final capture: the GUI has reacted and redrawn

	bool inputVariableSet(){
		const char* env = std::getenv("LAMPE_GUI_INPUT");
		return env && std::string(env) == "1";
	}

	bool guardAllows(){ return inputGuard && inputGuard(); }

	bool inputAllowed(){ return inputVariableSet() && guardAllows(); }

	bool insideWindow(ImGuiWindow* w, ImGuiWindow* ancestor){
		for(ImGuiWindow* p = w; p; p = p->ParentWindow) if(p == ancestor) return true;
		return false;
	}

	struct Target{
		bool ok = false;
		ImVec2 pos{};
		ImGuiID viewport = 0;
		std::string description;	// what was found, for the reply
		std::string error;
		bool retry = false;			// not there yet (a popup opening, a window appearing): try again next frame
	};

	bool lastErrorRetryable = false;
	int stepRetries = 0;
	constexpr int maxStepRetries = 30;	// frames a step waits for its target (half a second at 60 Hz)

	// `"label" [window] dx,dy`: the centre of the first visible item with that label (the full label or the part
	// before ##), in that window if given, plus the offset; `[window] x,y`: a point in that window (the window PNG's
	// coordinates); `x,y`: a point in the main window (the full PNG's coordinates). Points, not native pixels.
	Target resolveTarget(std::string s){
		ImGuiViewportP* mainViewport = (ImGuiViewportP*)ImGui::GetMainViewport();
		Target t;
		s = trim(s);
		std::string label, windowName;
		bool hasLabel = false;
		if(!s.empty() && s[0] == '"'){
			size_t e = s.find('"', 1);
			if(e == std::string::npos){ t.error = "unterminated quote"; return t; }
			label = s.substr(1, e - 1);
			hasLabel = true;
			s = trim(s.substr(e + 1));
		}
		if(!s.empty() && s[0] == '['){
			size_t e = s.find(']');
			if(e == std::string::npos){ t.error = "unterminated ["; return t; }
			windowName = s.substr(1, e - 1);
			s = trim(s.substr(e + 1));
		}
		float x = 0, y = 0;
		if(!s.empty() && std::sscanf(s.c_str(), "%f , %f", &x, &y) != 2){ t.error = "cannot read the point " + quoteText(s); return t; }
		if(!hasLabel && windowName.empty() && s.empty()){ t.error = "no target"; return t; }

		ImGuiWindow* w = nullptr;
		if(!windowName.empty()){
			w = findWindow(windowName);
			if(!w){ t.error = "window " + quoteText(windowName) + " not found"; t.retry = true; return t; }
		}
		ImGuiWindow* expected = w;	// the window the target belongs to
		if(hasLabel){
			const Item* best = nullptr;
			int count = 0;
			for(const Item& it : items){
				if(!it.hasInfo || !isVisible(it)) continue;
				if(it.label != label && visibleLabel(it.label) != label) continue;
				if(w && !insideWindow(it.window, w)) continue;
				if(!best) best = &it;
				count++;
			}
			if(!best){
				// Tabs carry no label in the item hooks: find the tab by its name (dock tabs: the window's name)
				ImGuiContext& g = *GImGui;
				std::vector<ImGuiID> tabIds;
				for(ImGuiWindow* dw : g.Windows)
					if(dw->DockNode && dw->TabId && (dw->Name == label || visibleLabel(dw->Name) == label)) tabIds.push_back(dw->TabId);
				for(int i = 0; i < g.TabBars.GetMapSize(); i++)
					if(ImGuiTabBar* tb = g.TabBars.TryGetMapData(i))
						for(ImGuiTabItem& tab : tb->Tabs){
							std::string name = ImGui::TabBarGetTabName(tb, &tab);
							if(name == label || visibleLabel(name) == label) tabIds.push_back(tab.ID);
						}
				for(const Item& it : items){
					if(std::find(tabIds.begin(), tabIds.end(), it.id) == tabIds.end() || !isVisible(it)) continue;
					if(w && !insideWindow(it.window, w)) continue;
					if(!best) best = &it;
					count++;
				}
			}
			if(!best){ t.error = "no visible item " + quoteText(label) + (w ? " in " + quoteText(w->Name) : ""); t.retry = true; return t; }
			expected = best->window;
			ImVec2 c = best->rect.GetCenter();
			t.pos = ImVec2(c.x + x, c.y + y);
			t.viewport = best->window ? best->window->Viewport->ID : mainViewport->ID;
			t.description = (best->label.empty() ? "tab " + quoteText(label) : "item " + quoteText(best->label)) + (count > 1 ? " (first of " + std::to_string(count) + ")" : "");
		}else if(w){
			t.pos = ImVec2(w->Pos.x + x, w->Pos.y + y);
			t.viewport = w->Viewport->ID;
			t.description = "window " + quoteText(w->Name);
		}else{
			t.pos = ImVec2(mainViewport->Pos.x + x, mainViewport->Pos.y + y);
			t.viewport = mainViewport->ID;
			t.description = "main window";
		}
		char b[64];
		std::snprintf(b, sizeof(b), " at %.0f,%.0f", t.pos.x - mainViewport->Pos.x, t.pos.y - mainViewport->Pos.y);
		t.description += b;
		// The window that will take the mouse there (another window on top takes the click, as it would for a hand)
		ImGuiWindow* top = nullptr;
		ImGuiWindow* underMoving = nullptr;
		ImGui::FindHoveredWindowEx(t.pos, false, &top, &underMoving);
		if(top && expected && !insideWindow(top, expected->RootWindowDockTree) && !insideWindow(expected, top->RootWindowDockTree))
			t.description += " (covered by window " + quoteText(top->Name) + ", which takes the mouse)";
		t.ok = true;
		return t;
	}

	int parseButton(const std::string& s){
		if(s == "right") return ImGuiMouseButton_Right;
		if(s == "middle") return ImGuiMouseButton_Middle;
		return ImGuiMouseButton_Left;
	}

	// "ctrl+shift+z", "Delete", "Enter": modifiers ctrl shift alt super (cmd), then one key by ImGui's name for it
	bool parseChord(const std::string& chord, std::vector<ImGuiKey>& keys, std::string& error){
		size_t start = 0;
		while(start <= chord.size()){
			size_t plus = chord.find('+', start);
			std::string part = trim(chord.substr(start, plus == std::string::npos ? std::string::npos : plus - start));
			if(part.empty() && plus != std::string::npos && plus + 1 == chord.size()) part = "+";
			std::string low = part;
			for(char& c : low) c = (char)std::tolower((unsigned char)c);
			if(low == "ctrl") keys.push_back(ImGuiMod_Ctrl);
			else if(low == "shift") keys.push_back(ImGuiMod_Shift);
			else if(low == "alt") keys.push_back(ImGuiMod_Alt);
			else if(low == "super" || low == "cmd") keys.push_back(ImGuiMod_Super);
			else{
				ImGuiKey found = ImGuiKey_None;
				for(int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END && found == ImGuiKey_None; k++){
					std::string name = ImGui::GetKeyName((ImGuiKey)k);
					for(char& c : name) c = (char)std::tolower((unsigned char)c);
					if(name == low) found = (ImGuiKey)k;
				}
				if(found == ImGuiKey_None){ error = "unknown key " + quoteText(part); return false; }
				keys.push_back(found);
			}
			if(plus == std::string::npos) break;
			start = plus + 1;
		}
		if(keys.empty()){ error = "no key"; return false; }
		return true;
	}

	void pushPos(ImVec2 p, ImGuiID viewport){
		Action a; a.kind = Action::Kind::Pos; a.pos = p; a.viewport = viewport;
		actions.push_back(a);
	}
	void pushButton(int button, bool down){
		Action a; a.kind = Action::Kind::Button; a.button = button; a.down = down;
		actions.push_back(a);
	}
	void pushKey(ImGuiKey key, bool down){
		Action a; a.kind = Action::Kind::Key; a.key = key; a.down = down;
		actions.push_back(a);
	}
	void pushWait(int frames){
		Action a; a.kind = Action::Kind::Wait; a.frames = frames;
		actions.push_back(a);
	}

	// One step into actions, resolved now (targets move as earlier steps change the GUI). Returns what it did or an error.
	bool expandStep(const std::string& line, std::string& said, std::string& error){
		size_t sp = line.find(' ');
		std::string verb = line.substr(0, sp);
		std::string rest = sp == std::string::npos ? "" : trim(line.substr(sp + 1));
		auto needPos = [&]() -> bool {
			if(!mousePosKnown){ error = "the mouse has no position yet (move first)"; return false; }
			return true;
		};

		if(verb == "move" || verb == "hover"){
			Target t = resolveTarget(rest);
			if(!t.ok){ error = t.error; lastErrorRetryable = t.retry; return false; }
			pushPos(t.pos, t.viewport);
			if(verb == "hover") pushWait(settleFrames);
			said = t.description;
		}
		else if(verb == "click" || verb == "rclick" || verb == "mclick" || verb == "dclick"){
			int button = verb == "rclick" ? ImGuiMouseButton_Right : verb == "mclick" ? ImGuiMouseButton_Middle : ImGuiMouseButton_Left;
			if(!rest.empty()){
				Target t = resolveTarget(rest);
				if(!t.ok){ error = t.error; lastErrorRetryable = t.retry; return false; }
				pushPos(t.pos, t.viewport);
				said = t.description;
			}else if(!needPos()) return false;
			pushButton(button, true);
			pushButton(button, false);
			if(verb == "dclick"){ pushButton(button, true); pushButton(button, false); }
		}
		else if(verb == "down" || verb == "up"){
			if(!needPos()) return false;
			pushButton(parseButton(rest), verb == "down");
		}
		else if(verb == "drag" || verb == "rdrag" || verb == "mdrag"){
			// press where the mouse is, move to the target over a few frames (past ImGui's drag threshold), release
			if(!needPos()) return false;
			Target t = resolveTarget(rest);
			if(!t.ok){ error = t.error; lastErrorRetryable = t.retry; return false; }
			int button = verb == "rdrag" ? ImGuiMouseButton_Right : verb == "mdrag" ? ImGuiMouseButton_Middle : ImGuiMouseButton_Left;
			ImVec2 from = mousePos;
			pushButton(button, true);
			for(int i = 1; i <= dragFrames; i++){
				float f = float(i) / dragFrames;
				pushPos(ImVec2(from.x + (t.pos.x - from.x) * f, from.y + (t.pos.y - from.y) * f), t.viewport);
			}
			pushButton(button, false);
			said = "to " + t.description;
		}
		else if(verb == "wheel"){
			float dy = 0, dx = 0;
			if(std::sscanf(rest.c_str(), "%f %f", &dy, &dx) < 1){ error = "wheel needs an amount (lines, + is up)"; return false; }
			Action a; a.kind = Action::Kind::Wheel; a.wheel = ImVec2(dx, dy);
			actions.push_back(a);
		}
		else if(verb == "key" || verb == "keydown" || verb == "keyup"){
			std::vector<ImGuiKey> keys;
			if(!parseChord(rest, keys, error)) return false;
			if(verb != "keyup") for(ImGuiKey k : keys) pushKey(k, true);
			if(verb != "keydown") for(auto k = keys.rbegin(); k != keys.rend(); ++k) pushKey(*k, false);
		}
		else if(verb == "text"){
			Action a; a.kind = Action::Kind::Text; a.text = rest;
			actions.push_back(a);
		}
		else if(verb == "wait"){
			int n = std::atoi(rest.c_str());
			if(n <= 0){ error = "wait needs a number of frames"; return false; }
			pushWait(n);
		}
		else if(verb == "expect"){
			// passes when this text is drawn (anywhere, part of a run) within maxStepRetries frames
			if(rest.size() >= 2 && rest.front() == '"' && rest.back() == '"') rest = rest.substr(1, rest.size() - 2);
			if(rest.empty()){ error = "expect needs a text"; return false; }
			Action a; a.kind = Action::Kind::Expect; a.text = rest;
			actions.push_back(a);
		}
		else if(verb == "snap"){
			std::string tag;
			for(char c : rest) if(std::isalnum((unsigned char)c) || c == '-' || c == '_') tag += c;
			if(tag.empty()){ error = "snap needs a name (letters, digits, - and _)"; return false; }
			pushWait(settleFrames);
			Action a; a.kind = Action::Kind::Snap; a.text = tag;
			actions.push_back(a);
		}
		else{ error = "unknown step " + quoteText(verb); return false; }
		return true;
	}

	void applyAction(const Action& a){
		ImGuiContext& g = *GImGui;
		ImGuiIO& io = g.IO;
		int before = g.InputEventsQueue.Size;
		switch(a.kind){
			case Action::Kind::Pos:
				io.AddMouseViewportEvent(a.viewport);
				io.AddMousePosEvent(a.pos.x, a.pos.y);
				mousePos = a.pos; mouseViewport = a.viewport; mousePosKnown = true;
				break;
			case Action::Kind::Button:
				io.AddMouseButtonEvent(a.button, a.down);
				buttonsDown[a.button] = a.down;
				break;
			case Action::Kind::Wheel:
				io.AddMouseWheelEvent(a.wheel.x, a.wheel.y);
				break;
			case Action::Kind::Key:
				io.AddKeyEvent(a.key, a.down);
				if(a.down) keysDown.push_back(a.key);
				else keysDown.erase(std::remove(keysDown.begin(), keysDown.end(), a.key), keysDown.end());
				break;
			case Action::Kind::Text:
				io.AddInputCharactersUTF8(a.text.c_str());
				break;
			default: break;
		}
		for(int i = before; i < g.InputEventsQueue.Size; i++) g.InputEventsQueue[i].AddedByTestEngine = true;
	}

	void dropRealMouseEvents(){
		ImVector<ImGuiInputEvent>& q = GImGui->InputEventsQueue;
		for(int i = 0; i < q.Size;){
			const ImGuiInputEvent& e = q[i];
			bool mouse = e.Type == ImGuiInputEventType_MousePos || e.Type == ImGuiInputEventType_MouseButton
				|| e.Type == ImGuiInputEventType_MouseWheel || e.Type == ImGuiInputEventType_MouseViewport;
			if(mouse && !e.AddedByTestEngine) q.erase(q.Data + i);
			else i++;
		}
	}

	// Release whatever the script still holds, in one frame (also when it was stopped)
	void releaseHeld(){
		for(int b = 0; b < ImGuiMouseButton_COUNT; b++) if(buttonsDown[b]) pushButton(b, false);
		for(auto k = keysDown.rbegin(); k != keysDown.rend(); ++k) pushKey(*k, false);
	}

	void startScript(){
		nextStep = 0;
		stepRetries = 0;
		actions.clear();
		waitFrames = 1;			// one frame to collect the items the first step may name
		scriptStopped = false;
		scriptFinishing = false;
		pendingSnap.clear();
		pendingExpect.clear();
		expectFailures = 0;
		mousePos = GImGui->IO.MousePos;
		mousePosKnown = ImGui::IsMousePosValid(&mousePos);
		mouseViewport = 0;
		for(bool& b : buttonsDown) b = false;
		keysDown.clear();
		items.clear();
		clippedAreas.clear();
		collecting = true;
		GImGui->TestEngineHookItems = true;
		state = State::Scripting;
	}

	void stopScript(const std::string& why){
		doneLines.push_back("input=stopped: " + why);
		scriptStopped = true;
		actions.clear();
		waitFrames = 0;
	}

	void scriptFrame(){
		if(!inputAllowed() && !scriptStopped) stopScript("input refused by the application's guard");
		dropRealMouseEvents();
		while(true){
			if(!pendingExpect.empty()) break;	// waiting for the text (onFrameRendered)
			if(waitFrames > 0){ waitFrames--; break; }
			if(actions.empty()){
				if(scriptFinishing){ arm(); return; }
				if(scriptStopped || nextStep >= request.steps.size()){
					releaseHeld();
					pushWait(settleFrames);
					scriptFinishing = true;
					continue;
				}
				const std::string& step = request.steps[nextStep];
				std::string said, error;
				lastErrorRetryable = false;
				if(expandStep(step, said, error)){
					std::string head = "input=" + std::to_string(nextStep + 1) + " " + step;
					if(stepRetries > 0) head += " (after " + std::to_string(stepRetries) + " frames)";
					doneLines.push_back(head + (said.empty() ? "" : ": " + said));
					nextStep++;
					stepRetries = 0;
					continue;
				}
				actions.clear();
				if(lastErrorRetryable && stepRetries < maxStepRetries){ stepRetries++; break; } // the items of the next frame may have it
				stopScript("step " + std::to_string(nextStep + 1) + " " + quoteText(step) + ": " + error
					+ (lastErrorRetryable ? " (waited " + std::to_string(stepRetries) + " frames)" : ""));
				nextStep++;
				stepRetries = 0;
				continue;
			}
			Action a = actions.front();
			actions.pop_front();
			if(a.kind == Action::Kind::Wait){ waitFrames = a.frames - 1; break; }
			if(a.kind == Action::Kind::Snap){ pendingSnap = a.text; break; }
			if(a.kind == Action::Kind::Expect){ pendingExpect = a.text; expectFrames = 0; expectStep = int(nextStep); break; }
			applyAction(a);
			break;
		}
		items.clear(); // the items of the coming frame resolve the next targets
		clippedAreas.clear();
		collecting = true;
		GImGui->TestEngineHookItems = true;
	}

} // namespace

//------------------------------------------------------------------ ImGui test engine hooks (imgui_internal.h)

void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const ImGuiLastItemData* itemData){
	if(!collecting || items.size() >= maxItems) return;
	Item it;
	it.id = id;
	it.window = ctx->CurrentWindow;
	it.rect = itemData ? itemData->Rect : bb;
	it.clip = ctx->CurrentWindow ? ctx->CurrentWindow->ClipRect : bb;
	items.push_back(std::move(it));
}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext*, ImGuiID id, const char* label, ImGuiItemStatusFlags flags){
	if(!collecting) return;
	size_t n = items.size();
	for(size_t k = 0; k < 8 && k < n; k++){
		Item& it = items[n - 1 - k];
		if(it.id != id) continue;
		// MenuItem reports an empty Selectable first, then its label for the same ID: a label replaces no label
		if(it.hasInfo && (!label || !label[0] || !it.label.empty())) return;
		if(label) it.label = label;
		it.flags = flags;
		it.hasInfo = true;
		return;
	}
}

void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...){}

const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID id){
	for(const Item& it : items) if(it.id == id && !it.label.empty()) return it.label.c_str();
	return nullptr;
}

//------------------------------------------------------------------ frame integration

namespace Lampe::Capture{

	bool backgroundRequested(){
		const char* env = std::getenv("LAMPE_GUI_BACKGROUND");
		return env != nullptr && std::string(env) == "1";
	}

	void initialize(){
		const char* env = std::getenv("LAMPE_GUI_CAPTURE_DIR");
		if(env == nullptr || env[0] == 0) return;
		std::error_code ec;
		directory = std::filesystem::absolute(env, ec);
		std::filesystem::create_directories(directory, ec);
		if(ec){
			Detail::log(LogLevel::Warning, "GUI capture: cannot create %s: %s", directory.string().c_str(), ec.message().c_str());
			return;
		}
		{
			std::time_t now = std::time(nullptr);
			char b[32]; std::strftime(b, sizeof(b), "%H:%M:%S", std::localtime(&now));
			startedAt = b;
		}
		enabled = true; // a request already waiting (the app was starting) is served after the warm-up
		Detail::log(LogLevel::Info, "GUI capture on: requests in %s", directory.string().c_str());
	}

	void onFrameBegin(){
		if(!enabled) return;
		switch(state){
			case State::Idle: {
				if(--pollCountdown > 0) return;
				pollCountdown = pollIntervalFrames;
				if(GImGui->FrameCount < warmUpFrames) return;
				std::error_code ec;
				std::filesystem::path path = directory / "request";
				if(!std::filesystem::exists(path, ec)) return;
				request = parseRequest(path);
				std::filesystem::remove(path, ec);
				requestNote.clear();
				doneLines.clear();
				if(!request.steps.empty() && !inputVariableSet()){
					doneLines.push_back("input=refused: needs LAMPE_GUI_INPUT=1; capture only");
					request.steps.clear();
				}
				else if(!request.steps.empty() && !guardAllows()){
					doneLines.push_back("input=refused: input refused by the application's guard; capture only");
					request.steps.clear();
				}
				if(request.focus && !request.window.empty()){
					if(ImGuiWindow* w = findWindow(request.window)){
						focusWindow(w);
						state = State::Focusing;  // then the script, if any
						focusFramesLeft = focusSettleFrames;
						return;
					}
					requestNote = "focus: window " + quoteText(request.window) + " not found";
				}
				if(!request.steps.empty()) startScript();
				else arm();
				break;
			}
			case State::Focusing:
				if(--focusFramesLeft <= 0){
					if(!request.steps.empty()) startScript();
					else arm();
				}
				break;
			case State::Scripting:
			case State::Armed:
				break;
		}
	}

	void onBeforeNewFrame(){
		if(enabled && state == State::Scripting) scriptFrame();
	}

	void setInputGuard(std::function<bool()> guard){ inputGuard = std::move(guard); }

	void nameItem(const char* label, const ImVec2& min, const ImVec2& max){
		ImGuiContext& g = *GImGui;	// the test engine macro names it
		if(!g.TestEngineHookItems) return;	// only while a capture or a script collects items
		ImGuiID id = ImGui::GetID(label);
		if(ImGui::ItemAdd(ImRect(min, max), id, nullptr, ImGuiItemFlags_NoNav))
			IMGUI_TEST_ENGINE_ITEM_INFO(id, label, g.LastItemData.StatusFlags | namedOnlyFlag);
	}

	void markClippedText(const ImVec2& min, const ImVec2& max){
		ImGuiContext& g = *GImGui;
		if(!collecting || !g.TestEngineHookItems || !g.CurrentWindow) return;
		if(clippedAreas.size() < 1000) clippedAreas.push_back(ClippedArea{g.CurrentWindow, ImRect(min, max)});
	}

	void onFrameRendered(){
		if(!enabled) return;
		if(state == State::Scripting){
			if(!pendingExpect.empty()){
				bool found = false;
				for(auto& [list, runs] : extractText(ImGui::GetDrawData())){
					for(const TextRun& r : runs) if(r.text.find(pendingExpect) != std::string::npos){ found = true; break; }
					if(found) break;
				}
				if(found || ++expectFrames > maxStepRetries){
					std::string head = "expect=" + std::to_string(expectStep) + " " + quoteText(pendingExpect);
					if(found) doneLines.push_back(head + " ok" + (expectFrames > 0 ? " (after " + std::to_string(expectFrames) + " frames)" : ""));
					else { doneLines.push_back(head + " FAILED: not drawn in " + std::to_string(maxStepRetries) + " frames"); expectFailures++; }
					pendingExpect.clear();
				}
			}
			if(!pendingSnap.empty()){
				writeOutputs(pendingSnap, doneLines);
				pendingSnap.clear();
			}
			return;
		}
		if(state != State::Armed) return;
		collecting = false;
		GImGui->TestEngineHookItems = false;
		if(!request.steps.empty()) doneLines.push_back("result=" + (scriptStopped ? std::string("script stopped") + (expectFailures ? ", " + std::to_string(expectFailures) + " expect FAILED" : "")
				: expectFailures ? std::to_string(expectFailures) + " expect FAILED" : std::string("pass")));
		writeOutputs("", doneLines);
		writeDone(doneLines);
		disarm();
	}

};
