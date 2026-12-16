# Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
# Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

# Built via cmake-js when DIRECTSTUDIO_BUILD_ADDON=ON
set(NODE_ADDON_API_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../node_modules/node-addon-api")
if(NOT EXISTS "${NODE_ADDON_API_DIR}/napi.h")
    execute_process(
        COMMAND node -p "require('path').resolve(require('node-addon-api').include_dir)"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../.."
        OUTPUT_VARIABLE NODE_ADDON_API_DIR
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
endif()

add_library(directstudio_addon SHARED
    src/studio_addon.cpp
    ${CMAKE_JS_SRC}
)

set_target_properties(directstudio_addon PROPERTIES
    PREFIX ""
    SUFFIX ".node"
    OUTPUT_NAME "directstudio_core"
)

target_include_directories(directstudio_addon PRIVATE
    ${CMAKE_JS_INC}
    "${NODE_ADDON_API_DIR}"
)

target_compile_definitions(directstudio_addon PRIVATE
    NAPI_VERSION=8
    NAPI_CPP_EXCEPTIONS
)

target_link_libraries(directstudio_addon PRIVATE
    ${CMAKE_JS_LIB}
    directstudio_core_lib
    directstudio_mcp_lib
)

if(MSVC)
    target_compile_options(directstudio_addon PRIVATE /W4 /utf-8 /EHsc)
elseif(APPLE)
    set_target_properties(directstudio_addon PROPERTIES BUILD_RPATH "@loader_path" INSTALL_RPATH "@loader_path")
elseif(UNIX)
    set_target_properties(directstudio_addon PROPERTIES BUILD_RPATH "\$ORIGIN" INSTALL_RPATH "\$ORIGIN")
endif()
