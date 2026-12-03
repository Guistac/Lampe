# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Leo Becker
#
# Lampe, a GUI toolkit: the window, the frame loop and Dear ImGui with its companions.
# Builds alone with CMake and Ninja; an app adds this directory and links Lampe::lampe.

cmake_minimum_required(VERSION 3.20)

project(Lampe LANGUAGES C CXX)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
	set(LAMPE_IS_TOP_LEVEL ON)
else()
	set(LAMPE_IS_TOP_LEVEL OFF)
endif()

option(LAMPE_BUILD_DEMO "Build lampe_demo" ${LAMPE_IS_TOP_LEVEL})
option(LAMPE_BUILD_TESTS "Build Lampe's ctest entries (needs LAMPE_BUILD_DEMO)" ${LAMPE_IS_TOP_LEVEL})
set(LAMPE_IMGUI_USER_CONFIG "" CACHE FILEPATH
	"Optional: the app's ImGui configuration file, set PUBLIC on the imgui target as IMGUI_USER_CONFIG")

if(LAMPE_IS_TOP_LEVEL)
	# Read by the lampe_build test, which checks the include paths of every compiled file
	set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/cmake/Dependencies.cmake)


# ======= The library ========

add_library(lampe STATIC
	${CMAKE_CURRENT_LIST_DIR}/src/App.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/Capture.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/Gui.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/Log.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/Colors.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/CustomWidgets.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/FileDialog.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/Font.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/HelpMarker.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/ProblemLine.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/Texture.cpp
)
add_library(Lampe::lampe ALIAS lampe)

target_compile_features(lampe PUBLIC cxx_std_20)
target_include_directories(lampe
	PUBLIC  ${CMAKE_CURRENT_LIST_DIR}/include
	PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src
)
target_link_libraries(lampe
	PUBLIC  imgui implot glfw glad
	PRIVATE nfd stb
)


# ======= The demo and the tests ========

if(LAMPE_BUILD_DEMO)
	add_executable(lampe_demo
		${CMAKE_CURRENT_LIST_DIR}/demo/main.cpp
		${CMAKE_CURRENT_LIST_DIR}/demo/WidgetPage.cpp
	)
	# stb for the test PNG the demo writes at start (stb_image_write)
	target_link_libraries(lampe_demo PRIVATE Lampe::lampe stb)
	# The demo's font: Roboto from ImGui's own submodule (Apache 2.0); Lampe ships no font (D-258 point 6)
	target_compile_definitions(lampe_demo PRIVATE
		LAMPE_DEMO_FONT="${CMAKE_CURRENT_LIST_DIR}/deps/imgui/misc/fonts/Roboto-Medium.ttf")
endif()

if(LAMPE_BUILD_TESTS AND LAMPE_BUILD_DEMO)
	enable_testing()

	# The library and the demo compile, and nothing of Stacato or Brezel is on any include path or in any #include
	add_test(NAME lampe_build
		COMMAND ${CMAKE_COMMAND}
			-DLAMPE_SOURCE_DIR=${CMAKE_CURRENT_LIST_DIR}
			-DLAMPE_BINARY_DIR=${CMAKE_BINARY_DIR}
			-P ${CMAKE_CURRENT_LIST_DIR}/tests/check_build.cmake
	)

	# The demo opens its window without taking the focus, loads its font and test texture, draws 120 frames of every
	# page and quits; exit 3 when anything logged an error; no display: skipped
	add_test(NAME lampe_smoke COMMAND lampe_demo --frames 120 --background)
	set_tests_properties(lampe_smoke PROPERTIES
		SKIP_RETURN_CODE 77
		TIMEOUT 60
		WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
	)

	# The GUI capture: the demo without a frame limit, one capture request for the widget page, the demo stopped by its
	# process id; the PNG and the dump exist and the dump reports no layout problem on that page; no display: skipped
	add_test(NAME lampe_capture
		COMMAND bash ${CMAKE_CURRENT_LIST_DIR}/tests/capture_check.sh
			$<TARGET_FILE:lampe_demo> ${CMAKE_CURRENT_LIST_DIR}/tools/gui_capture.sh
	)
	set_tests_properties(lampe_capture PROPERTIES
		SKIP_RETURN_CODE 77
		TIMEOUT 60
	)

	# Unit tests that run ImGui without a window (no display needed)
	add_executable(lampe_unit ${CMAKE_CURRENT_LIST_DIR}/tests/unit_tests.cpp)
	target_link_libraries(lampe_unit PRIVATE Lampe::lampe)
	# Lampe's own src/ for the private headers whose functions are checked without OpenGL (Texture_Private.hpp)
	target_include_directories(lampe_unit PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src)
	add_test(NAME lampe_unit COMMAND lampe_unit)
	set_tests_properties(lampe_unit PROPERTIES TIMEOUT 30)
endif()
