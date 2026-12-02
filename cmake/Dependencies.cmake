# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Leo Becker
#
# Lampe's libraries and their targets. Each library is a submodule under deps/, pinned at the commit Stacato pinned
# on 2026-12-02; glad is three generated files checked in. Each upgrade is a change of its own.
#
#   glfw              GLFW, the fork github.com/Guistac/glfw (upstream 3.3-dev plus the trackpad zoom and rotate
#                     callbacks and the macOS open-file callback and getter)
#   glad              the OpenGL loader (glad 0.1.36, gl 4.6 compatibility)
#   imgui             Dear ImGui (docking branch) with its GLFW and OpenGL 3 backends
#   implot            ImPlot, on the imgui target
#   imgui_node_editor the node editor, on the imgui target, for an app that links it (lampe does not)
#   nfd               nativefiledialog-extended
#   stb               stb (header only)

set(LAMPE_DEPS_DIR ${CMAKE_CURRENT_LIST_DIR}/../deps)

# GLFW's and nfd's CMake files declare minimum versions that CMake 4 no longer accepts
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)


# ======= GLFW ========

set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
add_subdirectory(${LAMPE_DEPS_DIR}/glfw ${CMAKE_CURRENT_BINARY_DIR}/deps/glfw EXCLUDE_FROM_ALL)


# ======= glad ========

add_library(glad STATIC
	${LAMPE_DEPS_DIR}/glad/src/glad.c
	${LAMPE_DEPS_DIR}/glad/include/glad/glad.h
	${LAMPE_DEPS_DIR}/glad/include/KHR/khrplatform.h
)
target_include_directories(glad PUBLIC ${LAMPE_DEPS_DIR}/glad/include)
target_link_libraries(glad PRIVATE ${CMAKE_DL_LIBS})


# ======= Dear ImGui ========

set(LAMPE_IMGUI_DIR ${LAMPE_DEPS_DIR}/imgui)
add_library(imgui STATIC
	${LAMPE_IMGUI_DIR}/imgui.cpp
	${LAMPE_IMGUI_DIR}/imgui_draw.cpp
	${LAMPE_IMGUI_DIR}/imgui_widgets.cpp
	${LAMPE_IMGUI_DIR}/imgui_tables.cpp
	${LAMPE_IMGUI_DIR}/imgui_demo.cpp
	${LAMPE_IMGUI_DIR}/backends/imgui_impl_glfw.cpp
	${LAMPE_IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui PUBLIC
	${LAMPE_IMGUI_DIR}
	${LAMPE_IMGUI_DIR}/backends
)
target_link_libraries(imgui PUBLIC glfw PRIVATE ${CMAKE_DL_LIBS})
# The GUI capture's item hooks (D-258 point 3): PUBLIC, so that every file including imgui_internal.h, ImPlot and the
# node editor included, sees the same ImGuiContext layout. The four hook functions are defined in Lampe's
# src/Capture.cpp; ImGui calls them only while a capture collects items.
target_compile_definitions(imgui PUBLIC IMGUI_ENABLE_TEST_ENGINE)
if(LAMPE_IMGUI_USER_CONFIG)
	# PUBLIC: every file that includes imgui.h, ImPlot and the node editor included, sees the same configuration
	target_compile_definitions(imgui PUBLIC IMGUI_USER_CONFIG="${LAMPE_IMGUI_USER_CONFIG}")
endif()


# ======= ImPlot ========

set(LAMPE_IMPLOT_DIR ${LAMPE_DEPS_DIR}/implot)
add_library(implot STATIC
	${LAMPE_IMPLOT_DIR}/implot.cpp
	${LAMPE_IMPLOT_DIR}/implot_items.cpp
	${LAMPE_IMPLOT_DIR}/implot_demo.cpp
)
target_include_directories(implot PUBLIC ${LAMPE_IMPLOT_DIR})
target_link_libraries(implot PUBLIC imgui)


# ======= The node editor ========

set(LAMPE_NODE_EDITOR_DIR ${LAMPE_DEPS_DIR}/imgui-node-editor)
add_library(imgui_node_editor STATIC
	${LAMPE_NODE_EDITOR_DIR}/crude_json.cpp
	${LAMPE_NODE_EDITOR_DIR}/imgui_canvas.cpp
	${LAMPE_NODE_EDITOR_DIR}/imgui_node_editor.cpp
	${LAMPE_NODE_EDITOR_DIR}/imgui_node_editor_api.cpp
)
target_include_directories(imgui_node_editor PUBLIC ${LAMPE_NODE_EDITOR_DIR})
target_link_libraries(imgui_node_editor PUBLIC imgui)


# ======= nativefiledialog-extended ========

add_subdirectory(${LAMPE_DEPS_DIR}/nativefiledialog-extended ${CMAKE_CURRENT_BINARY_DIR}/deps/nfd EXCLUDE_FROM_ALL)
if(APPLE)
	# macOS deprecation warnings inside nfd, silenced without changing the submodule
	target_compile_options(nfd PRIVATE -Wno-deprecated-declarations)
endif()


# ======= stb ========

add_library(stb INTERFACE)
target_include_directories(stb INTERFACE ${LAMPE_DEPS_DIR}/stb)
