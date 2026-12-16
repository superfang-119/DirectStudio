# Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
# Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

add_executable(directstudio-cli
    src/main.cpp
)

target_link_libraries(directstudio-cli PRIVATE
    directstudio_core_lib
    directstudio_mcp_lib
)

if(MSVC)
    target_compile_options(directstudio-cli PRIVATE /W4 /utf-8 /EHsc)
endif()
