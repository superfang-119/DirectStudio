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

} // namespace directstudio
