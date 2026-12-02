# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Leo Becker
#
# lampe_build: the library and the demo compile, and Lampe stands alone.
#   1. builds the targets lampe and lampe_demo in the current build directory;
#   2. no include path of any compiled file (compile_commands.json) outside Lampe's own folders names Stacato or
#      Brezel;
#   3. no #include in Lampe's own sources names Stacato, Brezel or pch.h.
# Run as: cmake -DLAMPE_SOURCE_DIR=... -DLAMPE_BINARY_DIR=... -P check_build.cmake

foreach(var LAMPE_SOURCE_DIR LAMPE_BINARY_DIR)
	if(NOT DEFINED ${var})
		message(FATAL_ERROR "lampe_build: ${var} is not set")
	endif()
endforeach()
get_filename_component(sourceDir "${LAMPE_SOURCE_DIR}" REALPATH)
get_filename_component(binaryDir "${LAMPE_BINARY_DIR}" REALPATH)

# 1. The build
execute_process(
	COMMAND ${CMAKE_COMMAND} --build "${binaryDir}" --target lampe lampe_demo
	RESULT_VARIABLE buildResult
	OUTPUT_VARIABLE buildOutput
	ERROR_VARIABLE buildOutput
)
if(NOT buildResult EQUAL 0)
	message(FATAL_ERROR "lampe_build: the build failed:\n${buildOutput}")
endif()
message(STATUS "lampe_build: lampe and lampe_demo built")

# 2. The include paths
set(commandsFile "${binaryDir}/compile_commands.json")
if(NOT EXISTS "${commandsFile}")
	message(FATAL_ERROR "lampe_build: ${commandsFile} missing (CMAKE_EXPORT_COMPILE_COMMANDS is set by Lampe's top level)")
endif()
file(READ "${commandsFile}" commands)
string(JSON entryCount LENGTH "${commands}")
math(EXPR lastEntry "${entryCount} - 1")
set(pathCount 0)
set(offenders "")
foreach(i RANGE ${lastEntry})
	string(JSON command ERROR_VARIABLE jsonError GET "${commands}" ${i} command)
	if(jsonError)
		message(FATAL_ERROR "lampe_build: entry ${i} of compile_commands.json has no command")
	endif()
	string(REGEX MATCHALL "(-I|-isystem |-iquote |-F)[^ ]+" flags "${command}")
	foreach(flag IN LISTS flags)
		string(REGEX REPLACE "^(-I|-isystem |-iquote |-F)" "" path "${flag}")
		math(EXPR pathCount "${pathCount} + 1")
		get_filename_component(path "${path}" REALPATH)
		string(FIND "${path}" "${sourceDir}" inSource)
		string(FIND "${path}" "${binaryDir}" inBinary)
		if(inSource EQUAL 0 OR inBinary EQUAL 0)
			continue()
		endif()
		string(TOLOWER "${path}" lowerPath)
		if(lowerPath MATCHES "stacato|brezel")
			list(APPEND offenders "${path}")
		endif()
	endforeach()
endforeach()
if(offenders)
	list(REMOVE_DUPLICATES offenders)
	message(FATAL_ERROR "lampe_build: include paths naming Stacato or Brezel: ${offenders}")
endif()
message(STATUS "lampe_build: ${entryCount} compiled files, ${pathCount} include flags, none names Stacato or Brezel")

# 3. Lampe's own #include lines
file(GLOB_RECURSE ownSources
	"${sourceDir}/include/*" "${sourceDir}/src/*" "${sourceDir}/demo/*" "${sourceDir}/tests/*.cpp"
	"${sourceDir}/tests/*.hpp")
set(badIncludes "")
foreach(file IN LISTS ownSources)
	file(STRINGS "${file}" includeLines REGEX "^[ \t]*#[ \t]*include")
	foreach(line IN LISTS includeLines)
		string(TOLOWER "${line}" lowerLine)
		if(lowerLine MATCHES "stacato|brezel|pch\\.h")
			list(APPEND badIncludes "${file}: ${line}")
		endif()
	endforeach()
endforeach()
if(badIncludes)
	message(FATAL_ERROR "lampe_build: forbidden includes:\n${badIncludes}")
endif()
list(LENGTH ownSources ownCount)
message(STATUS "lampe_build: ${ownCount} Lampe source files, no include of Stacato, Brezel or pch.h")
