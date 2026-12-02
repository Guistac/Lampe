// SPDX-License-Identifier: MIT
// Copyright (c) 2021-2026 L'Atelier Artefact & Leo Becker
// adapted for Lampe by Leo Becker, 2026
//
// The main window, ImGui's setup and one frame. Ported from Stacato's src/AppBackend/Gui/Gui.cpp. What left it:
// the calls into Stacato's Application (the quit request, the trackpad, the launch role), Version.h, the Logger,
// the STACATO_* platform macros (now __APPLE__ and __linux__) and the window manager's update. The GUI capture's
// frame calls are Lampe::Capture's (Capture_Private.hpp); its background window is set by run(). What changed: the settings come from WindowSettings; the Linux
// window is decorated unless the app says otherwise; fullscreen uses the window's monitor, not the primary one;
// the resize callback draws only while frames run, and never inside a frame; the Windows branch is gone.

#include "Capture_Private.hpp"
#include "Gui_Private.hpp"
#include "Log_Private.hpp"

#define GLFW_INCLUDE_NONE //don't let GLFW include a gl loader, we're using GLAD
#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <imgui_internal.h>
#include <implot.h>

#include <filesystem>
#include <system_error>

namespace Lampe::Detail{

	GLFWwindow* mainWindow = nullptr;
	bool b_goFullscreen = false;
	bool b_framesRunning = false;
	bool b_inFrame = false;
	float g_guiScale = 1.0f;

	float guiScale(){ return g_guiScale; }

	void requestFullscreenToggle(){
		b_goFullscreen = true;
	}

	bool isMainWindowFullscreen(){
		return mainWindow != nullptr && glfwGetWindowMonitor(mainWindow) != nullptr;
	}

	namespace{

		//the monitor whose work area holds the window's centre; none: the primary monitor
		GLFWmonitor* monitorOfWindow(GLFWwindow* window){
			if(GLFWmonitor* fullscreenMonitor = glfwGetWindowMonitor(window)) return fullscreenMonitor;
			int x, y, w, h;
			glfwGetWindowPos(window, &x, &y);
			glfwGetWindowSize(window, &w, &h);
			int centerX = x + w / 2;
			int centerY = y + h / 2;
			int monitorCount = 0;
			GLFWmonitor** monitors = glfwGetMonitors(&monitorCount);
			for(int i = 0; i < monitorCount; i++){
				int mx, my, mw, mh;
				glfwGetMonitorWorkarea(monitors[i], &mx, &my, &mw, &mh);
				if(centerX >= mx && centerX < mx + mw && centerY >= my && centerY < my + mh) return monitors[i];
			}
			return glfwGetPrimaryMonitor();
		}

		void switchFullscreen(){
			GLFWmonitor* monitor = monitorOfWindow(mainWindow);
			if(monitor == nullptr) return;
			if(glfwGetWindowMonitor(mainWindow)){
				log(LogLevel::Debug, "Leaving Fullscreen");
				int x,y,w,h;
				glfwGetMonitorWorkarea(monitor, &x, &y, &w, &h);
				glfwSetWindowMonitor(mainWindow, nullptr, x, y, w, h, GLFW_DONT_CARE);
			}
			else{
				log(LogLevel::Debug, "Entering Fullscreen");
				const GLFWvidmode* videoMode = glfwGetVideoMode(monitor);
				glfwSetWindowMonitor(mainWindow, monitor, 0, 0, videoMode->width, videoMode->height, GLFW_DONT_CARE);
			}
		}

	}


	void drawFrame(){

		//============ UPDATE LOOP ============
		//if a window close request was issued don't close the window but let the app decide
		if (glfwWindowShouldClose(mainWindow)) {
			glfwSetWindowShouldClose(mainWindow, GLFW_FALSE);
			onWindowCloseRequest();
		}

		b_inFrame = true;

		//with multiple windows/viewports the context of the main window needs to be set on each frame
		glfwMakeContextCurrent(mainWindow);

		//begin new frame
		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		Capture::onBeforeNewFrame(); //development GUI capture: scripted input, off unless asked for
		ImGui::NewFrame();
		Capture::onFrameBegin(); //development GUI capture, off unless LAMPE_GUI_CAPTURE_DIR is set

		//execute the app's gui, then apply a queued layout
		submitFrame();

		//render and display the gui
		ImGui::Render();
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
		Capture::onFrameRendered(); //development GUI capture: reads the back buffer before the swap
		glfwSwapBuffers(mainWindow);

		//Update and Render additional Platform Windows
		if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
			ImGui::UpdatePlatformWindows();
			ImGui::RenderPlatformWindowsDefault();
		}

		//correct platform window and imgui viewport position desynchronization
		//when a window is moved and released, this checks if the internal position and actual window position match
		//if not it reads the actual window position and writes it to the internal position
		//if we dont use this, it can happen that the mouse cursor is offset from actual gui items
		//and this can cause a soft lock of the ui in that window
		auto& viewports = ImGui::GetCurrentContext()->Viewports;
		for(int i = 0; i < viewports.size(); i++){
			ImGuiViewportP* viewport = viewports[i];
			GLFWwindow* windowhandle = (GLFWwindow*)viewport->PlatformHandle;
			if(windowhandle == nullptr) continue;
			int platformPosX, platformPosY;
			glfwGetWindowPos(windowhandle, &platformPosX, &platformPosY);
			if(viewport->Pos.x != platformPosX || viewport->Pos.y != platformPosY){
				if(ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
					//this forces resync of viewport position and window positions
					viewport->PlatformRequestMove = true;
					log(LogLevel::Debug, "Corrected viewport position to %d %d", platformPosX, platformPosY);
				}
			}
		}

		//the switch resizes the window, whose callback would otherwise draw a frame inside this one
		if(b_goFullscreen){
			b_goFullscreen = false;
			switchFullscreen();
		}

		b_inFrame = false;
	}


	bool initialize(const WindowSettings& settings){

		glfwDefaultWindowHints();
		glfwWindowHint(GLFW_DECORATED, settings.decorated ? GLFW_TRUE : GLFW_FALSE);

		#if defined(__APPLE__)
			glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
			glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
			glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_TRUE);
		#endif

		//open the window behind the active application
		if(!settings.takeFocus){
			glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
			glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
		}

		// Query monitors to select target display
		int monitorCount = 0;
		GLFWmonitor** monitors = glfwGetMonitors(&monitorCount);
		GLFWmonitor* targetMonitor = nullptr;
		if(monitors && settings.monitor >= 0 && settings.monitor < monitorCount){
			targetMonitor = monitors[settings.monitor];
		}
		else{
			targetMonitor = glfwGetPrimaryMonitor();
		}

		//this opens the main application window and creates the main opengl context
		int workX = 0, workY = 0, workW = 1280, workH = 720;
		if(targetMonitor){
			glfwGetMonitorWorkarea(targetMonitor, &workX, &workY, &workW, &workH);
		}

		int winX = workX;
		int winY = workY;
		int winW = workW;
		int winH = workH;

		if(settings.placement == Placement::LeftHalf){
			winW = workW / 2;
		}
		else if(settings.placement == Placement::RightHalf){
			winX = workX + (workW / 2);
			winW = workW - (workW / 2);
		}
		else if(settings.placement == Placement::Custom){
			winX = settings.x;
			winY = settings.y;
			winW = settings.width;
			winH = settings.height;
		}

		mainWindow = glfwCreateWindow(winW, winH, settings.title.c_str(), nullptr, nullptr);
		if(mainWindow == nullptr){
			log(LogLevel::Error, "Failed to create the main window");
			return false;
		}
		glfwSetWindowPos(mainWindow, winX, winY);

		//fullscreen on the target monitor, switched at the end of the first frame
		b_goFullscreen = settings.placement == Placement::Fullscreen;

		//set window callbacks that are not handled by imgui glfw backend
		//the size callback keeps the content live while the window is resized (macOS blocks the loop meanwhile)
		glfwSetWindowSizeCallback(mainWindow, [](GLFWwindow*, int, int) {
			if(b_framesRunning && !b_inFrame) drawFrame();
		});
		glfwSetZoomCallback(mainWindow, [](GLFWwindow*, double zoom){ addTrackpadZoom(zoom); });
		glfwSetRotateCallback(mainWindow, [](GLFWwindow*, double rotation){ addTrackpadRotation(rotation); });

		//activate the opengl context & vsync
		glfwMakeContextCurrent(mainWindow);
		glfwSwapInterval(settings.vsync ? 1 : 0);

		if(!gladLoadGL()){
			log(LogLevel::Error, "Failed to load GLAD bindings");
			glfwDestroyWindow(mainWindow);
			mainWindow = nullptr;
			return false;
		}
		log(LogLevel::Debug, "OpenGL Version %s", (const char*)glGetString(GL_VERSION));

		//initialize gui contexts
		IMGUI_CHECKVERSION();
		ImGui::CreateContext();
		ImPlot::CreateContext();
		Capture::initialize();

		//configure imgui
		ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		if(settings.viewports) io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

		//figure out gui scale: 1.4 is the best scaling to match the macOS gui, kept on Linux
		g_guiScale = settings.scale > 0.0f ? settings.scale : 1.4f;

		ImGui::StyleColorsDark();
		ImGui::GetStyle().ScaleAllSizes(g_guiScale);
		log(LogLevel::Debug, "Gui Scale: %.2f", g_guiScale);

		//initialize glfw & opengl backends
		ImGui_ImplGlfw_InitForOpenGL(mainWindow, true);

		#if defined(__APPLE__)
			//OpenGL 4.1 is the latest supported version on MacOS
			ImGui_ImplOpenGL3_Init("#version 410 core");
		#elif defined(__arm__) || defined (__aarch64__)
			//OpenGL ES 3.0 shaders on arm (Raspberry Pi 5)
			ImGui_ImplOpenGL3_Init("#version 300 es");
		#else
			ImGui_ImplOpenGL3_Init("#version 410 core");
		#endif

		std::error_code ec;
		std::string path = std::filesystem::current_path(ec).string();
		log(LogLevel::Debug, "Current Path: %s", path.c_str());

		return true;
	}


	void beginFrames(){ b_framesRunning = true; }
	void endFrames(){ b_framesRunning = false; }


	void terminate(){
		//Gui Shutdown
		ImGui_ImplOpenGL3_Shutdown();
		ImGui_ImplGlfw_Shutdown();
		ImPlot::DestroyContext();
		ImGui::DestroyContext();
		glfwDestroyWindow(mainWindow);
		mainWindow = nullptr;
		b_goFullscreen = false;
	}

};
