// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/studio_model.hpp"

#include <algorithm>
#include <set>
#include <unordered_map>

#include "directcut/room_io.hpp"
#include "directstudio/prompt_compiler.hpp"

namespace directstudio {

StudioModel::StudioModel(StudioProject initial) : project_(std::move(initial)) {
    project_.sanitize();
}

void StudioModel::reset(StudioProject next, std::string path) {
    next.sanitize();
    project_ = std::move(next);
    file_path_ = std::move(path);
    undo_stack_.clear();
    redo_stack_.clear();
    tx_snapshot_.reset();
    tx_mutated_ = false;
}

void StudioModel::push_undo_snapshot() {
    if (tx_snapshot_.has_value()) {
        tx_mutated_ = true;
        return;
    }
    undo_stack_.push_back(project_);
    if (undo_stack_.size() > kMaxUndoSteps) {
        undo_stack_.erase(undo_stack_.begin());
    }
    redo_stack_.clear();
}

bool StudioModel::undo() {
    if (undo_stack_.empty()) return false;
    redo_stack_.push_back(project_);
    if (redo_stack_.size() > kMaxUndoSteps) {
        redo_stack_.erase(redo_stack_.begin());
    }
    project_ = std::move(undo_stack_.back());
    undo_stack_.pop_back();
    return true;
}

bool StudioModel::redo() {
    if (redo_stack_.empty()) return false;
    undo_stack_.push_back(project_);
    if (undo_stack_.size() > kMaxUndoSteps) {
        undo_stack_.erase(undo_stack_.begin());
    }
    project_ = std::move(redo_stack_.back());
    redo_stack_.pop_back();
    return true;
}

void StudioModel::begin_transaction(const std::string& label) {
    (void)label;
    tx_snapshot_ = project_;
    tx_mutated_ = false;
}

void StudioModel::commit_transaction() {
    if (!tx_snapshot_.has_value()) return;
    if (tx_mutated_) {
        undo_stack_.push_back(std::move(*tx_snapshot_));
        if (undo_stack_.size() > kMaxUndoSteps) {
            undo_stack_.erase(undo_stack_.begin());
        }
        redo_stack_.clear();
    }
    tx_snapshot_.reset();
    tx_mutated_ = false;
}

bool StudioModel::rollback_transaction() {
    if (!tx_snapshot_.has_value()) return false;
    project_ = std::move(*tx_snapshot_);
    tx_snapshot_.reset();
    tx_mutated_ = false;
    return true;
}

std::string StudioModel::next_shot_code() const {
    int max_n = 0;
    for (const auto& s : project_.shots) {
        if (s.code.size() >= 2 && (s.code[0] == 'S' || s.code[0] == 's')) {
            try {
                max_n = std::max(max_n, std::stoi(s.code.substr(1)));
            } catch (...) {
            }
        }
    }
    const int next = std::max(max_n + 1, static_cast<int>(project_.shots.size()) + 1);
    std::string num = std::to_string(next);
    if (num.size() == 1) num = "0" + num;
    return "S" + num;
}

std::string StudioModel::add_asset(StudioAsset asset) {
    push_undo_snapshot();
    if (asset.id.empty()) asset.id = directcut::generate_uuid();
    const std::string id = asset.id;
    project_.assets.push_back(std::move(asset));
    return id;
}

bool StudioModel::update_asset(const std::string& asset_id, const nlohmann::json& patch) {
    StudioAsset* a = project_.find_asset_mut(asset_id);
    if (!a || !patch.is_object()) return false;
    push_undo_snapshot();
    if (patch.contains("name") && patch.at("name").is_string()) a->name = patch.at("name").get<std::string>();
    if (patch.contains("filePath") && patch.at("filePath").is_string()) a->file_path = patch.at("filePath").get<std::string>();
    if (patch.contains("refmodPath") && patch.at("refmodPath").is_string()) a->refmod_path = patch.at("refmodPath").get<std::string>();
    if (patch.contains("prompt") && patch.at("prompt").is_string()) a->prompt = patch.at("prompt").get<std::string>();
    if (patch.contains("tags") && patch.at("tags").is_array()) a->tags = patch.at("tags").get<std::vector<std::string>>();
    if (patch.contains("kind") && patch.at("kind").is_string()) {
        if (auto k = parse_asset_kind(patch.at("kind").get<std::string>())) a->kind = *k;
    }
    return true;
}

bool StudioModel::delete_asset(const std::string& asset_id) {
    auto it = std::find_if(project_.assets.begin(), project_.assets.end(), [&](const StudioAsset& a) {
        return a.id == asset_id;
    });
    if (it == project_.assets.end()) return false;
    push_undo_snapshot();
    project_.assets.erase(it);
    for (auto& s : project_.shots) {
        if (s.first_frame_asset_id == asset_id) s.first_frame_asset_id.reset();
        if (s.last_frame_asset_id == asset_id)  s.last_frame_asset_id.reset();
        if (s.motion_video_asset_id == asset_id) s.motion_video_asset_id.reset();
        s.refs.erase(std::remove_if(s.refs.begin(), s.refs.end(), [&](const ShotRefBinding& r) {
            return r.asset_id == asset_id;
        }), s.refs.end());
    }
    return true;
}

std::string StudioModel::add_shot(StudioShot shot, int insert_index) {
    push_undo_snapshot();
    if (shot.id.empty()) shot.id = directcut::generate_uuid();
    if (shot.code.empty()) shot.code = next_shot_code();
    const std::string id = shot.id;
    if (insert_index < 0 || insert_index >= static_cast<int>(project_.shots.size())) {
        project_.shots.push_back(std::move(shot));
    } else {
        project_.shots.insert(project_.shots.begin() + insert_index, std::move(shot));
    }
    project_.sanitize();
    return id;
}

bool StudioModel::update_shot(const std::string& shot_id, const nlohmann::json& patch) {
    StudioShot* s = project_.find_shot_mut(shot_id);
    if (!s || !patch.is_object()) return false;
    push_undo_snapshot();
    if (patch.contains("code") && patch.at("code").is_string())   s->code = patch.at("code").get<std::string>();
    if (patch.contains("title") && patch.at("title").is_string()) s->title = patch.at("title").get<std::string>();
    if (patch.contains("prompt") && patch.at("prompt").is_string()) s->prompt = patch.at("prompt").get<std::string>();
    if (patch.contains("audioPrompt") && patch.at("audioPrompt").is_string()) s->audio_prompt = patch.at("audioPrompt").get<std::string>();
    if (patch.contains("speaker") && patch.at("speaker").is_string()) s->speaker = patch.at("speaker").get<std::string>();
    if (patch.contains("dialogue") && patch.at("dialogue").is_string()) s->dialogue = patch.at("dialogue").get<std::string>();
    if (patch.contains("mode") && patch.at("mode").is_string()) {
        if (auto m = parse_shot_mode(patch.at("mode").get<std::string>())) s->mode = *m;
    }
    if (patch.contains("preferredTier") && patch.at("preferredTier").is_string()) {
        if (auto t = parse_quality_tier(patch.at("preferredTier").get<std::string>())) s->preferred_tier = *t;
    }
    if (patch.contains("width") && patch.at("width").is_number_integer())   s->width = patch.at("width").get<int>();
    if (patch.contains("height") && patch.at("height").is_number_integer()) s->height = patch.at("height").get<int>();
    if (patch.contains("videoResolution") && patch.at("videoResolution").is_string()) {
        s->video_resolution = patch.at("videoResolution").get<std::string>();
    }
    if (patch.contains("videoAspectRatio") && patch.at("videoAspectRatio").is_string()) {
        s->video_aspect_ratio = patch.at("videoAspectRatio").get<std::string>();
    }
    if ((patch.contains("videoResolution") || patch.contains("videoAspectRatio")) &&
        !patch.contains("width") && !patch.contains("height") &&
        s->video_resolution != "custom" && s->mode != ShotMode::Image) {
        const auto dims = resolve_video_preset_dims(s->video_resolution, s->video_aspect_ratio);
        s->width = dims.first;
        s->height = dims.second;
    }
    if (patch.contains("frames") && patch.at("frames").is_number_integer()) s->frames = patch.at("frames").get<int>();
    if (patch.contains("fps") && patch.at("fps").is_number())               s->fps = patch.at("fps").get<double>();
    if (patch.contains("durationSec") && patch.at("durationSec").is_number() && !patch.contains("frames")) {
        s->frames = frames_from_duration_sec(patch.at("durationSec").get<double>(), s->fps);
    }
    if (patch.contains("steps") && patch.at("steps").is_number_integer())   s->steps = patch.at("steps").get<int>();
    if (patch.contains("seed") && patch.at("seed").is_number_integer())     s->seed = patch.at("seed").get<int64_t>();
    if (patch.contains("spark") && patch.at("spark").is_boolean())          s->spark = patch.at("spark").get<bool>();
    if (patch.contains("generateAudio") && patch.at("generateAudio").is_boolean()) s->generate_audio = patch.at("generateAudio").get<bool>();
    if (patch.contains("dials") && patch.at("dials").is_array())            s->dials = patch.at("dials").get<std::vector<std::string>>();
    if (patch.contains("sceneTag") && patch.at("sceneTag").is_string())    s->scene_tag = patch.at("sceneTag").get<std::string>();
    if (patch.contains("cutToNext")) {
        const auto& c = patch.at("cutToNext");
        if (c.is_null()) {
            s->cut_to_next = {};
        } else if (c.is_object()) {
            const std::string k = c.value("kind", s->cut_to_next.kind);
            if (k.empty()) {
                s->cut_to_next = {};
            } else {
                if (k == "action" || k == "reaction") s->cut_to_next.kind = k;
                if (c.contains("leadOut") && c.at("leadOut").is_string()) s->cut_to_next.lead_out = c.at("leadOut").get<std::string>();
                if (c.contains("nextFrame") && c.at("nextFrame").is_string()) s->cut_to_next.next_frame = c.at("nextFrame").get<std::string>();
                if (c.contains("match") && c.at("match").is_string()) s->cut_to_next.match = c.at("match").get<std::string>();
            }
        }
    }
    if (patch.contains("notes") && patch.at("notes").is_string())           s->notes = patch.at("notes").get<std::string>();
    if (patch.contains("imageModel") && patch.at("imageModel").is_string()) s->image_model = patch.at("imageModel").get<std::string>();
    if (patch.contains("customCheckpoint") && patch.at("customCheckpoint").is_string()) s->custom_checkpoint = patch.at("customCheckpoint").get<std::string>();
    if (patch.contains("loraPath") && patch.at("loraPath").is_string())     s->lora_path = patch.at("loraPath").get<std::string>();
    if (patch.contains("loraStrength") && patch.at("loraStrength").is_number()) s->lora_strength = patch.at("loraStrength").get<double>();
    if (patch.contains("sampler") && patch.at("sampler").is_string())       s->sampler = patch.at("sampler").get<std::string>();
    if (patch.contains("cfgScale") && patch.at("cfgScale").is_number())     s->cfg_scale = patch.at("cfgScale").get<double>();
    if (patch.contains("upscaleAfter") && patch.at("upscaleAfter").is_string()) s->upscale_after = patch.at("upscaleAfter").get<std::string>();
    if (patch.contains("firstFrameAssetId") && patch.at("firstFrameAssetId").is_string()) {
        const std::string v = patch.at("firstFrameAssetId").get<std::string>();
        if (v.empty()) s->first_frame_asset_id.reset();
        else s->first_frame_asset_id = v;
    }
    if (patch.contains("lastFrameAssetId") && patch.at("lastFrameAssetId").is_string()) {
        const std::string v = patch.at("lastFrameAssetId").get<std::string>();
        if (v.empty()) s->last_frame_asset_id.reset();
        else s->last_frame_asset_id = v;
    }
    if (patch.contains("motionVideoAssetId") && patch.at("motionVideoAssetId").is_string()) {
        const std::string v = patch.at("motionVideoAssetId").get<std::string>();
        if (v.empty()) s->motion_video_asset_id.reset();
        else s->motion_video_asset_id = v;
    }
    if (patch.contains("motionVideoPath") && patch.at("motionVideoPath").is_string()) {
        s->motion_video_path = patch.at("motionVideoPath").get<std::string>();
    }
    if (patch.contains("motionEngine") && patch.at("motionEngine").is_string()) {
        s->motion_engine = patch.at("motionEngine").get<std::string>();
    }
    if (patch.contains("motionStrength") && patch.at("motionStrength").is_number()) {
        s->motion_strength = std::clamp(patch.at("motionStrength").get<double>(), 0.1, 2.0);
    }
    if (patch.contains("motionEndPct") && patch.at("motionEndPct").is_number()) {
        s->motion_end_pct = std::clamp(patch.at("motionEndPct").get<double>(), 0.1, 1.0);
    }
    if (patch.contains("motionAudioMode") && patch.at("motionAudioMode").is_string()) {
        s->motion_audio_mode = patch.at("motionAudioMode").get<std::string>();
    }
    if (patch.contains("refCacheDna") && patch.at("refCacheDna").is_boolean()) {
        s->ref_cache_dna = patch.at("refCacheDna").get<bool>();
    }
    project_.sanitize();
    return true;
}

bool StudioModel::reorder_shots(const std::vector<std::string>& ordered_ids) {
    if (ordered_ids.empty()) return false;
    std::unordered_map<std::string, StudioShot> by_id;
    for (const auto& s : project_.shots) by_id[s.id] = s;
    std::vector<StudioShot> next;
    next.reserve(project_.shots.size());
    std::set<std::string> seen;
    for (const auto& id : ordered_ids) {
        auto it = by_id.find(id);
        if (it != by_id.end() && seen.insert(id).second) {
            next.push_back(it->second);
        }
    }
    for (const auto& s : project_.shots) {
        if (seen.insert(s.id).second) next.push_back(s);
    }
    if (next == project_.shots) return false;
    push_undo_snapshot();
    project_.shots = std::move(next);
    return true;
}

int StudioModel::delete_shots(const std::vector<std::string>& shot_ids) {
    std::set<std::string> targets(shot_ids.begin(), shot_ids.end());
    const size_t before = project_.shots.size();
    bool any = false;
    for (const auto& s : project_.shots) {
        if (targets.count(s.id)) {
            any = true;
            break;
        }
    }
    if (!any) return 0;
    push_undo_snapshot();
    project_.shots.erase(std::remove_if(project_.shots.begin(), project_.shots.end(), [&](const StudioShot& s) {
        return targets.count(s.id) > 0;
    }), project_.shots.end());
    return static_cast<int>(before - project_.shots.size());
}

bool StudioModel::bind_shot_refs(
    const std::string& shot_id,
    std::optional<std::string> first_frame_asset_id,
    std::optional<std::string> last_frame_asset_id,
    const std::vector<ShotRefBinding>& refs) {
    StudioShot* s = project_.find_shot_mut(shot_id);
    if (!s) return false;
    push_undo_snapshot();
    if (first_frame_asset_id.has_value()) {
        if (first_frame_asset_id->empty()) s->first_frame_asset_id.reset();
        else s->first_frame_asset_id = *first_frame_asset_id;
    }
    if (last_frame_asset_id.has_value()) {
        if (last_frame_asset_id->empty()) s->last_frame_asset_id.reset();
        else s->last_frame_asset_id = *last_frame_asset_id;
    }
    s->refs = refs;
    return true;
}

std::string StudioModel::add_take(const std::string& shot_id, ShotTake take, bool set_active) {
    StudioShot* s = project_.find_shot_mut(shot_id);
    if (!s) return {};
    push_undo_snapshot();
    if (take.id.empty()) take.id = directcut::generate_uuid();
    const std::string tid = take.id;
    s->takes.push_back(std::move(take));
    if (set_active || !s->active_take_id.has_value()) {
        s->active_take_id = tid;
    }
    return tid;
}

bool StudioModel::set_active_take(const std::string& shot_id, const std::string& take_id) {
    StudioShot* s = project_.find_shot_mut(shot_id);
    if (!s || s->find_take(take_id) == nullptr) return false;
    if (s->active_take_id == take_id) return true;
    push_undo_snapshot();
    s->active_take_id = take_id;
    return true;
}

bool StudioModel::delete_take(const std::string& shot_id, const std::string& take_id) {
    StudioShot* s = project_.find_shot_mut(shot_id);
    if (!s) return false;
    auto it = std::find_if(s->takes.begin(), s->takes.end(), [&](const ShotTake& t) {
        return t.id == take_id;
    });
    if (it == s->takes.end()) return false;
    push_undo_snapshot();
    s->takes.erase(it);
    if (s->active_take_id == take_id) {
        if (s->takes.empty()) s->active_take_id.reset();
        else s->active_take_id = s->takes.back().id;
    }
    return true;
}

namespace {

std::string asset_canvas_kind(AssetKind k) {
    switch (k) {
        case AssetKind::Character: return "character";
        case AssetKind::Prop:      return "prop";
        case AssetKind::Scene:     return "scene";
        case AssetKind::RefMod:    return "character";
        case AssetKind::Audio:     return "voice";
    }
    return "character";
}

StudioCanvasGraph build_synced_canvas_graph(const StudioProject& proj, bool force_layout) {
    StudioCanvasGraph out;
    out.revision = std::max<int64_t>(1, proj.canvas.revision);

    std::unordered_map<std::string, StudioCanvasNode> prev_by_id;
    for (const auto& n : proj.canvas.nodes) {
        prev_by_id[n.id] = n;
    }

    auto make_or_preserve = [&](const std::string& id,
                                const std::string& kind,
                                const std::string& ref_id,
                                const std::string& label,
                                double def_x,
                                double def_y,
                                nlohmann::json data) -> StudioCanvasNode {
        StudioCanvasNode node;
        node.id = id;
        node.kind = kind;
        node.ref_id = ref_id;
        node.label = label;
        node.width = 240.0;
        node.height = 132.0;
        node.data = std::move(data);
        auto it = prev_by_id.find(id);
        if (!force_layout && it != prev_by_id.end()) {
            node.x = it->second.x;
            node.y = it->second.y;
            node.width = it->second.width > 120.0 ? it->second.width : 240.0;
            node.height = it->second.height > 64.0 ? it->second.height : 132.0;
        } else {
            node.x = def_x;
            node.y = def_y;
        }
        return node;
    };

    std::set<std::string> valid_node_ids;
    int col0_idx = 0;
    int col1_idx = 0;
    for (const auto& a : proj.assets) {
        const std::string nid = "node_asset_" + a.id;
        const bool is_audio = (a.kind == AssetKind::Audio);
        const double x = is_audio ? 360.0 : 40.0;
        const double y = 40.0 + (is_audio ? col1_idx++ : col0_idx++) * 168.0;
        nlohmann::json nd = {
            {"assetKind", to_string(a.kind)},
            {"filePath", a.file_path},
            {"duration", a.duration},
            {"hasFile", !a.file_path.empty()}
        };
        out.nodes.push_back(make_or_preserve(
            nid,
            asset_canvas_kind(a.kind),
            a.id,
            a.name.empty() ? to_string(a.kind) : a.name,
            x,
            y,
            std::move(nd)));
        valid_node_ids.insert(nid);
    }

    int col2_idx = 0;
    for (const auto& s : proj.shots) {
        const std::string nid = "node_shot_" + s.id;
        const double x = 680.0;
        const double y = 40.0 + (col2_idx++) * 176.0;
        const auto* tk = s.resolved_take();
        nlohmann::json nd = {
            {"code", s.code},
            {"mode", to_string(s.mode)},
            {"resolution", s.video_resolution},
            {"aspectRatio", s.video_aspect_ratio},
            {"frames", s.frames},
            {"speaker", s.speaker},
            {"dialogue", s.dialogue},
            {"takeCount", s.takes.size()},
            {"hasTake", tk != nullptr},
            {"takePath", tk ? tk->output_path : ""}
        };
        out.nodes.push_back(make_or_preserve(
            nid,
            "shot",
            s.id,
            (s.code.empty() ? "Shot" : s.code) + " · " + (s.title.empty() ? "Untitled" : s.title),
            x,
            y,
            std::move(nd)));
        valid_node_ids.insert(nid);
    }

    if (!proj.subtitles.empty()) {
        const std::string sub_id = "node_subtitle_track";
        out.nodes.push_back(make_or_preserve(
            sub_id,
            "subtitle",
            "subtitles",
            "字幕轨 (" + std::to_string(proj.subtitles.size()) + " cues)",
            1040.0,
            40.0,
            {{"cueCount", proj.subtitles.size()}}));
        valid_node_ids.insert(sub_id);
    }

    const std::string exp_id = "node_export_master";
    out.nodes.push_back(make_or_preserve(
        exp_id,
        "export",
        "export",
        "FFmpeg 成片 / DirectCut .room",
        1040.0,
        proj.subtitles.empty() ? 40.0 : 220.0,
        {{"targetWidth", proj.target_width}, {"targetHeight", proj.target_height}, {"fps", proj.target_fps}}));
    valid_node_ids.insert(exp_id);

    // Preserve user custom nodes (e.g. script notes) whose IDs do not collide with managed prefixes
    for (const auto& prev_n : proj.canvas.nodes) {
        if (valid_node_ids.count(prev_n.id)) continue;
        if (prev_n.id.rfind("node_asset_", 0) == 0 ||
            prev_n.id.rfind("node_shot_", 0) == 0 ||
            prev_n.id == "node_subtitle_track" ||
            prev_n.id == "node_export_master") {
            continue;
        }
        out.nodes.push_back(prev_n);
        valid_node_ids.insert(prev_n.id);
    }

    std::set<std::string> edge_keys;
    auto push_edge = [&](const std::string& id,
                         const std::string& from_id,
                         const std::string& to_id,
                         const std::string& port) {
        if (!valid_node_ids.count(from_id) || !valid_node_ids.count(to_id)) return;
        const std::string key = from_id + "->" + to_id + ":" + port;
        if (!edge_keys.insert(key).second) return;
        out.edges.push_back({id, from_id, to_id, port});
    };

    for (size_t i = 0; i < proj.shots.size(); ++i) {
        const auto& s = proj.shots[i];
        const std::string shot_nid = "node_shot_" + s.id;
        if (s.first_frame_asset_id.has_value()) {
            const std::string src = "node_asset_" + *s.first_frame_asset_id;
            push_edge("edge_ff_" + s.id, src, shot_nid, "first_frame");
        }
        if (s.last_frame_asset_id.has_value()) {
            const std::string src = "node_asset_" + *s.last_frame_asset_id;
            push_edge("edge_lf_" + s.id, src, shot_nid, "last_frame");
        }
        for (const auto& r : s.refs) {
            const std::string src = "node_asset_" + r.asset_id;
            const std::string port = r.role.empty() ? "ref" : r.role;
            push_edge("edge_" + port + "_" + s.id + "_" + r.asset_id, src, shot_nid, port);
        }
        if (i + 1 < proj.shots.size()) {
            push_edge("edge_flow_" + s.id + "_" + proj.shots[i + 1].id,
                      shot_nid,
                      "node_shot_" + proj.shots[i + 1].id,
                      "flow");
        } else {
            push_edge("edge_export_" + s.id, shot_nid, exp_id, "flow");
        }
    }

    if (!proj.subtitles.empty()) {
        push_edge("edge_sub_export", "node_subtitle_track", exp_id, "subtitle");
    }

    // Preserve user-authored custom edges whose endpoints still exist
    for (const auto& prev_e : proj.canvas.edges) {
        if (prev_e.id.rfind("edge_", 0) == 0) continue;
        push_edge(prev_e.id, prev_e.from_node_id, prev_e.to_node_id, prev_e.port);
    }

    return out;
}

} // namespace

void StudioModel::sync_canvas_from_project(bool force_layout) {
    StudioCanvasGraph synced = build_synced_canvas_graph(project_, force_layout);
    if (synced == project_.canvas) {
        return;
    }
    push_undo_snapshot();
    project_.canvas = std::move(synced);
}

bool StudioModel::mutate_canvas(
    const nlohmann::json& ops,
    std::optional<int64_t> expected_revision,
    std::string* err_out) {
    if (!ops.is_object()) {
        if (err_out) *err_out = "mutate_canvas expects an object payload";
        return false;
    }
    const int64_t current_rev = std::max<int64_t>(1, project_.canvas.revision);
    if (expected_revision.has_value() && *expected_revision != current_rev) {
        if (err_out) {
            *err_out = "REVISION_CONFLICT: expected revision " + std::to_string(*expected_revision) +
                       " but current canvas revision is " + std::to_string(current_rev);
        }
        return false;
    }

    push_undo_snapshot();
    project_.canvas.revision = current_rev;

    if (ops.contains("addNodes") && ops.at("addNodes").is_array()) {
        for (const auto& item : ops.at("addNodes")) {
            if (!item.is_object()) continue;
            StudioCanvasNode n = canvas_node_from_json(item);
            if (n.id.empty()) n.id = directcut::generate_uuid();
            auto it = std::find_if(project_.canvas.nodes.begin(), project_.canvas.nodes.end(), [&](const StudioCanvasNode& ex) {
                return ex.id == n.id;
            });
            if (it != project_.canvas.nodes.end()) {
                *it = std::move(n);
            } else {
                project_.canvas.nodes.push_back(std::move(n));
            }
        }
    }

    if (ops.contains("updateNodes") && ops.at("updateNodes").is_array()) {
        for (const auto& item : ops.at("updateNodes")) {
            if (!item.is_object()) continue;
            const std::string nid = item.value("id", "");
            if (nid.empty()) continue;
            for (auto& n : project_.canvas.nodes) {
                if (n.id != nid) continue;
                if (item.contains("label") && item.at("label").is_string()) n.label = item.at("label").get<std::string>();
                if (item.contains("kind") && item.at("kind").is_string())   n.kind = item.at("kind").get<std::string>();
                if (item.contains("x") && item.at("x").is_number())         n.x = item.at("x").get<double>();
                if (item.contains("y") && item.at("y").is_number())         n.y = item.at("y").get<double>();
                if (item.contains("width") && item.at("width").is_number()) n.width = item.at("width").get<double>();
                if (item.contains("height") && item.at("height").is_number()) n.height = item.at("height").get<double>();
                if (item.contains("data") && item.at("data").is_object())   n.data = item.at("data");
                break;
            }
        }
    }

    if (ops.contains("deleteNodeIds") && ops.at("deleteNodeIds").is_array()) {
        std::set<std::string> del_ids;
        for (const auto& x : ops.at("deleteNodeIds")) {
            if (x.is_string()) del_ids.insert(x.get<std::string>());
        }
        project_.canvas.nodes.erase(std::remove_if(project_.canvas.nodes.begin(), project_.canvas.nodes.end(), [&](const StudioCanvasNode& n) {
            return del_ids.count(n.id) > 0;
        }), project_.canvas.nodes.end());
        project_.canvas.edges.erase(std::remove_if(project_.canvas.edges.begin(), project_.canvas.edges.end(), [&](const StudioCanvasEdge& e) {
            return del_ids.count(e.from_node_id) > 0 || del_ids.count(e.to_node_id) > 0;
        }), project_.canvas.edges.end());
    }

    auto find_node = [&](const std::string& nid) -> const StudioCanvasNode* {
        for (const auto& n : project_.canvas.nodes) {
            if (n.id == nid) return &n;
        }
        return nullptr;
    };

    if (ops.contains("connectEdges") && ops.at("connectEdges").is_array()) {
        for (const auto& item : ops.at("connectEdges")) {
            if (!item.is_object()) continue;
            StudioCanvasEdge e = canvas_edge_from_json(item);
            if (e.from_node_id.empty() || e.to_node_id.empty()) continue;
            if (e.id.empty()) e.id = directcut::generate_uuid();
            if (e.port.empty()) e.port = "flow";
            const bool exists_dup = std::any_of(project_.canvas.edges.begin(), project_.canvas.edges.end(), [&](const StudioCanvasEdge& ex) {
                return ex.id == e.id || (ex.from_node_id == e.from_node_id && ex.to_node_id == e.to_node_id && ex.port == e.port);
            });
            if (!exists_dup) {
                project_.canvas.edges.push_back(e);
            }
            const auto* from_n = find_node(e.from_node_id);
            const auto* to_n = find_node(e.to_node_id);
            if (from_n && to_n && to_n->kind == "shot" && !from_n->ref_id.empty() && !to_n->ref_id.empty()) {
                if (auto* shot = project_.find_shot_mut(to_n->ref_id)) {
                    if (project_.find_asset(from_n->ref_id)) {
                        if (e.port == "first_frame") {
                            shot->first_frame_asset_id = from_n->ref_id;
                        } else if (e.port == "last_frame") {
                            shot->last_frame_asset_id = from_n->ref_id;
                        } else {
                            const std::string role = (e.port == "audio" || from_n->kind == "voice") ? "audio" : "ref";
                            if (role == "audio") {
                                shot->refs.erase(std::remove_if(shot->refs.begin(), shot->refs.end(), [](const ShotRefBinding& b) {
                                    return b.role == "audio";
                                }), shot->refs.end());
                            }
                            const bool has_ref = std::any_of(shot->refs.begin(), shot->refs.end(), [&](const ShotRefBinding& b) {
                                return b.asset_id == from_n->ref_id && b.role == role;
                            });
                            if (!has_ref) {
                                shot->refs.push_back({from_n->ref_id, role, "match", 1.0});
                            }
                        }
                    }
                }
            }
        }
    }

    if (ops.contains("disconnectEdgeIds") && ops.at("disconnectEdgeIds").is_array()) {
        std::set<std::string> del_eids;
        for (const auto& x : ops.at("disconnectEdgeIds")) {
            if (x.is_string()) del_eids.insert(x.get<std::string>());
        }
        project_.canvas.edges.erase(std::remove_if(project_.canvas.edges.begin(), project_.canvas.edges.end(), [&](const StudioCanvasEdge& e) {
            return del_eids.count(e.id) > 0;
        }), project_.canvas.edges.end());
    }

    if (ops.value("autoLayout", false)) {
        project_.canvas = build_synced_canvas_graph(project_, true);
    }

    project_.canvas.revision = current_rev + 1;
    project_.sanitize();
    return true;
}

void StudioModel::set_subtitles(std::vector<StudioSubtitleCue> cues) {
    push_undo_snapshot();
    project_.subtitles = std::move(cues);
    project_.sanitize();
    project_.canvas = build_synced_canvas_graph(project_, false);
}

} // namespace directstudio
