// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// lampe_demo: Lampe's first user. This is the bare demo of the shell build: the App API on one page, beside
// ImGui's and ImPlot's own demo windows. The widget page comes with the widgets.
//
//   lampe_demo [--frames N] [--background]
//     --frames N     quit after N frames (the smoke test)
//     --background   open the window without taking the focus
// Exit code: run()'s, except "no display" (run() returns 1), which is 77, ctest's skip code here.

#include <Lampe/App.hpp>
#include <Lampe/Log.hpp>

#include <imgui.h>
#include <implot.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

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
		long frameCount = 0;
		bool showImGuiDemo = true;
		bool showImPlotDemo = false;
		std::string savedLayout;
		std::string lastOpenedFile;
	};

	void drawAppPage(DemoState& state){
		ImGui::Begin("Lampe");

		ImGui::Text("Frame %ld", state.frameCount);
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

	for(int i = 1; i < argc; i++){
		if(std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) state.frameLimit = std::atol(argv[++i]);
		else if(std::strcmp(argv[i], "--background") == 0) window.takeFocus = false;
		else{
			std::fprintf(stderr, "usage: lampe_demo [--frames N] [--background]\n");
			return 2;
		}
	}

	Lampe::setLogFunction([](Lampe::LogLevel level, const char* message){
		std::printf("[%s] %s\n", levelName(level), message);
	});

	Lampe::App app;
	app.onStart = [](){
		std::printf("[demo] started\n");
	};
	app.onFrame = [&state](){
		ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
		drawAppPage(state);
		if(state.showImGuiDemo) ImGui::ShowDemoWindow(&state.showImGuiDemo);
		if(state.showImPlotDemo) ImPlot::ShowDemoWindow(&state.showImPlotDemo);
		state.frameCount++;
		if(state.frameLimit >= 0 && state.frameCount >= state.frameLimit) Lampe::quit();
	};
	app.onOpenFile = [&state](const char* path){
		state.lastOpenedFile = path;
	};
	app.onStop = [&state](){
		std::printf("[demo] stopped after %ld frames\n", state.frameCount);
	};

	int result = Lampe::run(window, app);
	if(result == 1){
		std::printf("[demo] no display: skipped\n");
		return 77;
	}
	return result;
}
