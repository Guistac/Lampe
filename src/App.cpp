// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// run(): the order of the start, the frame loop and the end. Rewritten from the loop of Stacato's
// src/AppBackend/Application.cpp; argument parsing, headless mode, the working directory, the logger and the
// quit confirmation stay with the app.

#include <Lampe/App.hpp>

#include "Capture_Private.hpp"
#include "Gui_Private.hpp"
#include "Log_Private.hpp"
#include "Texture_Private.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <nfd.hpp>

#include <clocale>
#include <string>

namespace Lampe {

namespace {
	const App* g_app = nullptr;
	bool b_quit = false;
	float g_trackpadZoomDelta = 0.0f;
	float g_trackpadRotationDelta = 0.0f;
	std::string g_iniFile;
	std::string g_queuedLayout;
	bool b_layoutQueued = false;
	bool b_starting = false;

	void deliverOpenFile(const char* path){
		if(path != nullptr && g_app != nullptr && g_app->onOpenFile) g_app->onOpenFile(path);
	}
}


namespace Detail {

	void submitFrame(){
		if(g_app->onFrame) g_app->onFrame();
		if(b_layoutQueued){
			b_layoutQueued = false;
			ImGui::LoadIniSettingsFromMemory(g_queuedLayout.c_str(), g_queuedLayout.size());
			g_queuedLayout.clear();
		}
	}

	void onWindowCloseRequest(){
		if(!g_app->onCloseRequest || g_app->onCloseRequest()) b_quit = true;
	}

	bool isStarting(){ return b_starting; }

	void addTrackpadZoom(double zoom){ g_trackpadZoomDelta += (float)zoom; }
	void addTrackpadRotation(double rotation){ g_trackpadRotationDelta += (float)rotation; }

}


int run(const WindowSettings& window, const App& app){

	g_app = &app;
	b_quit = false;

	glfwSetErrorCallback([](int errorcode, const char* description){
		Detail::log(LogLevel::Error, "GLFW error %d: %s", errorcode, description);
	});

	#if defined(__APPLE__)
		//GLFW would change the working directory to the bundle's Resources folder; Lampe never changes it
		glfwInitHint(GLFW_COCOA_CHDIR_RESOURCES, GLFW_FALSE);
	#endif

	//——— initialize glfw for windowing and user inputs
	if(glfwInit() != GLFW_TRUE){
		Detail::log(LogLevel::Error, "Failed to initialize GLFW: no display");
		g_app = nullptr;
		return 1;
	}

	//——— the file dialog, then the locale: on Linux the file dialog's GTK changes the decimal point
	if(NFD::Init() != NFD_OKAY) Detail::log(LogLevel::Warning, "File dialog not initialized: %s", NFD::GetError());
	std::setlocale(LC_NUMERIC, "C");

	//——— the window, OpenGL and ImGui; LAMPE_GUI_BACKGROUND=1 (the GUI capture) opens it without taking the focus
	WindowSettings settings = window;
	if(Capture::backgroundRequested()) settings.takeFocus = false;
	if(!Detail::initialize(settings)){
		NFD::Quit();
		glfwTerminate();
		g_app = nullptr;
		return 2;
	}

	//read by ImGui at the first frame; kept here so the app's string need not outlive the call
	g_iniFile = window.iniFile != nullptr ? window.iniFile : "";
	ImGui::GetIO().IniFilename = window.iniFile != nullptr ? g_iniFile.c_str() : nullptr;

	//——— a file the app was launched with (macOS: GLFW keeps it from glfwInit), once, before onStart so that the app
	//knows it when it starts; ImGui exists
	deliverOpenFile(glfwGetOpenedFilePath());

	//——— the app's start, where it loads its fonts; with none loaded, ImGui's own font at Lampe's scale
	b_starting = true;
	if(app.onStart) app.onStart();
	b_starting = false;
	Detail::loadDefaultFontIfNone();

	//——— files opened while the app runs; the callback is set only after onStart, so that no file arrives during
	//onStart and the launch file does not arrive twice
	glfwSetOpenFileCallback([](const char* path){ deliverOpenFile(path); });

	//——— the frames; onAfterFrame follows every frame of the loop, the last one included (a quit asked inside a
	//frame), and never a frame drawn by the resize callback
	Detail::beginFrames();
	while(!b_quit){
		g_trackpadZoomDelta = 0.0f;
		g_trackpadRotationDelta = 0.0f;
		glfwPollEvents();
		Detail::drawFrame();
		if(app.onAfterFrame) app.onAfterFrame();
	}
	Detail::endFrames();

	//——— the end; the textures Lampe made and the app did not free go while the OpenGL context is still there
	glfwSetOpenFileCallback(nullptr);
	if(app.onStop) app.onStop();
	if(int freed = Detail::freeAllTextures(); freed > 0)
		Detail::log(LogLevel::Debug, "%d texture%s the app did not free, freed by run()", freed, freed == 1 ? "" : "s");
	Detail::terminate();
	NFD::Quit();
	glfwTerminate();

	g_app = nullptr;
	b_layoutQueued = false;
	g_queuedLayout.clear();
	return 0;
}

void quit(){ b_quit = true; }

float scale(){ return Detail::guiScale(); }

bool isFullscreen(){ return Detail::isMainWindowFullscreen(); }

void toggleFullscreen(){ Detail::requestFullscreenToggle(); }

float trackpadZoomDelta(){ return g_trackpadZoomDelta; }
float trackpadRotationDelta(){ return g_trackpadRotationDelta; }

std::string saveLayout(){
	size_t size = 0;
	const char* ini = ImGui::SaveIniSettingsToMemory(&size);
	return std::string(ini, size);
}

void loadLayout(const std::string& ini){
	g_queuedLayout = ini;
	b_layoutQueued = true;
}

}
