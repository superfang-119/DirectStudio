# Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
# Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

cmake_minimum_required(VERSION 3.24)
project(DirectStudioNative VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(WIN32)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

option(DIRECTSTUDIO_BUILD_CLI "Build headless directstudio-cli (--selftest / --doctor / --serve / --mcp)" ON)
option(DIRECTSTUDIO_BUILD_ADDON "Build DirectStudio Node-API v8 addon (directstudio_core.node)" OFF)

set(DIRECTSTUDIO_THIRD_PARTY "${CMAKE_CURRENT_SOURCE_DIR}/../third_party")

# nlohmann/json (MIT)
if(NOT EXISTS "${DIRECTSTUDIO_THIRD_PARTY}/nlohmann/json.hpp")
    message(FATAL_ERROR "Missing third_party/nlohmann/json.hpp. Run: pwsh -File scripts/fetch-deps.ps1")
endif()
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE "${DIRECTSTUDIO_THIRD_PARTY}")

# Shared .room / .dcut data structures & roundtrip verifier (from directcut_core_lib)
add_subdirectory(core)
add_subdirectory(studio)
add_subdirectory(studio_mcp)

if(DIRECTSTUDIO_BUILD_CLI)
    add_subdirectory(studio_cli)
endif()

if(DIRECTSTUDIO_BUILD_ADDON)
    add_subdirectory(studio_addon)
endif()
