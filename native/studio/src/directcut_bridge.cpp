// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/directcut_bridge.hpp"

#include <algorithm>
#include <filesystem>

#include "directcut/room_io.hpp"
#include "directcut/types.hpp"
#include "directstudio/tela_runtime.hpp"

namespace fs = std::filesystem;

namespace directstudio {

namespace {

std::string filename_stem_utf8(const std::string& path) {
    const fs::path p = directcut::utf8_to_path(path);
    return directcut::path_to_utf8(p.filename());
}

} // namespace

DirectCutExportResult DirectCutBridge::export_to_room(
    const StudioProject& project,
    const std::string& out_room_path,
    bool use_selected_or_latest_take) {
    DirectCutExportResult res;
    res.room_path = out_room_path;

    try {
        directcut::SavedDocument doc;
        doc.version = 1;
        doc.project = directcut::Project::make_default();
        doc.project.width = project.target_width > 0 ? project.target_width : 1920;
        doc.project.height = project.target_height > 0 ? project.target_height : 1080;
        doc.project.fps = project.target_fps > 0.0 ? project.target_fps : 24.0;
        doc.project.export_name = project.name;

        const std::string& v1_id = doc.project.video_tracks.at(0).id;
        const std::string& a1_id = doc.project.audio_tracks.at(0).id;
        std::vector<directcut::Marker> markers;

        double cursor = 0.0;
        for (const auto& shot : project.shots) {
            const ShotTake* take = nullptr;
            if (use_selected_or_latest_take) {
                take = shot.resolved_take();
            } else if (shot.active_take_id.has_value()) {
                take = shot.find_take(*shot.active_take_id);
            }
            if (!take || take->output_path.empty()) continue;

            const double dur = (take->duration_sec > 0.01)
                ? take->duration_sec
                : (shot.mode == ShotMode::Image ? 3.0 : std::max(0.5, static_cast<double>(shot.frames) / std::max(1.0, shot.fps)));
            const double snapped_dur = std::max(1.0 / doc.project.fps, doc.project.snap_frame(dur));

            directcut::MediaAsset asset;
            asset.id = directcut::generate_uuid();
            asset.path = take->output_path;
            asset.name = shot.code + " · " + (shot.title.empty() ? filename_stem_utf8(take->output_path) : shot.title);
            asset.kind = (shot.mode == ShotMode::Image) ? directcut::MediaKind::Image : directcut::MediaKind::Video;
            asset.duration = snapped_dur;
            asset.width = take->width > 0 ? take->width : doc.project.width;
            asset.height = take->height > 0 ? take->height : doc.project.height;
            asset.fps = shot.fps > 0.0 ? shot.fps : doc.project.fps;
            asset.has_audio = (shot.mode != ShotMode::Image) && take->has_audio;
            doc.project.assets.push_back(asset);

            const std::string link_id = asset.has_audio ? directcut::generate_uuid() : std::string{};

            directcut::Clip vclip;
            vclip.id = directcut::generate_uuid();
            vclip.track_id = v1_id;
            vclip.kind = (shot.mode == ShotMode::Image) ? directcut::ClipKind::Image : directcut::ClipKind::Video;
            vclip.asset_id = asset.id;
            vclip.start = cursor;
            vclip.duration = snapped_dur;
            if (!link_id.empty()) vclip.link_id = link_id;
            doc.project.clips.push_back(std::move(vclip));
            ++res.exported_video_clips;

            if (asset.has_audio) {
                directcut::Clip aclip;
                aclip.id = directcut::generate_uuid();
                aclip.track_id = a1_id;
                aclip.kind = directcut::ClipKind::Audio;
                aclip.asset_id = asset.id;
                aclip.start = cursor;
                aclip.duration = snapped_dur;
                aclip.link_id = link_id;
                doc.project.clips.push_back(std::move(aclip));
                ++res.exported_audio_clips;
            }

            directcut::Marker mk;
            mk.id = directcut::generate_uuid();
            mk.time = cursor;
            mk.name = shot.code + (shot.title.empty() ? "" : (" " + shot.title));
            mk.tint = "blue";
            markers.push_back(std::move(mk));
            ++res.exported_markers;

            cursor = doc.project.snap_frame(cursor + snapped_dur);
            ++res.exported_shots;
        }

        if (!markers.empty()) {
            doc.project.markers = std::move(markers);
        }

        const fs::path room_p = directcut::utf8_to_path(out_room_path);
        if (room_p.has_parent_path()) {
            doc.project.stamp_relative_paths(directcut::path_to_utf8(room_p.parent_path()));
        }
        directcut::save_room_file(out_room_path, doc);

        res.total_duration_sec = cursor;
        res.ok = true;
    } catch (const std::exception& e) {
        res.ok = false;
        res.error = e.what();
    }
    return res;
}

bool DirectCutBridge::verify_room_roundtrip(
    const std::string& room_path,
    int expected_video_clips,
    std::string* out_error) {
    try {
        const directcut::SavedDocument loaded = directcut::load_room_file(room_path);
        int video_count = 0;
        for (const auto& c : loaded.project.clips) {
            if (c.kind == directcut::ClipKind::Video || c.kind == directcut::ClipKind::Image) {
                ++video_count;
            }
        }
        if (video_count != expected_video_clips) {
            if (out_error) {
                *out_error = "Clip count mismatch after roundtrip: expected " + std::to_string(expected_video_clips)
                    + ", got " + std::to_string(video_count);
            }
            return false;
        }
        if (loaded.project.video_tracks.empty() || loaded.project.audio_tracks.empty()) {
            if (out_error) *out_error = "Missing default V1/A1 tracks in exported .room";
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        if (out_error) *out_error = e.what();
        return false;
    }
}

DirectCutNotifyResult DirectCutBridge::notify_directcut_open(
    const std::string& room_path,
    const std::string& directcut_mcp_url) {
    DirectCutNotifyResult out;
    const nlohmann::json req = {
        {"jsonrpc", "2.0"},
        {"id", "directstudio-open-1"},
        {"method", "tools/call"},
        {"params", {
            {"name", "open_project"},
            {"arguments", {{"path", room_path}}}
        }}
    };
    const HttpResponse hr = http_post_json(
        directcut_mcp_url,
        req,
        {{"Accept", "application/json, text/event-stream"}},
        3000);
    out.http_status = hr.status_code;
    if (!hr.error.empty() || hr.status_code == 0) {
        out.reachable = false;
        out.opened = false;
        out.message = hr.error.empty() ? "DirectCut MCP server not reachable" : hr.error;
        return out;
    }
    out.reachable = true;
    out.opened = (hr.status_code >= 200 && hr.status_code < 300 && hr.body.find("\"error\"") == std::string::npos);
    out.message = hr.body;
    return out;
}

} // namespace directstudio
