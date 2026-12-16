// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#pragma once

#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "directstudio/studio_types.hpp"

namespace directstudio {

struct LintIssue {
    std::string severity; // "error" | "warning"
    std::string rule;
    std::string message;
    std::string suggestion;
};

struct PromptLintResult {
    bool ok = true;
    std::vector<LintIssue> issues;
};

struct ServePayloadResult {
    bool ok = true;
    std::string error;
    nlohmann::json payload = nlohmann::json::object();
};

struct ResolvedImageModelBundle {
    std::string model_id;
    std::string checkpoint_path;
    std::string text_encoder_path;
    std::string vae_path;
    std::string dit_quant = "int8";
    std::string text_quant = "auto";
    std::string detected_quant_label = "INT8";
    std::vector<std::string> missing_files;

    bool available() const { return !checkpoint_path.empty() && missing_files.empty(); }
};

struct ResolvedUpscalerBundle {
    std::string engine_id; // relayvsr_x2 | relayvsr_x4 | seedvr2_3b | seedvr2_7b | seedvr2_7b_sharp
    std::string family;    // relayvsr | seedvr2
    std::string checkpoint_path;
    std::string vae_path;
    double default_scale = 2.0;
    std::string default_quant = "int8";
    std::string detected_quant_label = "INT8";
    std::vector<std::string> missing_files;

    bool available() const { return !checkpoint_path.empty() && missing_files.empty(); }
};

struct UpscaleOptions {
    double scale = 0.0;              // <= 0 uses engine default (x2 or x4; SeedVR2 allows 1.25..4.0)
    std::string quant = "int8";      // int8 | bf16
    std::string color_fix = "lab";   // lab | wavelet | adain | off (SeedVR2 only)
    int interval = 15;               // RelayVSR keyframe interval (15 default, 49 fast)
    double detail = -1.0;            // >= 0 emits :detail=<0..1>
    int batch = 0;                   // > 0 emits :batch=<n> (SeedVR2 video)
    int overlap = 0;                 // > 0 emits :overlap=<n> (SeedVR2 video)
    int tile = 0;                    // > 0 emits :tile=<px>
    int tile_overlap = 0;            // > 0 emits :tile-overlap=<px>
    double noise = -1.0;             // >= 0 emits :noise=<f> (SeedVR2)
    int64_t seed = 0;                // > 0 emits :seed=<n>
    std::string vram_budget_override;
};

/// Infers `--quant dit=<type>` (`bf16|int8|w4a8|nvfp4|int4`) from checkpoint filename.
std::string infer_dit_quant_from_filename(const std::string& path);

/// Infers `--quant text=<type>` (`auto|int8|w4a8|nvfp4|int4`) from text encoder filename.
std::string infer_text_quant_from_filename(const std::string& path);

/// Scans TELA_MODELS / COMFYUI_MODELS / TelaConfig directories for official
/// MiniMax-H3-Image and Ideogram-4.6-dev-Comfy multi-precision checkpoints, encoders, and VAEs.
ResolvedImageModelBundle resolve_image_model_bundle(const std::string& model_id, const TelaConfig& cfg);

/// Scans TELA_MODELS / COMFYUI_MODELS / TelaConfig directories for RelayVSR (2x/4x)
/// and SeedVR2 (3B/7B/7B Sharp) upscaler checkpoints and VAEs (ignoring incomplete .download files).
ResolvedUpscalerBundle resolve_upscaler_bundle(const std::string& engine, const TelaConfig& cfg);

/// Formats a full Tela `--upscaler` specification string for RelayVSR or SeedVR2.
std::string build_tela_upscaler_spec_string(
    const std::string& engine,
    const TelaConfig& cfg,
    const UpscaleOptions& opts);

/// Scans TELA_MODELS / COMFYUI_MODELS / TelaConfig directories for Fun ControlNet Union.
std::string resolve_controlnet_union_path(const TelaConfig& cfg);

/// Aligns H3 video frame count to the valid `17k + 5` grid inside [5, 362].
int align_h3_frames(int frames);

/// Converts duration in seconds (at `fps`, default 24) to the aligned H3 `17k + 5` frame count.
int frames_from_duration_sec(double duration_sec, double fps = 24.0);

/// Aligns pixel dimension to a positive multiple of 32 (required by --latent-upscaler and H3).
int align_dim_32(int dim);

/// Resolves 32px-aligned (width, height) from video resolution tier ('480p'|'544p'|'768p'|'1080p')
/// and aspect ratio ('16:9'|'9:16'|'1:1'|'4:3'|'3:4'|'21:9'). Defaults to 960x544.
std::pair<int, int> resolve_video_preset_dims(const std::string& resolution, const std::string& aspect_ratio);

/// Resolves effective tela render dimensions for a video shot & quality tier.
std::pair<int, int> compute_video_render_dims(const StudioShot& shot, QualityTier tier);

/// Resolves 32px-aligned (width, height) from preset resolution tier ('720p'|'1k'|'1.5k'|'2k')
/// and aspect ratio ('1:1'|'16:9'|'9:16'|'3:4'|'4:3'|'2:3'|'3:2'|'21:9'). Defaults to 1024x1024.
std::pair<int, int> resolve_image_preset_dims(const std::string& resolution, const std::string& aspect_ratio);

/// Runs deterministic H3/Tela static prompt checks (CFG=1.0 negative phrases, empty prompt, etc.).
PromptLintResult lint_h3_prompt(const std::string& prompt, ShotMode mode, double cfg = 1.0);

/// Builds CLI arguments for `tela render` with empirical guardrails applied:
/// - Never emits `--preset ideogram4.6`
/// - Emits explicit LoRA `:fold` paths for Ideogram
/// - Enforces `--latent-upscaler` or `SeedVR2 7B :color-fix=lab` per tier
/// - Injects `--vram-budget` when low-VRAM mode is selected
std::vector<std::string> build_tela_render_args(
    const StudioShot& shot,
    QualityTier tier,
    const TelaConfig& cfg,
    const std::string& output_path,
    const std::vector<StudioAsset>& assets,
    const std::string& vram_budget_override = {},
    const StudioShot* prev_shot = nullptr,
    const StudioShot* next_shot = nullptr);

/// Builds CLI arguments for standalone 2D/3D upscaling (`tela render -i <in> --upscaler ... -o <out>`).
std::vector<std::string> build_tela_upscale_args(
    const std::string& input_path,
    const std::string& engine, // "relayvsr_x2" | "relayvsr_x4" | "seedvr2_3b" | "seedvr2_7b" | "seedvr2_7b_sharp"
    const TelaConfig& cfg,
    const std::string& output_path,
    const UpscaleOptions& opts);

/// Backward-compatible overload for standalone 2D/3D upscaling CLI arguments.
std::vector<std::string> build_tela_upscale_args(
    const std::string& input_path,
    const std::string& engine,
    const TelaConfig& cfg,
    const std::string& output_path,
    int interval = 15,
    const std::string& color_fix = "lab",
    const std::string& vram_budget_override = {});

/// Builds an HTTP JSON payload for `tela serve` (/v1/images/generations or /v1/videos).
/// Explicitly FORBIDS pixel `upscaler` inside serve generation requests to prevent `deloaded base generator`.
ServePayloadResult build_serve_payload_safe(
    const StudioShot& shot,
    bool allow_upscaler_in_serve = false);

} // namespace directstudio
