cmake_minimum_required(VERSION 3.21)

project(DualTelekinesisVR VERSION 1.9.0 LANGUAGES CXX)

# Build with CommonLibSSE-NG (all runtimes enabled so NG prebuilt library works; runtime guards for VR)
option(ENABLE_SKYRIM_SE "Build against the Skyrim SE runtime" ON)
option(ENABLE_SKYRIM_AE "Build against the Skyrim AE runtime" ON)
option(ENABLE_SKYRIM_VR "Build against the Skyrim VR runtime" ON)

configure_file(
	"${CMAKE_CURRENT_SOURCE_DIR}/src/Version.h.in"
	"${CMAKE_CURRENT_BINARY_DIR}/generated/Version.h"
	@ONLY
)

set(COMMONLIBSSE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/CommonLibSSE")
if(NOT EXISTS "${COMMONLIBSSE_DIR}/CMakeLists.txt")
	find_package(Git REQUIRED)
	message(STATUS "Cloning alandtse/CommonLibSSE-NG (tag v22.2.0)...")
	execute_process(
		COMMAND "${GIT_EXECUTABLE}" clone --branch v22.2.0 --depth 1 --recurse-submodules --shallow-submodules
			https://github.com/alandtse/CommonLibSSE-NG "${COMMONLIBSSE_DIR}"
		RESULT_VARIABLE _clsse_clone_result
	)
	if(NOT _clsse_clone_result EQUAL 0)
		message(FATAL_ERROR "Failed to clone CommonLibSSE-NG.")
	endif()
endif()

set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${COMMONLIBSSE_DIR}" CommonLibSSE)

find_package(spdlog CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

set(SOURCES
	src/PCH.h
	src/Version.h.in
	src/Config.h
	src/Config.cpp
	src/SpellManager.h
	src/SpellManager.cpp
	src/Crush.h
	src/CrushPose.cpp
	src/CrushPose.h
	src/GripInput.h
	src/ForceCrush.h
	src/ForceCrush.cpp
	src/PhysicsUtils.h
	src/PhysicsUtils.cpp
	src/TelekinesisController.h
	src/TelekinesisController.cpp
	src/Plugin.cpp
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${SOURCES})

add_library(${PROJECT_NAME} SHARED ${SOURCES})

target_include_directories(${PROJECT_NAME}
	PRIVATE
		src
		"${CMAKE_CURRENT_BINARY_DIR}/generated"
)

target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)
target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)

if(MSVC)
	target_compile_options(${PROJECT_NAME} PRIVATE /W4 /permissive- /EHsc /utf-8 /Zc:preprocessor)
endif()

target_link_libraries(${PROJECT_NAME}
	PRIVATE
		CommonLibSSE::CommonLibSSE
		spdlog::spdlog
		nlohmann_json::nlohmann_json
)

set_target_properties(${PROJECT_NAME} PROPERTIES
	PREFIX ""
	OUTPUT_NAME "${PROJECT_NAME}"
)

if(DEFINED MOD_OUTPUT_FOLDER)
	add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory "${MOD_OUTPUT_FOLDER}/SKSE/Plugins"
		COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:${PROJECT_NAME}>" "${MOD_OUTPUT_FOLDER}/SKSE/Plugins/"
		COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/dist/DualTelekinesisVR.ini" "${MOD_OUTPUT_FOLDER}/SKSE/Plugins/"
	)
endif()
