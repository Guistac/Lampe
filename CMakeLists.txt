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
	${CMAKE_CURRENT_LIST_DIR}/src/Gui.cpp
	${CMAKE_CURRENT_LIST_DIR}/src/Log.cpp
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
	add_executable(lampe_demo ${CMAKE_CURRENT_LIST_DIR}/demo/main.cpp)
	target_link_libraries(lampe_demo PRIVATE Lampe::lampe)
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

	# The demo opens its window without taking the focus, draws 120 frames and quits; no display: skipped
	add_test(NAME lampe_smoke COMMAND lampe_demo --frames 120 --background)
	set_tests_properties(lampe_smoke PROPERTIES
		SKIP_RETURN_CODE 77
		TIMEOUT 60
		WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
	)
endif()
