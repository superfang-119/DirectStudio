// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace directstudio {

enum class AssetKind { Character, Prop, Scene, RefMod, Audio };

enum class ShotMode { Image, T2VA, I2VA, FL2VA, Ref2VA, Motion2VA, UpscaleOnly };

enum class QualityTier { Draft, BalancedLatentUp, Native1080p, Refine7B };

enum class JobStatus { Queued, Running, Completed, Failed, Cancelled };

std::string to_string(AssetKind v);
std::optional<AssetKind> parse_asset_kind(const std::string& s);

std::string to_string(ShotMode v);
std::optional<ShotMode> parse_shot_mode(const std::string& s);

std::string to_string(QualityTier v);
std::optional<QualityTier> parse_quality_tier(const std::string& s);

std::string to_string(JobStatus v);
std::optional<JobStatus> parse_job_status(const std::string& s);

struct StudioAsset {
    std::string id;
    AssetKind kind = AssetKind::Character;
    std::string name;
    std::string file_path;
    std::optional<std::string> relative_path;
    std::optional<std::string> refmod_path;
    std::string prompt;
    std::vector<std::string> tags;
    int width = 0;
    int height = 0;
    double duration = 0.0;
    bool has_audio = false;
    nlohmann::json extra_fields = nlohmann::json::object();

    bool operator==(const StudioAsset&) const = default;
};

struct ShotRefBinding {
    std::string asset_id;
    std::string role = "ref"; // ref | first_frame | last_frame | audio
    std::string size_mode = "match"; // match | max | prompt | raw
    double strength = 1.0;

    bool operator==(const ShotRefBinding&) const = default;
};

struct ShotTake {
    std::string id;
    QualityTier tier = QualityTier::Draft;
    std::string output_path;
    std::optional<std::string> audio_path;
    int64_t seed = 20261215;
    int width = 0;
    int height = 0;
    int frames = 0;
    double duration_sec = 0.0;
    double wall_sec = 0.0;
    double peak_vram_gib = 0.0;
    bool has_audio = false;
    std::string input_fingerprint;
    std::string engine_summary;
    std::string created_at;
    nlohmann::json extra_fields = nlohmann::json::object();

    bool operator==(const ShotTake&) const = default;
};

struct ShotCutToNext {
    std::string kind;       // "" | "action" | "reaction"
    std::string lead_out;   // visible end beat before the cut (<= 24 words)
    std::string next_frame; // opening composition / pose of the next shot (<= 24 words)
    std::string match;      // shared visual anchor across the cut (<= 24 words)

    bool empty() const { return kind.empty(); }
    bool operator==(const ShotCutToNext&) const = default;
};

struct StudioCanvasNode {
    std::string id;
    std::string kind = "shot"; // script | character | prop | scene | shot | voice | subtitle | export
    std::string ref_id;        // linked StudioAsset.id or StudioShot.id
    std::string label;
    double x = 0.0;
    double y = 0.0;
    double width = 240.0;
    double height = 132.0;
    nlohmann::json data = nlohmann::json::object();

    bool operator==(const StudioCanvasNode&) const = default;
};

struct StudioCanvasEdge {
    std::string id;
    std::string from_node_id;
    std::string to_node_id;
    std::string port = "flow"; // ref | first_frame | last_frame | audio | flow | subtitle

    bool operator==(const StudioCanvasEdge&) const = default;
};

struct StudioCanvasGraph {
    int64_t revision = 1;
    std::vector<StudioCanvasNode> nodes;
    std::vector<StudioCanvasEdge> edges;

    bool operator==(const StudioCanvasGraph&) const = default;
};

struct StudioSubtitleCue {
    std::string id;
    std::string shot_id;
    std::string speaker;
    std::string text;
    double start_sec = 0.0;
    double end_sec = 0.0;

    bool operator==(const StudioSubtitleCue&) const = default;
};

struct StudioShot {
    std::string id;
    std::string code;   // e.g. S01
    std::string title;
    ShotMode mode = ShotMode::FL2VA;
    QualityTier preferred_tier = QualityTier::BalancedLatentUp;
    std::string prompt;
    std::string audio_prompt;
    std::string speaker;
    std::string dialogue;
    int width = 960;
    int height = 544;
    std::string video_resolution = "544p";   // 480p | 544p | 768p | 1080p | custom
    std::string video_aspect_ratio = "16:9"; // 16:9 | 9:16 | 1:1 | 4:3 | 3:4 | 21:9
    int frames = 56;     // auto-snapped to 17k + 5
    double fps = 24.0;
    int steps = 8;
    int64_t seed = 20261215;
    bool spark = true;
    bool generate_audio = true;
    std::optional<std::string> first_frame_asset_id;
    std::optional<std::string> last_frame_asset_id;
    std::optional<std::string> motion_video_asset_id;
    std::string motion_video_path;
    std::string motion_engine = "omniref_motion"; // omniref_motion | controlnet_canny
    double motion_strength = 0.90;                // 0.2..1.5
    double motion_end_pct = 0.65;                 // 0.2..1.0
    std::string motion_audio_mode = "forced";     // forced | generate | none
    bool ref_cache_dna = false;                   // --ref-cache dna for Ref2VA / Motion2VA
    std::vector<ShotRefBinding> refs;
    std::vector<std::string> dials;
    std::vector<ShotTake> takes;
    std::optional<std::string> active_take_id;
    std::string scene_tag;
    ShotCutToNext cut_to_next;
    std::string notes;
    // Extended image generation fields (Image Studio)
    std::string image_model = "ideogram_4_6";
    std::string custom_checkpoint;
    std::string lora_path;
    double lora_strength = 0.75;
    std::string sampler;
    double cfg_scale = 0.0;
    std::string upscale_after = "none"; // none | relayvsr_x2 | relayvsr_x4 | seedvr2_3b | seedvr2_7b | seedvr2_7b_sharp
    // Image generation & editing mode fields (t2i | edit | inpaint)
    std::string image_task = "t2i";
    std::string source_image_path;
    std::string mask_image_path;
    double denoise = 0.75;
    bool snapback = true;
    nlohmann::json extra_fields = nlohmann::json::object();

    const ShotTake* find_take(const std::string& take_id) const;
    const ShotTake* resolved_take() const;

    bool operator==(const StudioShot&) const = default;
};

struct TelaConfig {
    std::string tela_exe = R"(E:\ai\tela\v0.5.23\bin\tela.exe)";
    std::string models_dir = R"(E:\ai\tela\models)";
    std::string comfyui_models_dir = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models)";
    std::string output_dir;
    // Ideogram explicit paths (avoiding presets/ideogram4.6.txt CLI flag bug)
    std::string ideogram_checkpoint = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\diffusion_models\Ideogram\ideogram_4.6_int8_convrot.safetensors)";
    std::string ideogram_text_encoder = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\text_encoders\qwen3vl_8b_int8_convrot.safetensors)";
    std::string ideogram_vae = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\vae\flux2-vae.safetensors)";
    std::string ideogram_skin_lora = R"(E:\ai\tela\models\loras\ID46dev_NB3_000001400.safetensors)";
    // Dedicated H3 Image & OmniRef still checkpoints
    std::string h3_image_checkpoint = R"(E:\ai\tela\models\diffusion_models\minimax_h3_image_pruned_int8_convrot.safetensors)";
    std::string h3_image_vae = R"(E:\ai\tela\models\vae\minimax_h3_image_vae_fp16.safetensors)";
    std::string h3_omniref_checkpoint = R"(E:\ai\tela\models\diffusion_models\fasth3_omniref_8step_pruned_int8_convrot.safetensors)";
    // H3 + LatentUpscaler + Upscalers
    std::string h3_fl2va_checkpoint = "minimax_h3_fl2va_pruned_int8_convrot.safetensors";
    std::string h3_ref2va_checkpoint = "fasth3_omniref_8step_pruned_int8_convrot.safetensors";
    std::string h3_turbo4_lora = "minimax_h3_fl2v_turbo_4step_v1.0_768p_comfyui_bf16.safetensors";
    std::string h3_turbo8_lora = "minimax_h3_fl2v_turbo_8step_v1.0_comfyui_bf16.safetensors";
    std::string latent_upscaler_3d = R"(E:\ai\tela\models\latent_upscale_models\minimax_h3_latent_upscaler_3d_conv_v1_bf16.safetensors)";
    std::string relayvsr_x2_checkpoint = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\diffusion_models\Relayvsr\relayvsr_x2_lightx2v_int8_convrot.safetensors)";
    std::string relayvsr_x2_vae = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\vae\relayvsr_flash_vae_x2_fp32.safetensors)";
    std::string relayvsr_x4_checkpoint = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\diffusion_models\Relayvsr\relayvsr_x4_int8_convrot.safetensors)";
    std::string relayvsr_x4_vae = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\vae\relayvsr_flash_vae_x4_fp32.safetensors)";
    std::string seedvr2_3b_checkpoint = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\diffusion_models\Seedvr2\seedvr2_3b_int8_convrot.safetensors)";
    std::string seedvr2_7b_checkpoint = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\diffusion_models\Seedvr2\seedvr2_7b_int8_convrot.safetensors)";
    std::string seedvr2_7b_sharp_checkpoint = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\diffusion_models\Seedvr2\seedvr2_7b_sharp_int8_convrot.safetensors)";
    std::string seedvr2_vae = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\vae\Seedvr2\seedvr2_ema_vae_fp16.safetensors)";
    std::string fun_controlnet_union = R"(D:\ai\ComfyUI_windows_portable-G313\ComfyUI\models\model_patches\minimax_h3_fun_controlnet_union_pruned_int8_convrot.safetensors)";
    std::string vram_budget = "auto";
    bool preload_codecs = true;
    int default_serve_port = 18781;
    std::string preview_mode = "on";     // off | auto | on
    std::string preview_proto = "kitty"; // kitty | auto | off
    double preview_scale = 1.0;          // 0.5 .. 4.0

    bool operator==(const TelaConfig&) const = default;
};

struct StudioProject {
    int version = 1;
    std::string id;
    std::string name = "Untitled DirectStudio";
    int target_width = 1920;
    int target_height = 1080;
    double target_fps = 24.0;
    TelaConfig tela_config;
    std::vector<StudioAsset> assets;
    std::vector<StudioShot> shots;
    StudioCanvasGraph canvas;
    std::vector<StudioSubtitleCue> subtitles;
    nlohmann::json extra_fields = nlohmann::json::object();

    static StudioProject make_default(const std::string& project_name = "Untitled DirectStudio");

    const StudioAsset* find_asset(const std::string& asset_id) const;
    StudioAsset* find_asset_mut(const std::string& asset_id);
    const StudioShot* find_shot(const std::string& shot_id) const;
    StudioShot* find_shot_mut(const std::string& shot_id);

    void sanitize();
    void stamp_relative_paths(const std::string& project_dir);
    int resolve_moved_media(const std::string& project_dir);

    bool operator==(const StudioProject&) const = default;
};

nlohmann::json to_json(const StudioAsset& a);
StudioAsset asset_from_json(const nlohmann::json& j);
nlohmann::json to_json(const ShotRefBinding& b);
ShotRefBinding ref_binding_from_json(const nlohmann::json& j);
nlohmann::json to_json(const ShotTake& t);
ShotTake take_from_json(const nlohmann::json& j);
nlohmann::json to_json(const StudioShot& s);
StudioShot shot_from_json(const nlohmann::json& j);
nlohmann::json to_json(const TelaConfig& c);
TelaConfig tela_config_from_json(const nlohmann::json& j);
nlohmann::json to_json(const StudioCanvasNode& n);
StudioCanvasNode canvas_node_from_json(const nlohmann::json& j);
nlohmann::json to_json(const StudioCanvasEdge& e);
StudioCanvasEdge canvas_edge_from_json(const nlohmann::json& j);
nlohmann::json to_json(const StudioCanvasGraph& g);
StudioCanvasGraph canvas_graph_from_json(const nlohmann::json& j);
nlohmann::json to_json(const StudioSubtitleCue& c);
StudioSubtitleCue subtitle_cue_from_json(const nlohmann::json& j);
nlohmann::json to_json(const StudioProject& p);
StudioProject project_from_json(const nlohmann::json& j);

std::string serialize_studio_project(const StudioProject& p);
StudioProject parse_studio_project(const std::string& text);

/// Atomically writes a `.dstudio` project file (temp file + replace) using UTF-8 paths.
void save_studio_file(const std::string& file_path, StudioProject project);

/// Reads a `.dstudio` file and resolves moved assets relative to the project folder.
StudioProject load_studio_file(const std::string& file_path);

} // namespace directstudio
