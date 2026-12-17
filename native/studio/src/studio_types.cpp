// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/studio_types.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

#include "directcut/room_io.hpp"

namespace fs = std::filesystem;

namespace directstudio {

namespace {

std::string lower_ascii(std::string s) {
    for (char& c : s) {
        if (static_cast<unsigned char>(c) < 0x80) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return s;
}

template <typename T>
void read_opt(const nlohmann::json& j, const char* key, T& out) {
    if (j.contains(key) && !j.at(key).is_null()) {
        out = j.at(key).get<T>();
    }
}

void write_file_atomic_utf8(const std::string& file_path, const std::string& content) {
    const fs::path dst = directcut::utf8_to_path(file_path);
    if (dst.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(dst.parent_path(), ec);
    }
    const fs::path tmp = directcut::utf8_to_path(file_path + ".tmp");
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            throw std::runtime_error("Cannot open temporary file for writing: " + file_path);
        }
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        ofs.flush();
        if (!ofs.good()) {
            throw std::runtime_error("Failed writing temporary file: " + file_path);
        }
    }
    std::error_code ec;
    fs::rename(tmp, dst, ec);
    if (ec) {
        fs::remove(dst, ec);
        ec.clear();
        fs::rename(tmp, dst, ec);
        if (ec) {
            throw std::runtime_error("Failed atomic rename to: " + file_path + " (" + ec.message() + ")");
        }
    }
}

} // namespace

std::string to_string(AssetKind v) {
    switch (v) {
        case AssetKind::Character: return "character";
        case AssetKind::Prop:      return "prop";
        case AssetKind::Scene:     return "scene";
        case AssetKind::RefMod:    return "refmod";
        case AssetKind::Audio:     return "audio";
    }
    return "character";
}

std::optional<AssetKind> parse_asset_kind(const std::string& s) {
    const std::string k = lower_ascii(s);
    if (k == "character" || k == "char") return AssetKind::Character;
    if (k == "prop")                     return AssetKind::Prop;
    if (k == "scene" || k == "bg")       return AssetKind::Scene;
    if (k == "refmod")                   return AssetKind::RefMod;
    if (k == "audio")                    return AssetKind::Audio;
    return std::nullopt;
}

std::string to_string(ShotMode v) {
    switch (v) {
        case ShotMode::Image:       return "image";
        case ShotMode::T2VA:        return "t2va";
        case ShotMode::I2VA:        return "i2va";
        case ShotMode::FL2VA:       return "fl2va";
        case ShotMode::Ref2VA:      return "ref2va";
        case ShotMode::Motion2VA:   return "motion2va";
        case ShotMode::UpscaleOnly: return "upscale_only";
    }
    return "fl2va";
}

std::optional<ShotMode> parse_shot_mode(const std::string& s) {
    const std::string k = lower_ascii(s);
    if (k == "image" || k == "still")              return ShotMode::Image;
    if (k == "t2va" || k == "t2v")                 return ShotMode::T2VA;
    if (k == "i2va" || k == "i2v")                 return ShotMode::I2VA;
    if (k == "fl2va" || k == "fl2v")               return ShotMode::FL2VA;
    if (k == "ref2va" || k == "ref2v")             return ShotMode::Ref2VA;
    if (k == "motion2va" || k == "motion2v" || k == "motion" || k == "action") return ShotMode::Motion2VA;
    if (k == "upscale_only" || k == "upscale")     return ShotMode::UpscaleOnly;
    return std::nullopt;
}

std::string to_string(QualityTier v) {
    switch (v) {
        case QualityTier::Draft:            return "draft";
        case QualityTier::BalancedLatentUp: return "balanced_latent_up";
        case QualityTier::Native1080p:      return "native_1080p";
        case QualityTier::Refine7B:         return "refine_7b";
    }
    return "balanced_latent_up";
}

std::optional<QualityTier> parse_quality_tier(const std::string& s) {
    const std::string k = lower_ascii(s);
    if (k == "draft" || k == "preview")                            return QualityTier::Draft;
    if (k == "balanced_latent_up" || k == "latent_up" || k == "balanced") return QualityTier::BalancedLatentUp;
    if (k == "native_1080p" || k == "native")                      return QualityTier::Native1080p;
    if (k == "refine_7b" || k == "seedvr2_7b" || k == "refine")    return QualityTier::Refine7B;
    return std::nullopt;
}

std::string to_string(JobStatus v) {
    switch (v) {
        case JobStatus::Queued:    return "queued";
        case JobStatus::Running:   return "running";
        case JobStatus::Completed: return "completed";
        case JobStatus::Failed:    return "failed";
        case JobStatus::Cancelled: return "cancelled";
    }
    return "queued";
}

std::optional<JobStatus> parse_job_status(const std::string& s) {
    const std::string k = lower_ascii(s);
    if (k == "queued")    return JobStatus::Queued;
    if (k == "running")   return JobStatus::Running;
    if (k == "completed") return JobStatus::Completed;
    if (k == "failed")    return JobStatus::Failed;
    if (k == "cancelled") return JobStatus::Cancelled;
    return std::nullopt;
}

const ShotTake* StudioShot::find_take(const std::string& take_id) const {
    for (const auto& t : takes) {
        if (t.id == take_id) return &t;
    }
    return nullptr;
}

const ShotTake* StudioShot::resolved_take() const {
    if (active_take_id.has_value()) {
        if (const auto* t = find_take(*active_take_id)) {
            return t;
        }
    }
    if (!takes.empty()) {
        return &takes.back();
    }
    return nullptr;
}

StudioProject StudioProject::make_default(const std::string& project_name) {
    StudioProject p;
    p.id = directcut::generate_uuid();
    p.name = project_name.empty() ? "Untitled DirectStudio" : project_name;
    return p;
}

const StudioAsset* StudioProject::find_asset(const std::string& asset_id) const {
    for (const auto& a : assets) {
        if (a.id == asset_id) return &a;
    }
    return nullptr;
}

StudioAsset* StudioProject::find_asset_mut(const std::string& asset_id) {
    for (auto& a : assets) {
        if (a.id == asset_id) return &a;
    }
    return nullptr;
}

const StudioShot* StudioProject::find_shot(const std::string& shot_id) const {
    for (const auto& s : shots) {
        if (s.id == shot_id) return &s;
    }
    return nullptr;
}

StudioShot* StudioProject::find_shot_mut(const std::string& shot_id) {
    for (auto& s : shots) {
        if (s.id == shot_id) return &s;
    }
    return nullptr;
}

void StudioProject::sanitize() {
    if (id.empty()) id = directcut::generate_uuid();
    if (name.empty()) name = "Untitled DirectStudio";
    target_width = std::max(64, target_width);
    target_height = std::max(64, target_height);
    if (target_fps <= 0.0) target_fps = 24.0;
    for (auto& a : assets) {
        if (a.id.empty()) a.id = directcut::generate_uuid();
    }
    for (size_t i = 0; i < shots.size(); ++i) {
        auto& s = shots[i];
        if (s.id.empty()) s.id = directcut::generate_uuid();
        if (s.code.empty()) {
            std::string num = std::to_string(i + 1);
            if (num.size() == 1) num = "0" + num;
            s.code = "S" + num;
        }
        s.width = std::max(64, s.width);
        s.height = std::max(64, s.height);
        if (s.fps <= 0.0) s.fps = target_fps;
        if (s.steps <= 0) s.steps = 8;
        for (auto& t : s.takes) {
            if (t.id.empty()) t.id = directcut::generate_uuid();
        }
        if (s.active_take_id.has_value() && s.find_take(*s.active_take_id) == nullptr) {
            s.active_take_id.reset();
        }
    }
    canvas.revision = std::max<int64_t>(1, canvas.revision);
    for (auto& n : canvas.nodes) {
        if (n.id.empty()) n.id = directcut::generate_uuid();
        n.width = std::max(120.0, n.width);
        n.height = std::max(64.0, n.height);
        if (!n.data.is_object()) n.data = nlohmann::json::object();
    }
    for (auto& e : canvas.edges) {
        if (e.id.empty()) e.id = directcut::generate_uuid();
        if (e.port.empty()) e.port = "flow";
    }
    for (auto& c : subtitles) {
        if (c.id.empty()) c.id = directcut::generate_uuid();
        if (c.start_sec < 0.0) c.start_sec = 0.0;
        if (c.end_sec < c.start_sec) c.end_sec = c.start_sec;
    }
}

void StudioProject::stamp_relative_paths(const std::string& project_dir) {
    if (project_dir.empty()) return;
    const fs::path base = directcut::utf8_to_path(project_dir);
    std::error_code ec;
    for (auto& a : assets) {
        if (a.file_path.empty()) continue;
        fs::path ap = directcut::utf8_to_path(a.file_path);
        fs::path rel = fs::relative(ap, base, ec);
        if (!ec && !rel.empty()) {
            a.relative_path = directcut::path_to_generic_utf8(rel);
        }
        ec.clear();
    }
}

int StudioProject::resolve_moved_media(const std::string& project_dir) {
    if (project_dir.empty()) return 0;
    int resolved = 0;
    const fs::path base = directcut::utf8_to_path(project_dir);
    std::error_code ec;
    for (auto& a : assets) {
        if (!a.file_path.empty() && fs::exists(directcut::utf8_to_path(a.file_path), ec)) {
            continue;
        }
        ec.clear();
        if (a.relative_path.has_value() && !a.relative_path->empty()) {
            const fs::path candidate = fs::weakly_canonical(base / directcut::utf8_to_path(*a.relative_path), ec);
            if (!ec && fs::exists(candidate, ec)) {
                a.file_path = directcut::path_to_utf8(candidate);
                ++resolved;
            }
            ec.clear();
        }
    }
    return resolved;
}

nlohmann::json to_json(const StudioAsset& a) {
    nlohmann::json j = a.extra_fields.is_object() ? a.extra_fields : nlohmann::json::object();
    j["id"] = a.id;
    j["kind"] = to_string(a.kind);
    j["name"] = a.name;
    j["filePath"] = a.file_path;
    if (a.relative_path.has_value()) j["relativePath"] = *a.relative_path;
    if (a.refmod_path.has_value())   j["refmodPath"] = *a.refmod_path;
    j["prompt"] = a.prompt;
    j["tags"] = a.tags;
    j["width"] = a.width;
    j["height"] = a.height;
    j["duration"] = a.duration;
    j["hasAudio"] = a.has_audio;
    return j;
}

StudioAsset asset_from_json(const nlohmann::json& j) {
    StudioAsset a;
    read_opt(j, "id", a.id);
    if (j.contains("kind") && j.at("kind").is_string()) {
        if (auto k = parse_asset_kind(j.at("kind").get<std::string>())) a.kind = *k;
    }
    read_opt(j, "name", a.name);
    read_opt(j, "filePath", a.file_path);
    if (j.contains("relativePath") && j.at("relativePath").is_string()) a.relative_path = j.at("relativePath").get<std::string>();
    if (j.contains("refmodPath") && j.at("refmodPath").is_string())     a.refmod_path = j.at("refmodPath").get<std::string>();
    read_opt(j, "prompt", a.prompt);
    read_opt(j, "tags", a.tags);
    read_opt(j, "width", a.width);
    read_opt(j, "height", a.height);
    read_opt(j, "duration", a.duration);
    read_opt(j, "hasAudio", a.has_audio);
    return a;
}

nlohmann::json to_json(const ShotRefBinding& b) {
    return {
        {"assetId", b.asset_id},
        {"role", b.role},
        {"sizeMode", b.size_mode},
        {"strength", b.strength}
    };
}

ShotRefBinding ref_binding_from_json(const nlohmann::json& j) {
    ShotRefBinding b;
    read_opt(j, "assetId", b.asset_id);
    read_opt(j, "role", b.role);
    read_opt(j, "sizeMode", b.size_mode);
    read_opt(j, "strength", b.strength);
    return b;
}

nlohmann::json to_json(const ShotTake& t) {
    nlohmann::json j = t.extra_fields.is_object() ? t.extra_fields : nlohmann::json::object();
    j["id"] = t.id;
    j["tier"] = to_string(t.tier);
    j["outputPath"] = t.output_path;
    if (t.audio_path.has_value()) j["audioPath"] = *t.audio_path;
    j["seed"] = t.seed;
    j["width"] = t.width;
    j["height"] = t.height;
    j["frames"] = t.frames;
    j["durationSec"] = t.duration_sec;
    j["wallSec"] = t.wall_sec;
    j["peakVramGib"] = t.peak_vram_gib;
    j["hasAudio"] = t.has_audio;
    if (!t.input_fingerprint.empty()) j["inputFingerprint"] = t.input_fingerprint;
    j["engineSummary"] = t.engine_summary;
    j["createdAt"] = t.created_at;
    return j;
}

ShotTake take_from_json(const nlohmann::json& j) {
    ShotTake t;
    read_opt(j, "id", t.id);
    if (j.contains("tier") && j.at("tier").is_string()) {
        if (auto tv = parse_quality_tier(j.at("tier").get<std::string>())) t.tier = *tv;
    }
    read_opt(j, "outputPath", t.output_path);
    if (j.contains("audioPath") && j.at("audioPath").is_string()) t.audio_path = j.at("audioPath").get<std::string>();
    read_opt(j, "seed", t.seed);
    read_opt(j, "width", t.width);
    read_opt(j, "height", t.height);
    read_opt(j, "frames", t.frames);
    read_opt(j, "durationSec", t.duration_sec);
    read_opt(j, "wallSec", t.wall_sec);
    read_opt(j, "peakVramGib", t.peak_vram_gib);
    read_opt(j, "hasAudio", t.has_audio);
    read_opt(j, "inputFingerprint", t.input_fingerprint);
    read_opt(j, "engineSummary", t.engine_summary);
    read_opt(j, "createdAt", t.created_at);
    return t;
}

nlohmann::json to_json(const StudioShot& s) {
    nlohmann::json j = s.extra_fields.is_object() ? s.extra_fields : nlohmann::json::object();
    j["id"] = s.id;
    j["code"] = s.code;
    j["title"] = s.title;
    j["mode"] = to_string(s.mode);
    j["preferredTier"] = to_string(s.preferred_tier);
    j["prompt"] = s.prompt;
    j["audioPrompt"] = s.audio_prompt;
    if (!s.speaker.empty()) j["speaker"] = s.speaker;
    if (!s.dialogue.empty()) j["dialogue"] = s.dialogue;
    j["width"] = s.width;
    j["height"] = s.height;
    j["videoResolution"] = s.video_resolution;
    j["videoAspectRatio"] = s.video_aspect_ratio;
    j["frames"] = s.frames;
    j["fps"] = s.fps;
    const double eff_fps = s.fps > 0.0 ? s.fps : 24.0;
    j["durationSec"] = std::round((static_cast<double>(s.frames) / eff_fps) * 100.0) / 100.0;
    j["steps"] = s.steps;
    j["seed"] = s.seed;
    j["spark"] = s.spark;
    j["generateAudio"] = s.generate_audio;
    if (s.first_frame_asset_id.has_value()) j["firstFrameAssetId"] = *s.first_frame_asset_id;
    if (s.last_frame_asset_id.has_value())  j["lastFrameAssetId"] = *s.last_frame_asset_id;
    if (s.motion_video_asset_id.has_value()) j["motionVideoAssetId"] = *s.motion_video_asset_id;
    if (!s.motion_video_path.empty()) j["motionVideoPath"] = s.motion_video_path;
    if (!s.motion_engine.empty() && s.motion_engine != "omniref_motion") j["motionEngine"] = s.motion_engine;
    j["motionStrength"] = s.motion_strength;
    j["motionEndPct"] = s.motion_end_pct;
    if (!s.motion_audio_mode.empty() && s.motion_audio_mode != "forced") j["motionAudioMode"] = s.motion_audio_mode;
    if (s.ref_cache_dna) j["refCacheDna"] = true;
    j["refs"] = nlohmann::json::array();
    for (const auto& r : s.refs) j["refs"].push_back(to_json(r));
    j["dials"] = s.dials;
    j["takes"] = nlohmann::json::array();
    for (const auto& t : s.takes) j["takes"].push_back(to_json(t));
    if (s.active_take_id.has_value()) j["activeTakeId"] = *s.active_take_id;
    if (!s.scene_tag.empty()) j["sceneTag"] = s.scene_tag;
    if (!s.cut_to_next.empty()) {
        j["cutToNext"] = {
            {"kind", s.cut_to_next.kind},
            {"leadOut", s.cut_to_next.lead_out},
            {"nextFrame", s.cut_to_next.next_frame},
            {"match", s.cut_to_next.match}
        };
    }
    j["notes"] = s.notes;
    j["imageModel"] = s.image_model;
    if (!s.custom_checkpoint.empty()) j["customCheckpoint"] = s.custom_checkpoint;
    if (!s.lora_path.empty()) j["loraPath"] = s.lora_path;
    j["loraStrength"] = s.lora_strength;
    if (!s.sampler.empty()) j["sampler"] = s.sampler;
    if (s.cfg_scale > 0.0) j["cfgScale"] = s.cfg_scale;
    if (!s.upscale_after.empty() && s.upscale_after != "none") j["upscaleAfter"] = s.upscale_after;
    if (!s.image_task.empty() && s.image_task != "t2i") j["imageTask"] = s.image_task;
    if (!s.source_image_path.empty()) j["sourceImagePath"] = s.source_image_path;
    if (!s.mask_image_path.empty()) j["maskImagePath"] = s.mask_image_path;
    j["denoise"] = s.denoise;
    j["snapback"] = s.snapback;
    return j;
}

StudioShot shot_from_json(const nlohmann::json& j) {
    StudioShot s;
    read_opt(j, "id", s.id);
    read_opt(j, "code", s.code);
    read_opt(j, "title", s.title);
    if (j.contains("mode") && j.at("mode").is_string()) {
        if (auto m = parse_shot_mode(j.at("mode").get<std::string>())) s.mode = *m;
    }
    if (j.contains("preferredTier") && j.at("preferredTier").is_string()) {
        if (auto q = parse_quality_tier(j.at("preferredTier").get<std::string>())) s.preferred_tier = *q;
    }
    read_opt(j, "prompt", s.prompt);
    read_opt(j, "audioPrompt", s.audio_prompt);
    read_opt(j, "speaker", s.speaker);
    read_opt(j, "dialogue", s.dialogue);
    read_opt(j, "width", s.width);
    read_opt(j, "height", s.height);
    read_opt(j, "videoResolution", s.video_resolution);
    read_opt(j, "videoAspectRatio", s.video_aspect_ratio);
    read_opt(j, "frames", s.frames);
    read_opt(j, "fps", s.fps);
    read_opt(j, "steps", s.steps);
    read_opt(j, "seed", s.seed);
    read_opt(j, "spark", s.spark);
    read_opt(j, "generateAudio", s.generate_audio);
    if (j.contains("firstFrameAssetId") && j.at("firstFrameAssetId").is_string()) s.first_frame_asset_id = j.at("firstFrameAssetId").get<std::string>();
    if (j.contains("lastFrameAssetId") && j.at("lastFrameAssetId").is_string())   s.last_frame_asset_id = j.at("lastFrameAssetId").get<std::string>();
    if (j.contains("motionVideoAssetId") && j.at("motionVideoAssetId").is_string()) s.motion_video_asset_id = j.at("motionVideoAssetId").get<std::string>();
    read_opt(j, "motionVideoPath", s.motion_video_path);
    read_opt(j, "motionEngine", s.motion_engine);
    read_opt(j, "motionStrength", s.motion_strength);
    read_opt(j, "motionEndPct", s.motion_end_pct);
    read_opt(j, "motionAudioMode", s.motion_audio_mode);
    read_opt(j, "refCacheDna", s.ref_cache_dna);
    if (j.contains("refs") && j.at("refs").is_array()) {
        for (const auto& r : j.at("refs")) s.refs.push_back(ref_binding_from_json(r));
    }
    read_opt(j, "dials", s.dials);
    if (j.contains("takes") && j.at("takes").is_array()) {
        for (const auto& t : j.at("takes")) s.takes.push_back(take_from_json(t));
    }
    if (j.contains("activeTakeId") && j.at("activeTakeId").is_string()) s.active_take_id = j.at("activeTakeId").get<std::string>();
    read_opt(j, "sceneTag", s.scene_tag);
    if (j.contains("cutToNext") && j.at("cutToNext").is_object()) {
        const auto& c = j.at("cutToNext");
        read_opt(c, "kind", s.cut_to_next.kind);
        read_opt(c, "leadOut", s.cut_to_next.lead_out);
        read_opt(c, "nextFrame", s.cut_to_next.next_frame);
        read_opt(c, "match", s.cut_to_next.match);
    }
    read_opt(j, "notes", s.notes);
    read_opt(j, "imageModel", s.image_model);
    read_opt(j, "customCheckpoint", s.custom_checkpoint);
    read_opt(j, "loraPath", s.lora_path);
    read_opt(j, "loraStrength", s.lora_strength);
    read_opt(j, "sampler", s.sampler);
    read_opt(j, "cfgScale", s.cfg_scale);
    read_opt(j, "upscaleAfter", s.upscale_after);
    read_opt(j, "imageTask", s.image_task);
    read_opt(j, "sourceImagePath", s.source_image_path);
    read_opt(j, "maskImagePath", s.mask_image_path);
    read_opt(j, "denoise", s.denoise);
    read_opt(j, "snapback", s.snapback);
    return s;
}

nlohmann::json to_json(const TelaConfig& c) {
    return {
        {"telaExe", c.tela_exe},
        {"modelsDir", c.models_dir},
        {"comfyuiModelsDir", c.comfyui_models_dir},
        {"outputDir", c.output_dir},
        {"ideogramCheckpoint", c.ideogram_checkpoint},
        {"ideogramTextEncoder", c.ideogram_text_encoder},
        {"ideogramVae", c.ideogram_vae},
        {"ideogramSkinLora", c.ideogram_skin_lora},
        {"h3ImageCheckpoint", c.h3_image_checkpoint},
        {"h3ImageVae", c.h3_image_vae},
        {"h3OmnirefCheckpoint", c.h3_omniref_checkpoint},
        {"h3Fl2vaCheckpoint", c.h3_fl2va_checkpoint},
        {"h3Ref2vaCheckpoint", c.h3_ref2va_checkpoint},
        {"h3Turbo4Lora", c.h3_turbo4_lora},
        {"h3Turbo8Lora", c.h3_turbo8_lora},
        {"latentUpscaler3d", c.latent_upscaler_3d},
        {"relayvsrX2Checkpoint", c.relayvsr_x2_checkpoint},
        {"relayvsrX2Vae", c.relayvsr_x2_vae},
        {"relayvsrX4Checkpoint", c.relayvsr_x4_checkpoint},
        {"relayvsrX4Vae", c.relayvsr_x4_vae},
        {"seedvr23bCheckpoint", c.seedvr2_3b_checkpoint},
        {"seedvr27bCheckpoint", c.seedvr2_7b_checkpoint},
        {"seedvr27bSharpCheckpoint", c.seedvr2_7b_sharp_checkpoint},
        {"seedvr2Vae", c.seedvr2_vae},
        {"funControlnetUnion", c.fun_controlnet_union},
        {"vramBudget", c.vram_budget},
        {"preloadCodecs", c.preload_codecs},
        {"defaultServePort", c.default_serve_port},
        {"previewMode", c.preview_mode},
        {"previewProto", c.preview_proto},
        {"previewScale", c.preview_scale}
    };
}

TelaConfig tela_config_from_json(const nlohmann::json& j) {
    TelaConfig c;
    read_opt(j, "telaExe", c.tela_exe);
    read_opt(j, "modelsDir", c.models_dir);
    read_opt(j, "comfyuiModelsDir", c.comfyui_models_dir);
    read_opt(j, "outputDir", c.output_dir);
    read_opt(j, "ideogramCheckpoint", c.ideogram_checkpoint);
    read_opt(j, "ideogramTextEncoder", c.ideogram_text_encoder);
    read_opt(j, "ideogramVae", c.ideogram_vae);
    read_opt(j, "ideogramSkinLora", c.ideogram_skin_lora);
    read_opt(j, "h3ImageCheckpoint", c.h3_image_checkpoint);
    read_opt(j, "h3ImageVae", c.h3_image_vae);
    read_opt(j, "h3OmnirefCheckpoint", c.h3_omniref_checkpoint);
    read_opt(j, "h3Fl2vaCheckpoint", c.h3_fl2va_checkpoint);
    read_opt(j, "h3Ref2vaCheckpoint", c.h3_ref2va_checkpoint);
    read_opt(j, "h3Turbo4Lora", c.h3_turbo4_lora);
    read_opt(j, "h3Turbo8Lora", c.h3_turbo8_lora);
    read_opt(j, "latentUpscaler3d", c.latent_upscaler_3d);
    read_opt(j, "relayvsrX2Checkpoint", c.relayvsr_x2_checkpoint);
    read_opt(j, "relayvsrX2Vae", c.relayvsr_x2_vae);
    read_opt(j, "relayvsrX4Checkpoint", c.relayvsr_x4_checkpoint);
    read_opt(j, "relayvsrX4Vae", c.relayvsr_x4_vae);
    read_opt(j, "seedvr23bCheckpoint", c.seedvr2_3b_checkpoint);
    read_opt(j, "seedvr27bCheckpoint", c.seedvr2_7b_checkpoint);
    read_opt(j, "seedvr27bSharpCheckpoint", c.seedvr2_7b_sharp_checkpoint);
    read_opt(j, "seedvr2Vae", c.seedvr2_vae);
    read_opt(j, "funControlnetUnion", c.fun_controlnet_union);
    read_opt(j, "vramBudget", c.vram_budget);
    read_opt(j, "preloadCodecs", c.preload_codecs);
    read_opt(j, "defaultServePort", c.default_serve_port);
    read_opt(j, "previewMode", c.preview_mode);
    read_opt(j, "previewProto", c.preview_proto);
    read_opt(j, "previewScale", c.preview_scale);
    return c;
}

nlohmann::json to_json(const StudioCanvasNode& n) {
    return {
        {"id", n.id},
        {"kind", n.kind},
        {"refId", n.ref_id},
        {"label", n.label},
        {"x", n.x},
        {"y", n.y},
        {"width", n.width},
        {"height", n.height},
        {"data", n.data.is_object() ? n.data : nlohmann::json::object()}
    };
}

StudioCanvasNode canvas_node_from_json(const nlohmann::json& j) {
    StudioCanvasNode n;
    read_opt(j, "id", n.id);
    read_opt(j, "kind", n.kind);
    read_opt(j, "refId", n.ref_id);
    read_opt(j, "label", n.label);
    read_opt(j, "x", n.x);
    read_opt(j, "y", n.y);
    read_opt(j, "width", n.width);
    read_opt(j, "height", n.height);
    if (j.contains("data") && j.at("data").is_object()) n.data = j.at("data");
    return n;
}

nlohmann::json to_json(const StudioCanvasEdge& e) {
    return {
        {"id", e.id},
        {"fromNodeId", e.from_node_id},
        {"toNodeId", e.to_node_id},
        {"port", e.port}
    };
}

StudioCanvasEdge canvas_edge_from_json(const nlohmann::json& j) {
    StudioCanvasEdge e;
    read_opt(j, "id", e.id);
    read_opt(j, "fromNodeId", e.from_node_id);
    read_opt(j, "toNodeId", e.to_node_id);
    read_opt(j, "port", e.port);
    return e;
}

nlohmann::json to_json(const StudioCanvasGraph& g) {
    nlohmann::json nodes = nlohmann::json::array();
    for (const auto& n : g.nodes) nodes.push_back(to_json(n));
    nlohmann::json edges = nlohmann::json::array();
    for (const auto& e : g.edges) edges.push_back(to_json(e));
    return {
        {"revision", g.revision},
        {"nodes", std::move(nodes)},
        {"edges", std::move(edges)}
    };
}

StudioCanvasGraph canvas_graph_from_json(const nlohmann::json& j) {
    StudioCanvasGraph g;
    read_opt(j, "revision", g.revision);
    if (j.contains("nodes") && j.at("nodes").is_array()) {
        for (const auto& n : j.at("nodes")) g.nodes.push_back(canvas_node_from_json(n));
    }
    if (j.contains("edges") && j.at("edges").is_array()) {
        for (const auto& e : j.at("edges")) g.edges.push_back(canvas_edge_from_json(e));
    }
    return g;
}

nlohmann::json to_json(const StudioSubtitleCue& c) {
    return {
        {"id", c.id},
        {"shotId", c.shot_id},
        {"speaker", c.speaker},
        {"text", c.text},
        {"startSec", c.start_sec},
        {"endSec", c.end_sec}
    };
}

StudioSubtitleCue subtitle_cue_from_json(const nlohmann::json& j) {
    StudioSubtitleCue c;
    read_opt(j, "id", c.id);
    read_opt(j, "shotId", c.shot_id);
    read_opt(j, "speaker", c.speaker);
    read_opt(j, "text", c.text);
    read_opt(j, "startSec", c.start_sec);
    read_opt(j, "endSec", c.end_sec);
    return c;
}

nlohmann::json to_json(const StudioProject& p) {
    nlohmann::json j = p.extra_fields.is_object() ? p.extra_fields : nlohmann::json::object();
    j["version"] = p.version;
    j["id"] = p.id;
    j["name"] = p.name;
    j["targetWidth"] = p.target_width;
    j["targetHeight"] = p.target_height;
    j["targetFps"] = p.target_fps;
    j["telaConfig"] = to_json(p.tela_config);
    j["assets"] = nlohmann::json::array();
    for (const auto& a : p.assets) j["assets"].push_back(to_json(a));
    j["shots"] = nlohmann::json::array();
    for (const auto& s : p.shots) j["shots"].push_back(to_json(s));
    j["canvas"] = to_json(p.canvas);
    j["subtitles"] = nlohmann::json::array();
    for (const auto& c : p.subtitles) j["subtitles"].push_back(to_json(c));
    return j;
}

StudioProject project_from_json(const nlohmann::json& j) {
    StudioProject p;
    read_opt(j, "version", p.version);
    read_opt(j, "id", p.id);
    read_opt(j, "name", p.name);
    read_opt(j, "targetWidth", p.target_width);
    read_opt(j, "targetHeight", p.target_height);
    read_opt(j, "targetFps", p.target_fps);
    if (j.contains("telaConfig") && j.at("telaConfig").is_object()) {
        p.tela_config = tela_config_from_json(j.at("telaConfig"));
    }
    if (j.contains("assets") && j.at("assets").is_array()) {
        for (const auto& a : j.at("assets")) p.assets.push_back(asset_from_json(a));
    }
    if (j.contains("shots") && j.at("shots").is_array()) {
        for (const auto& s : j.at("shots")) p.shots.push_back(shot_from_json(s));
    }
    if (j.contains("canvas") && j.at("canvas").is_object()) {
        p.canvas = canvas_graph_from_json(j.at("canvas"));
    }
    if (j.contains("subtitles") && j.at("subtitles").is_array()) {
        for (const auto& c : j.at("subtitles")) p.subtitles.push_back(subtitle_cue_from_json(c));
    }
    p.sanitize();
    return p;
}

std::string serialize_studio_project(const StudioProject& p) {
    return to_json(p).dump(2) + "\n";
}

StudioProject parse_studio_project(const std::string& text) {
    const nlohmann::json j = nlohmann::json::parse(text);
    return project_from_json(j);
}

void save_studio_file(const std::string& file_path, StudioProject project) {
    project.sanitize();
    const fs::path p = directcut::utf8_to_path(file_path);
    if (p.has_parent_path()) {
        project.stamp_relative_paths(directcut::path_to_utf8(p.parent_path()));
    }
    write_file_atomic_utf8(file_path, serialize_studio_project(project));
}

StudioProject load_studio_file(const std::string& file_path) {
    const fs::path p = directcut::utf8_to_path(file_path);
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) {
        throw std::runtime_error("Cannot open .dstudio file: " + file_path);
    }
    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    StudioProject proj = parse_studio_project(content);
    if (p.has_parent_path()) {
        proj.resolve_moved_media(directcut::path_to_utf8(p.parent_path()));
    }
    return proj;
}

} // namespace directstudio
