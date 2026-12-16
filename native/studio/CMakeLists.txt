# Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
# Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

add_library(directstudio_core_lib STATIC
    src/studio_types.cpp
    src/studio_model.cpp
    src/prompt_compiler.cpp
    src/studio_audit.cpp
    src/studio_templates.cpp
    src/kitty_preview.cpp
    src/tela_runtime.cpp
    src/directcut_bridge.cpp
)

target_include_directories(directstudio_core_lib PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(directstudio_core_lib PUBLIC
    directcut_core_lib
    nlohmann_json
)

if(WIN32)
    target_link_libraries(directstudio_core_lib PUBLIC
        winhttp
        ws2_32
    )
endif()

if(MSVC)
    target_compile_options(directstudio_core_lib PRIVATE /W4 /utf-8 /EHsc)
else()
    target_compile_options(directstudio_core_lib PRIVATE -Wall -Wextra)
endif()
