// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// lampe_demo: Lampe's first user. The App API on one page, every Lampe widget on a second (WidgetPage.cpp), beside
// ImGui's and ImPlot's own demo windows.
//
//   lampe_demo [--frames N] [--background] [--font PATH] [--image PATH] [FILE]
//     --frames N     quit after N frames (the smoke test); the quit is asked inside the frame
//     --background   open the window without taking the focus
//     --font PATH    the font loaded with Lampe::loadFont (default: Roboto from ImGui's submodule, LAMPE_DEMO_FONT)
//     --image PATH   the image loaded with Lampe::loadTexture (default: a checkerboard PNG the demo writes into the
//                    system's temporary folder at start)
//     FILE           accepted and not read: on macOS, Cocoa takes an argument without a leading "-" as a file to open,
//                    which run() gives to onOpenFile as the launch file
// The demo logs each onOpenFile call (before or after onStart) and, at the end, its frames against its onAfterFrame
// calls; a frame drawn during a live resize counts as a frame only.
// The GUI capture (docs/GUI_CAPTURE.md) may drive the demo with scripted input: the demo is a test program with
// nothing behind its buttons, so its guard always allows it; input still needs LAMPE_GUI_INPUT=1.
// Exit code: run()'s, except "no display" (run() returns 1), which is 77, ctest's skip code here, and 3 when run()
// returned 0 but something logged an error (a font or texture that did not load, a GLFW error).

#include "WidgetPage.hpp"

#include <Lampe/App.hpp>
#include <Lampe/Capture.hpp>
#include <Lampe/Font.hpp>
#include <Lampe/Log.hpp>
#include <Lampe/Texture.hpp>

#include <imgui.h>
#include <implot.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>

namespace {

	const char* levelName(Lampe::LogLevel level){
		switch(level){
			case Lampe::LogLevel::Debug:   return "debug";
			case Lampe::LogLevel::Info:    return "info";
			case Lampe::LogLevel::Warning: return "warning";
			case Lampe::LogLevel::Error:   return "error";
		}
		return "?";
	}

	struct DemoState {
		long frameLimit = -1;   // -1: no limit
		long frameCount = 0;        // onFrame calls, the frames drawn during a live resize included
		long afterFrameCount = 0;   // onAfterFrame calls
		bool started = false;       // onStart has run
		bool showImGuiDemo = true;
		bool showImPlotDemo = false;
		std::string savedLayout;
		std::string lastOpenedFile;
		bool showWidgets = true;
		Demo::WidgetPageAssets assets;
	};

	int g_errorCount = 0;

	void drawAppPage(DemoState& state){
		ImGui::Begin("Lampe");

		ImGui::Text("Frame %ld", state.frameCount);
		ImGui::Text("After-frame calls %ld (frames drawn during a live resize: %ld)", state.afterFrameCount,
		            state.frameCount - state.afterFrameCount);
		ImGui::Text("Scale %.2f", Lampe::scale());
		ImGui::Text("Trackpad zoom %+.3f  rotation %+.3f", Lampe::trackpadZoomDelta(), Lampe::trackpadRotationDelta());
		ImGui::Text("Opened file: %s", state.lastOpenedFile.empty() ? "(none)" : state.lastOpenedFile.c_str());

		ImGui::Separator();
		if(ImGui::Button(Lampe::isFullscreen() ? "Leave fullscreen" : "Fullscreen")) Lampe::toggleFullscreen();
		ImGui::SameLine();
		if(ImGui::Button("Quit")) Lampe::quit();

		ImGui::Separator();
		if(ImGui::Button("Save layout")) state.savedLayout = Lampe::saveLayout();
		ImGui::SameLine();
		ImGui::BeginDisabled(state.savedLayout.empty());
		if(ImGui::Button("Load layout")) Lampe::loadLayout(state.savedLayout);
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::Text("%zu bytes saved", state.savedLayout.size());

		ImGui::Separator();
		ImGui::Checkbox("Widgets", &state.showWidgets);
		ImGui::SameLine();
		ImGui::Checkbox("ImGui demo", &state.showImGuiDemo);
		ImGui::SameLine();
		ImGui::Checkbox("ImPlot demo", &state.showImPlotDemo);

		ImGui::End();
	}

}

int main(int argc, const char** argv){

	DemoState state;
	Lampe::WindowSettings window;
	window.title = "Lampe Demo";
	state.assets.fontPath = LAMPE_DEMO_FONT;

	for(int i = 1; i < argc; i++){
		if(std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) state.frameLimit = std::atol(argv[++i]);
		else if(std::strcmp(argv[i], "--background") == 0) window.takeFocus = false;
		else if(std::strcmp(argv[i], "--font") == 0 && i + 1 < argc) state.assets.fontPath = argv[++i];
		else if(std::strcmp(argv[i], "--image") == 0 && i + 1 < argc) state.assets.imagePath = argv[++i];
		else if(argv[i][0] != '-') std::printf("[demo] argument %s: a file to open (macOS gives it to onOpenFile)\n", argv[i]);
		else{
			std::fprintf(stderr, "usage: lampe_demo [--frames N] [--background] [--font PATH] [--image PATH] [FILE]\n");
			return 2;
		}
	}

	Lampe::setLogFunction([](Lampe::LogLevel level, const char* message){
		if(level == Lampe::LogLevel::Error) g_errorCount++;
		std::printf("[%s] %s\n", levelName(level), message);
	});

	Lampe::Capture::setInputGuard([]{ return true; });

	Lampe::App app;
	app.onStart = [&state](){
		std::printf("[demo] started\n");
		state.started = true;
		Demo::WidgetPageAssets& assets = state.assets;

		assets.font = Lampe::loadFont(assets.fontPath.c_str(), 15.0f);
		if(assets.font) std::printf("[demo] font loaded: %s\n", assets.fontPath.c_str());

		if(assets.imagePath.empty()){
			std::error_code ec;
			std::filesystem::path folder = std::filesystem::temp_directory_path(ec);
			assets.imagePath = (ec ? std::filesystem::path(".") : folder) / "lampe_demo_checkerboard.png";
			if(!Demo::writeTestImage(assets.imagePath.c_str())){
				std::printf("[error] test image not written: %s\n", assets.imagePath.c_str());
				g_errorCount++;
			}
		}
		if(Lampe::loadTexture(assets.imagePath.c_str(), assets.texture))
			std::printf("[demo] texture loaded: %s (%d x %d)\n", assets.imagePath.c_str(), assets.texture.width, assets.texture.height);
	};
	app.onFrame = [&state](){
		ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
		drawAppPage(state);
		if(state.showWidgets) Demo::drawWidgetPage(state.assets);
		if(state.showImGuiDemo) ImGui::ShowDemoWindow(&state.showImGuiDemo);
		if(state.showImPlotDemo) ImPlot::ShowDemoWindow(&state.showImPlotDemo);
		state.frameCount++;
		if(state.frameLimit >= 0 && state.frameCount >= state.frameLimit) Lampe::quit();
	};
	app.onAfterFrame = [&state](){
		state.afterFrameCount++;
	};
	app.onOpenFile = [&state](const char* path){
		if(state.started) std::printf("[demo] onOpenFile after onStart, after frame %ld: %s\n", state.afterFrameCount, path);
		else std::printf("[demo] onOpenFile before onStart: %s\n", path);
		state.lastOpenedFile = path;
	};
	app.onStop = [&state](){
		Lampe::freeTexture(state.assets.texture);
		Demo::freeWidgetPageTextures();   // two of the page's three: run() frees the third
		std::printf("[demo] stopped after %ld frames, %ld onAfterFrame calls\n", state.frameCount, state.afterFrameCount);
	};

	int result = Lampe::run(window, app);
	if(result == 1){
		std::printf("[demo] no display: skipped\n");
		return 77;
	}
	if(result == 0 && g_errorCount > 0){
		std::printf("[demo] %d errors logged\n", g_errorCount);
		return 3;
	}
	return result;
}
