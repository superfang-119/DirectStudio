// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#pragma once

#include <string>
#include <vector>

#include "directstudio/studio_types.hpp"

namespace directstudio {

struct DirectCutExportResult {
    bool ok = false;
    std::string room_path;
    int exported_shots = 0;
    int exported_video_clips = 0;
    int exported_audio_clips = 0;
    int exported_markers = 0;
    double total_duration_sec = 0.0;
    std::string error;
};

struct DirectCutNotifyResult {
    bool reachable = false;
    bool opened = false;
    int http_status = 0;
    std::string message;
};

class DirectCutBridge {
public:
    /// Exports active takes (or latest takes) from StudioProject into a valid DirectCut `.room`/`.dcut` file.
    static DirectCutExportResult export_to_room(
        const StudioProject& project,
        const std::string& out_room_path,
        bool use_selected_or_latest_take = true);

    /// Reads back and verifies structural integrity of an exported `.room`/`.dcut` via `directcut::load_room_file`.
    static bool verify_room_roundtrip(
        const std::string& room_path,
        int expected_video_clips,
        std::string* out_error = nullptr);

    /// Sends JSON-RPC 2.0 `tools/call` (`open_project`) to a running DirectCut MCP server.
    static DirectCutNotifyResult notify_directcut_open(
        const std::string& room_path,
        const std::string& directcut_mcp_url = "http://127.0.0.1:47920/mcp");
};

} // namespace directstudio
