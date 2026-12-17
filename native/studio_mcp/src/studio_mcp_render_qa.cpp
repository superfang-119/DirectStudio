// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/studio_mcp_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <thread>

#include "directcut/room_io.hpp"
#include "directstudio/directcut_bridge.hpp"
#include "directstudio/kitty_preview.hpp"
#include "directstudio/prompt_compiler.hpp"
#include "directstudio/studio_audit.hpp"

namespace fs = std::filesystem;

namespace directstudio {

namespace {

double parse_peak_vram_gib(const std::string& raw) {
    if (raw.empty()) return 0.0;
    try {
        std::string num;
        for (char c : raw) {
            if ((c >= '0' && c <= '9') || c == '.') num.push_back(c);
            else if (!num.empty()) break;
        }
        return num.empty() ? 0.0 : std::stod(num);
    } catch (...) {
        return 0.0;
    }
}

std::string sanitize_filename_token(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-') {
            out.push_back(static_cast<char>(c));
        }
    }
    return out.empty() ? "item" : out;
}

std::string make_unique_stem(const std::string& prefix) {
    const std::string uid = directcut::generate_uuid();
    return sanitize_filename_token(prefix) + "_" + uid.substr(0, 8);
}

nlohmann::json job_to_json(const RenderJobRecord& j) {
    return {
        {"jobId", j.job_id},
        {"shotId", j.shot_id},
        {"label", j.label},
        {"tier", to_string(j.tier)},
        {"status", to_string(j.status)},
        {"outputPath", j.output_path},
        {"logPath", j.log_path},
        {"wallSec", j.wall_sec},
        {"error", j.error},
            {"perf", {
                {"load", j.perf.load_s},
                {"enc", j.perf.enc_s},
                {"dit", j.perf.dit_s},
                {"vae", j.perf.vae_s},
                {"total", j.perf.total_s},
                {"peakVram", j.perf.peak_vram},
                {"deloadDetected", j.perf.deload_detected}
            }}
        };
    }

bool ensure_canny_control_video(
    const std::string& src_video,
    int w,
    int h,
    const std::string& cache_dir,
    std::string& out_path,
    std::string& err) {
    const std::string key = src_video + "|" + std::to_string(w) + "x" + std::to_string(h);
    const size_t hv = std::hash<std::string>{}(key);
    std::ostringstream oss;
    oss << std::hex << hv;
    const fs::path cp = directcut::utf8_to_path(cache_dir) / ("canny_" + oss.str() + "_" + std::to_string(w) + "x" + std::to_string(h) + ".mp4");
    out_path = directcut::path_to_utf8(cp);

    std::error_code ec;
    if (fs::exists(cp, ec) && fs::file_size(cp, ec) > 1024) {
        return true;
    }
    if (cp.has_parent_path()) {
        fs::create_directories(cp.parent_path(), ec);
    }

    std::ostringstream vf;
    vf << "scale=" << w << ":" << h
       << ":force_original_aspect_ratio=decrease,pad=" << w << ":" << h
       << ":(ow-iw)/2:(oh-ih)/2,edgedetect=low=0.1:high=0.3:mode=canny,format=yuv420p";

    const std::string ffmpeg_bin = resolve_ffmpeg_executable();
    const std::vector<std::vector<std::string>> encs = {
        {"-c:v", "h264_nvenc", "-preset", "p4", "-cq", "18"},
        {"-c:v", "libopenh264", "-b:v", "8M"},
        {"-c:v", "mpeg4", "-q:v", "3"}
    };
    ProcessRunResult fr;
    for (const auto& vc : encs) {
        std::vector<std::string> fargs = {"-y", "-i", src_video, "-vf", vf.str(), "-an"};
        fargs.insert(fargs.end(), vc.begin(), vc.end());
        fargs.push_back(out_path);
        fr = run_external_process(ffmpeg_bin, fargs, {}, {}, 120, nullptr);
        if (fr.exit_code == 0 && fs::exists(cp, ec) && fs::file_size(cp, ec) > 1024) {
            return true;
        }
    }
    err = "FFmpeg Canny edge extraction failed: " + fr.output;
    return false;
}

std::string encode_bytes_base64(const std::string& bytes) {
    static constexpr char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    size_t i = 0;
    while (i + 2 < bytes.size()) {
        const uint32_t n = (static_cast<uint32_t>(static_cast<unsigned char>(bytes[i])) << 16) |
                           (static_cast<uint32_t>(static_cast<unsigned char>(bytes[i + 1])) << 8) |
                           static_cast<uint32_t>(static_cast<unsigned char>(bytes[i + 2]));
        out.push_back(kB64[(n >> 18) & 63]);
        out.push_back(kB64[(n >> 12) & 63]);
        out.push_back(kB64[(n >> 6) & 63]);
        out.push_back(kB64[n & 63]);
        i += 3;
    }
    if (i < bytes.size()) {
        const uint32_t b0 = static_cast<unsigned char>(bytes[i]);
        const uint32_t b1 = (i + 1 < bytes.size()) ? static_cast<unsigned char>(bytes[i + 1]) : 0U;
        const uint32_t n = (b0 << 16) | (b1 << 8);
        out.push_back(kB64[(n >> 18) & 63]);
        out.push_back(kB64[(n >> 12) & 63]);
        out.push_back((i + 1 < bytes.size()) ? kB64[(n >> 6) & 63] : '=');
        out.push_back('=');
    }
    return out;
}

std::string read_scaled_png_base64(const std::string& png_path, int max_width, int cur_width, size_t* out_bytes = nullptr) {
    std::string target = png_path;
    fs::path tmp_path;
    std::error_code ec;
    if (max_width > 0 && cur_width > max_width) {
        tmp_path = directcut::utf8_to_path(png_path + ".b64tmp.png");
        const std::string vf = "scale='min(" + std::to_string(max_width) + ",iw)':-2";
        const ProcessRunResult fr = run_external_process(
            resolve_ffmpeg_executable(),
            {"-y", "-i", png_path, "-vf", vf, "-frames:v", "1", directcut::path_to_utf8(tmp_path)},
            {}, {}, 30, nullptr);
        if (fr.exit_code == 0 && fs::exists(tmp_path, ec)) {
            target = directcut::path_to_utf8(tmp_path);
        }
    }
    std::ifstream ifs(directcut::utf8_to_path(target), std::ios::binary);
    std::string bytes;
    if (ifs.is_open()) {
        bytes.assign((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    }
    if (!tmp_path.empty()) {
        fs::remove(tmp_path, ec);
    }
    if (out_bytes) *out_bytes = bytes.size();
    return encode_bytes_base64(bytes);
}

std::string format_rough_srt_ts(double sec) {
    if (sec < 0.0) sec = 0.0;
    const int64_t total_ms = static_cast<int64_t>(std::llround(sec * 1000.0));
    const int64_t ms = total_ms % 1000;
    const int64_t total_s = total_ms / 1000;
    const int64_t s = total_s % 60;
    const int64_t total_m = total_s / 60;
    const int64_t m = total_m % 60;
    const int64_t h = total_m / 60;
    std::ostringstream oss;
    oss << std::setw(2) << std::setfill('0') << h << ":"
        << std::setw(2) << std::setfill('0') << m << ":"
        << std::setw(2) << std::setfill('0') << s << ","
        << std::setw(3) << std::setfill('0') << ms;
    return oss.str();
}

std::string escape_ffmpeg_filter_path(const std::string& p) {
    std::string out;
    out.reserve(p.size() + 8);
    for (char c : p) {
        if (c == '\\') out.push_back('/');
        else if (c == ':') out += "\\:";
        else if (c == '\'') out += "\\'";
        else out.push_back(c);
    }
    return out;
}

bool prepare_shot_for_render(
    StudioShot& shot,
    QualityTier tier,
    const TelaConfig& cfg,
    const std::vector<StudioAsset>& assets,
    const std::string& cache_dir,
    std::string& err) {
    auto find_asset = [&](const std::string& id) -> const StudioAsset* {
        for (const auto& a : assets) {
            if (a.id == id) return &a;
        }
        return nullptr;
    };

    if (shot.mode == ShotMode::I2VA || shot.mode == ShotMode::FL2VA) {
        const std::string ffid = shot.first_frame_asset_id.value_or("");
        const auto* fa = ffid.empty() ? nullptr : find_asset(ffid);
        if (!fa || fa->file_path.empty() || !fs::exists(directcut::utf8_to_path(fa->file_path))) {
            err = "Mode " + to_string(shot.mode) + " requires a valid bound firstFrameAssetId";
            return false;
        }
    }

    if (shot.mode == ShotMode::Motion2VA) {
        std::string motion_src = shot.motion_video_path;
        if (motion_src.empty() && shot.motion_video_asset_id.has_value()) {
            if (const auto* ma = find_asset(*shot.motion_video_asset_id)) {
                motion_src = ma->file_path;
            }
        }
        if (motion_src.empty() || !fs::exists(directcut::utf8_to_path(motion_src))) {
            err = "Motion2VA requires an existing motionVideoAssetId or motionVideoPath";
            return false;
        }
        shot.motion_video_path = motion_src;

        if (shot.motion_engine == "controlnet_canny") {
            const std::string cn = resolve_controlnet_union_path(cfg);
            if (cn.empty()) {
                err = "Fun ControlNet Union weights not found (diffusion/model_patches/minimax_h3_fun_controlnet_union_pruned_*.safetensors)";
                return false;
            }
            const auto [w, h] = compute_video_render_dims(shot, tier);
            std::string canny_path;
            if (!ensure_canny_control_video(motion_src, w, h, cache_dir, canny_path, err)) {
                return false;
            }
            shot.motion_video_path = canny_path;
        } else if (shot.motion_audio_mode == "forced") {
            const MediaProbeInfo mp = probe_media_file(motion_src, false);
            const int aligned_f = align_h3_frames(shot.frames);
            const double target_dur = static_cast<double>(aligned_f) / (shot.fps > 0.0 ? shot.fps : 24.0);
            if (!mp.ok || !mp.has_audio || (mp.duration_sec > 0.0 && mp.duration_sec + 0.15 < target_dur)) {
                shot.motion_audio_mode = "generate";
            }
        }
    }
    return true;
}

} // namespace

void StudioMcpEngine::on_render_job_completed(const RenderJobRecord& rec) {
    if (rec.status != JobStatus::Completed || rec.shot_id.empty()) return;
    const MediaProbeInfo pb = probe_media_file(rec.output_path, false);

    ShotTake tk;
    tk.tier = rec.tier;
    tk.output_path = rec.output_path;
    tk.input_fingerprint = rec.input_fingerprint;
    tk.wall_sec = rec.wall_sec;
    tk.peak_vram_gib = parse_peak_vram_gib(rec.perf.peak_vram);
    tk.engine_summary = rec.perf.raw_line;
    if (pb.ok) {
        tk.width = pb.width;
        tk.height = pb.height;
        tk.frames = pb.nb_frames;
        tk.duration_sec = pb.duration_sec;
        tk.has_audio = pb.has_audio;
    }

    std::lock_guard<std::mutex> lk(mu_);
    if (const auto* s = model_.project().find_shot(rec.shot_id)) {
        tk.seed = s->seed;
        model_.add_take(rec.shot_id, std::move(tk), true);
    }
}

std::optional<nlohmann::json> StudioMcpEngine::dispatch_render_qa_tool(const std::string& name, const nlohmann::json& args) {
    // 1. Hardware & Tela Workers (2 of 6 in module 1)
    if (name == "get_hardware_and_tela_status") {
        const bool force_refresh = args.value("forceRefresh", false);
        const auto hw = runtime_.run_doctor(force_refresh);
        const auto plan = plan_execution(hw);
        const auto workers = runtime_.list_workers();
        TelaConfig cfg;
        {
            std::lock_guard<std::mutex> lk(mu_);
            cfg = model_.project().tela_config;
        }
        nlohmann::json warr = nlohmann::json::array();
        for (const auto& w : workers) {
            warr.push_back({
                {"workerId", w.worker_id},
                {"modelLabel", w.model_label},
                {"port", w.port},
                {"running", w.running},
                {"ready", w.ready},
                {"logPath", w.log_path}
            });
        }

        auto is_ckpt_available = [&](const std::string& ckpt_spec) {
            if (ckpt_spec.empty()) return false;
            std::error_code ec;
            if (fs::exists(directcut::utf8_to_path(ckpt_spec), ec)) return true;
            const std::string fname = directcut::path_to_utf8(directcut::utf8_to_path(ckpt_spec).filename());
            for (const auto& dc : hw.discovered_checkpoints) {
                if (dc.name == ckpt_spec || (!fname.empty() && dc.name == fname)) return true;
                if (dc.name == "Ideogram" && ckpt_spec == cfg.ideogram_checkpoint) return true;
            }
            return false;
        };

        const auto ideo_bundle = resolve_image_model_bundle("ideogram_4_6", cfg);
        const auto h3_img_bundle = resolve_image_model_bundle("h3_image", cfg);

        nlohmann::json img_models = nlohmann::json::array({
            {
                {"id", "ideogram_4_6"},
                {"label", "Ideogram 4.6 dev"},
                {"family", "ideogram4"},
                {"primary", true},
                {"repoUrl", "https://huggingface.co/ideogram-ai/Ideogram-4.6-dev-Comfy"},
                {"supportedVariants", {"int8_convrot", "bf16"}},
                {"detectedQuant", ideo_bundle.detected_quant_label},
                {"defaultSteps", 8},
                {"supportsSkinLora", true},
                {"supportsRefs", true},
                {"description", "官方 9.3B 文字排版、精准局部重绘与写实人像主力模型（需 Qwen3-VL-8B + FLUX.2 VAE）"},
                {"checkpointPath", !ideo_bundle.checkpoint_path.empty() ? ideo_bundle.checkpoint_path : cfg.ideogram_checkpoint},
                {"resolvedCheckpoint", ideo_bundle.checkpoint_path},
                {"resolvedTextEncoder", ideo_bundle.text_encoder_path},
                {"resolvedVae", ideo_bundle.vae_path},
                {"missingFiles", ideo_bundle.missing_files},
                {"available", ideo_bundle.available()}
            },
            {
                {"id", "h3_image"},
                {"label", "MiniMax-H3-Image"},
                {"family", "h3"},
                {"primary", true},
                {"repoUrl", "https://huggingface.co/Comfy-Org/MiniMax-H3-Image"},
                {"supportedVariants", {"int8_convrot", "bf16", "w4a8", "nvfp4"}},
                {"detectedQuant", h3_img_bundle.detected_quant_label},
                {"defaultSteps", 8},
                {"supportsSkinLora", false},
                {"supportsRefs", true},
                {"description", "官方 33.1B 原生高分辨率（最高 16MP）文生图与多图编辑主力模型（需 Qwen3-VL-32B + H3 Image VAE）"},
                {"checkpointPath", !h3_img_bundle.checkpoint_path.empty() ? h3_img_bundle.checkpoint_path : cfg.h3_image_checkpoint},
                {"resolvedCheckpoint", h3_img_bundle.checkpoint_path},
                {"resolvedTextEncoder", h3_img_bundle.text_encoder_path},
                {"resolvedVae", h3_img_bundle.vae_path},
                {"missingFiles", h3_img_bundle.missing_files},
                {"available", h3_img_bundle.available()}
            },
            {
                {"id", "fasth3_omniref_still"},
                {"label", "FastH3 OmniRef 8-Step"},
                {"family", "h3"},
                {"primary", false},
                {"defaultSteps", 8},
                {"supportsSkinLora", false},
                {"supportsRefs", true},
                {"description", "多参考图锁脸、角色换装与三卡融合静帧（8 步极速收敛）"},
                {"checkpointPath", cfg.h3_omniref_checkpoint},
                {"available", is_ckpt_available(cfg.h3_omniref_checkpoint)}
            },
            {
                {"id", "h3_fl2va_still"},
                {"label", "H3 FL2VA 视频同源首帧"},
                {"family", "h3"},
                {"primary", false},
                {"defaultSteps", 8},
                {"supportsSkinLora", false},
                {"supportsRefs", true},
                {"description", "首尾帧视频同源静态渲染，确保后续 I2VA/FL2VA 零风格跳变"},
                {"checkpointPath", cfg.h3_fl2va_checkpoint},
                {"available", is_ckpt_available(cfg.h3_fl2va_checkpoint)}
            },
            {
                {"id", "h3_ref2va_still"},
                {"label", "H3 Ref2VA 满血静帧"},
                {"family", "h3"},
                {"primary", false},
                {"defaultSteps", 12},
                {"supportsSkinLora", false},
                {"supportsRefs", true},
                {"description", "高动态主体控制与复杂多参考图构图（推荐 12 步）"},
                {"checkpointPath", cfg.h3_ref2va_checkpoint},
                {"available", is_ckpt_available(cfg.h3_ref2va_checkpoint)}
            }
        });

        nlohmann::json ckpts_json = nlohmann::json::array();
        for (const auto& dc : hw.discovered_checkpoints) {
            ckpts_json.push_back({
                {"name", dc.name},
                {"path", dc.path},
                {"source", dc.source},
                {"family", dc.family},
                {"sizeMb", dc.size_mb},
                {"canImage", dc.can_image},
                {"canVideo", dc.can_video}
            });
        }
        nlohmann::json loras_json = nlohmann::json::array();
        for (const auto& lr : hw.discovered_loras) {
            loras_json.push_back({{"name", lr.name}, {"path", lr.path}});
        }

        auto make_upscaler_json = [&](const char* id, const char* label, const char* desc, const char* rec_for, bool supports_custom_scale, const std::string& fallback_ckpt) {
            const auto b = resolve_upscaler_bundle(id, cfg);
            const bool is_sv = (b.family == "seedvr2");
            return nlohmann::json{
                {"id", b.engine_id},
                {"label", label},
                {"family", b.family},
                {"defaultScale", b.default_scale},
                {"supportsCustomScale", supports_custom_scale},
                {"supportsQuantSwitch", true},
                {"supportsColorFix", is_sv},
                {"supportsInterval", !is_sv},
                {"detectedQuant", b.detected_quant_label},
                {"description", desc},
                {"recommendedFor", rec_for},
                {"checkpointPath", !b.checkpoint_path.empty() ? b.checkpoint_path : fallback_ckpt},
                {"resolvedCheckpoint", b.checkpoint_path},
                {"resolvedVae", b.vae_path},
                {"missingFiles", b.missing_files},
                {"available", b.available()}
            };
        };

        nlohmann::json upscaler_models = nlohmann::json::array({
            make_upscaler_json("relayvsr_x2", "RelayVSR 2×", "极速光流扩散 2 倍超分（3.1–3.8s 1080p，4.4 GiB 零损流式）", "大场景/建筑/极速预演/4-6GB低显存", false, cfg.relayvsr_x2_checkpoint),
            make_upscaler_json("relayvsr_x4", "RelayVSR 4× (4K)", "6.98s 一步直出 3840×2176 真 4K 高清超分（Flash VAE x4）", "直接从 544p/720p/1K 步进至 4K 母带", false, cfg.relayvsr_x4_checkpoint),
            make_upscaler_json("seedvr2_3b", "SeedVR2 3B", "轻量单步扩散图像/视频细节超分（支持 1.25×–4× 与色彩锁正）", "2D静帧锐化与快速迭代（视频特写优先 7B）", true, cfg.seedvr2_3b_checkpoint),
            make_upscaler_json("seedvr2_7b", "SeedVR2 7B", "旗舰级 7B 真实毛发/毛孔/皮肤纹理重构（支持 lab/wavelet 零偏色锁色）", "人像微距/主角特写/成片精修首选", true, cfg.seedvr2_7b_checkpoint),
            make_upscaler_json("seedvr2_7b_sharp", "SeedVR2 7B Sharp", "7B 高频锐化增强版（需额外放置完整 7B Sharp 权重文件）", "极限高频细节与商业广告特写", true, cfg.seedvr2_7b_sharp_checkpoint)
        });

        const std::string cn_union = resolve_controlnet_union_path(cfg);
        const bool has_fl2va = is_ckpt_available(cfg.h3_fl2va_checkpoint);
        const bool has_ref2va = is_ckpt_available(cfg.h3_ref2va_checkpoint);

        return tool_ok({
            {"telaExe", runtime_.config().tela_exe},
            {"telaVersion", hw.tela_version},
            {"gpu", {
                {"ok", hw.ok},
                {"name", hw.gpu_name},
                {"totalVramMiB", hw.total_vram_mib},
                {"freeVramMiB", hw.free_vram_mib},
                {"smArch", hw.sm_arch}
            }},
            {"missingComponents", hw.missing_components},
            {"imageModels", img_models},
            {"upscalerModels", upscaler_models},
            {"videoCapabilities", {
                {"t2va", has_fl2va},
                {"i2va", has_fl2va},
                {"fl2va", has_fl2va},
                {"ref2va", has_ref2va},
                {"motion2vaOmniref", has_ref2va},
                {"motion2vaControlnet", has_ref2va && !cn_union.empty()},
                {"controlnetUnionPath", cn_union}
            }},
            {"discoveredCheckpoints", ckpts_json},
            {"discoveredLoras", loras_json},
            {"executionPlan", {
                {"mode", plan.mode},
                {"recommendedVramBudget", plan.recommended_vram_budget},
                {"allowConcurrentServeAndUpscale", plan.allow_concurrent_serve_and_upscale},
                {"allowPixelUpscalerInServe", plan.allow_pixel_upscaler_in_serve},
                {"rationale", plan.rationale}
            }},
            {"workers", warr},
            {"error", hw.error}
        });
    }

    if (name == "manage_tela_workers") {
        const std::string action = args.value("action", "list");
        if (action == "list") {
            const auto ws = runtime_.list_workers();
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& w : ws) {
                arr.push_back({
                    {"workerId", w.worker_id},
                    {"modelLabel", w.model_label},
                    {"port", w.port},
                    {"running", w.running},
                    {"ready", w.ready},
                    {"logPath", w.log_path}
                });
            }
            return tool_ok({{"ok", true}, {"workers", arr}});
        }
        if (action == "stop_all") {
            runtime_.stop_all_workers();
            return tool_ok({{"ok", true}, {"action", "stop_all"}});
        }
        const std::string wid = args.value("workerId", "default_worker");
        if (action == "stop") {
            const bool stopped = runtime_.stop_serve_worker(wid);
            return tool_ok({{"ok", true}, {"workerId", wid}, {"stopped", stopped}});
        }
        if (action == "start") {
            const std::string preset = args.value("preset", "ideogram");
            TelaConfig cfg;
            std::string log_path;
            {
                std::lock_guard<std::mutex> lk(mu_);
                cfg = model_.project().tela_config;
                log_path = resolve_work_path(make_unique_stem("serve_" + wid) + ".log", "logs");
            }
            const int port = args.value("port", cfg.default_serve_port);
            std::vector<std::string> sargs;
            if (preset == "ideogram") {
                sargs = {
                    "--checkpoint", cfg.ideogram_checkpoint,
                    "--text-encoder", cfg.ideogram_text_encoder,
                    "--vae", cfg.ideogram_vae,
                    "--quant", "dit=int8",
                    "--quant", "text=int8",
                    "--cuda-graph", "auto",
                    "--preload-codecs", "on"
                };
                if (!cfg.ideogram_skin_lora.empty() && fs::exists(directcut::utf8_to_path(cfg.ideogram_skin_lora))) {
                    sargs.insert(sargs.end(), {"--lora", cfg.ideogram_skin_lora + ":0.75:fold"});
                }
            } else if (preset == "h3_fl2va") {
                sargs = {
                    "--checkpoint", cfg.h3_fl2va_checkpoint,
                    "--lora", cfg.h3_turbo4_lora + ":1.0",
                    "--quant", "dit=int8",
                    "--quant", "text=nvfp4",
                    "--quant", "vae-video-enc=fp16",
                    "--cuda-graph", "auto",
                    "--preload-codecs", "on"
                };
            } else if (args.contains("serveArgs") && args.at("serveArgs").is_array()) {
                sargs = args.at("serveArgs").get<std::vector<std::string>>();
            } else {
                return tool_error("manage_tela_workers start: invalid preset or missing serveArgs");
            }

            std::string err;
            if (!runtime_.start_serve_worker(wid, preset, port, sargs, "directstudio_local", log_path, err)) {
                return tool_error(err);
            }
            // Wait up to 90s for /health ready
            bool ready = false;
            nlohmann::json last_health;
            for (int i = 0; i < 90; ++i) {
                const auto hr = http_get("http://127.0.0.1:" + std::to_string(port) + "/health", {}, 1500);
                if (hr.ok()) {
                    try {
                        last_health = nlohmann::json::parse(hr.body);
                        if (last_health.value("status", "") == "ok" && last_health.value("ready", true)) {
                            ready = true;
                            break;
                        }
                    } catch (...) {
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
            }
            if (!ready) {
                runtime_.stop_serve_worker(wid);
                return tool_error("tela serve worker timed out waiting for /health ready. Check log: " + log_path);
            }
            return tool_ok({
                {"ok", true},
                {"workerId", wid},
                {"preset", preset},
                {"port", port},
                {"ready", true},
                {"health", last_health},
                {"logPath", log_path}
            });
        }
        return tool_error("Unknown manage_tela_workers action: " + action);
    }

    // 2. Real Still Generation, RefMod Baking & Frame Inspection (3 of 7 in module 2)
    if (name == "generate_asset_image") {
        const std::string kind_s = args.value("kind", "character");
        const auto ak = parse_asset_kind(kind_s);
        if (!ak.has_value()) return tool_error("Invalid asset kind: " + kind_s);

        const std::string prompt = args.value("prompt", "");
        if (prompt.empty()) return tool_error("generate_asset_image requires 'prompt'");

        const std::string model_id = args.value("model", "ideogram_4_6");
        const std::string custom_ckpt = args.value("customCheckpoint", "");
        if (model_id == "custom" && custom_ckpt.empty()) {
            return tool_error("generate_asset_image with model='custom' requires 'customCheckpoint'");
        }

        const std::string res_tier = args.value("resolution", "");
        const std::string aspect_ratio = args.value("aspectRatio", "");
        const std::string source_asset_id = args.value("sourceAssetId", "");
        std::string source_path = args.value("sourceImagePath", "");
        const std::string mask_path = args.value("maskImagePath", "");
        std::string task = args.value("task", "");
        if (task.empty()) {
            if (!mask_path.empty()) task = "inpaint";
            else if (!source_path.empty() || !source_asset_id.empty()) task = "edit";
            else task = "t2i";
        }

        TelaConfig cfg;
        std::vector<StudioAsset> assets;
        std::string out_path;
        std::string log_path;
        {
            std::lock_guard<std::mutex> lk(mu_);
            cfg = model_.project().tela_config;
            assets = model_.project().assets;
            if (source_path.empty() && !source_asset_id.empty()) {
                if (const auto* sa = model_.project().find_asset(source_asset_id)) {
                    source_path = sa->file_path;
                }
            }
            if (!args.value("useSkinLora", true)) {
                cfg.ideogram_skin_lora.clear();
            }
            const std::string req_out = args.value("outPath", "");
            out_path = req_out.empty() ? resolve_work_path(make_unique_stem("asset_" + kind_s) + ".png", "assets") : resolve_work_path(req_out, "assets");
            log_path = out_path + ".log";
        }

        if (task != "t2i") {
            if (source_path.empty() || !fs::exists(directcut::utf8_to_path(source_path))) {
                return tool_error("generate_asset_image task='" + task + "' requires an existing sourceImagePath or valid sourceAssetId");
            }
            if (!mask_path.empty() && !fs::exists(directcut::utf8_to_path(mask_path))) {
                return tool_error("generate_asset_image maskImagePath not found: " + mask_path);
            }
        }

        int target_w = 1024;
        int target_h = 1024;
        if (args.contains("width") && args.at("width").is_number_integer()) {
            target_w = align_dim_32(args.at("width").get<int>());
        }
        if (args.contains("height") && args.at("height").is_number_integer()) {
            target_h = align_dim_32(args.at("height").get<int>());
        }
        if (!args.contains("width") && !args.contains("height")) {
            if (!res_tier.empty() || !aspect_ratio.empty()) {
                const auto dims = resolve_image_preset_dims(res_tier.empty() ? "1k" : res_tier, aspect_ratio.empty() ? "1:1" : aspect_ratio);
                target_w = dims.first;
                target_h = dims.second;
            } else if (task != "t2i" && !source_path.empty()) {
                const MediaProbeInfo spb = probe_media_file(source_path, false);
                if (spb.ok && spb.width > 0 && spb.height > 0) {
                    target_w = align_dim_32(spb.width);
                    target_h = align_dim_32(spb.height);
                }
            }
        }

        StudioShot pseudo;
        pseudo.mode = ShotMode::Image;
        pseudo.image_model = model_id;
        pseudo.custom_checkpoint = custom_ckpt;
        pseudo.image_task = task;
        pseudo.source_image_path = source_path;
        pseudo.mask_image_path = mask_path;
        pseudo.denoise = args.value("denoise", 0.75);
        pseudo.snapback = args.value("snapback", true);
        pseudo.lora_path = args.value("loraPath", "");
        pseudo.lora_strength = args.value("loraStrength", 0.75);
        pseudo.sampler = args.value("sampler", "");
        pseudo.cfg_scale = args.value("cfg", 0.0);
        pseudo.prompt = prompt;
        pseudo.width = target_w;
        pseudo.height = target_h;
        const int fallback_steps = (model_id == "h3_ref2va_still") ? 12 : 8;
        pseudo.steps = args.value("steps", fallback_steps);
        pseudo.seed = args.value("seed", 20261215LL);

        std::string up_tier = args.value("upscaleTier", "");
        if (up_tier.empty()) up_tier = args.value("upscaler", "none");
        pseudo.upscale_after = up_tier;
        QualityTier tier = QualityTier::Draft;
        if (up_tier == "relayvsr_x2" || up_tier == "relayvsr_x4") tier = QualityTier::BalancedLatentUp;
        else if (up_tier.rfind("seedvr2", 0) == 0) tier = QualityTier::Refine7B;

        if (!args.value("useSkinLora", true)) {
            pseudo.dials.push_back("no_skin_lora");
        }
        if (args.contains("refAssetIds") && args.at("refAssetIds").is_array()) {
            for (const auto& rid : args.at("refAssetIds")) {
                if (rid.is_string()) {
                    pseudo.refs.push_back(ShotRefBinding{.asset_id = rid.get<std::string>(), .role = "ref", .size_mode = "match"});
                }
            }
        }

        ProcessRunResult rr;
        std::string used_worker;
        const bool need_upscale = (tier != QualityTier::Draft && !up_tier.empty() && up_tier != "none");
        const std::string serve_raw_path = need_upscale ? (out_path + ".serve_base.png") : out_path;
        bool served_ok = runtime_.try_render_image_via_serve(pseudo, serve_raw_path, rr, used_worker);
        if (served_ok && need_upscale) {
            UpscaleOptions uopts;
            uopts.color_fix = "lab";
            uopts.seed = pseudo.seed;
            const auto uargs = build_tela_upscale_args(serve_raw_path, up_tier, cfg, out_path, uopts);
            const ProcessRunResult urr = runtime_.run_render_cli(uargs, log_path, 360, nullptr);
            std::error_code ec;
            fs::remove(directcut::utf8_to_path(serve_raw_path), ec);
            if (urr.exit_code == 0 && fs::exists(directcut::utf8_to_path(out_path))) {
                rr.wall_sec += urr.wall_sec;
                rr.perf.raw_line += " + upscale(" + up_tier + ")";
            } else {
                served_ok = false;
                used_worker.clear();
            }
        }
        if (!served_ok) {
            const auto render_args = build_tela_render_args(pseudo, tier, cfg, out_path, assets);
            rr = runtime_.run_render_cli(render_args, log_path, 360, nullptr);
        }
        if (rr.exit_code != 0 || !fs::exists(directcut::utf8_to_path(out_path))) {
            return tool_error("Tela generate_asset_image failed (rc=" + std::to_string(rr.exit_code) + "). Log: " + log_path + "\n" + rr.error);
        }

        const MediaProbeInfo pb = probe_media_file(out_path, false);
        StudioAsset asset;
        asset.kind = *ak;
        asset.name = args.value("name", make_unique_stem(kind_s));
        asset.file_path = out_path;
        asset.prompt = prompt;
        asset.width = pb.ok ? pb.width : pseudo.width;
        asset.height = pb.ok ? pb.height : pseudo.height;
        asset.tags = {"ai_generated", "model:" + model_id, "task:" + task};
        if (!aspect_ratio.empty()) asset.tags.push_back("ratio:" + aspect_ratio);
        if (!res_tier.empty()) asset.tags.push_back("res:" + res_tier);
        if (!source_asset_id.empty()) asset.tags.push_back("source:" + source_asset_id);

        std::string asset_id;
        {
            std::lock_guard<std::mutex> lk(mu_);
            asset_id = model_.add_asset(asset);
        }
        nlohmann::json res = {
            {"ok", true},
            {"assetId", asset_id},
            {"outputPath", out_path},
            {"engine", used_worker.empty() ? "tela_cli" : "tela_serve"},
            {"workerId", used_worker},
            {"model", model_id},
            {"task", task},
            {"steps", pseudo.steps},
            {"seed", pseudo.seed},
            {"width", asset.width},
            {"height", asset.height},
            {"wallSec", rr.wall_sec},
            {"peakVram", rr.perf.peak_vram},
            {"perf", {{"dit", rr.perf.dit_s}, {"vae", rr.perf.vae_s}, {"peakVram", rr.perf.peak_vram}}}
        };
        if (!source_path.empty()) res["sourcePath"] = source_path;
        return tool_ok(std::move(res));
    }

    if (name == "bake_refmod") {
        const std::string ref_id = args.value("refAssetId", "");
        const std::string label = args.value("name", "");
        if (ref_id.empty() || label.empty()) return tool_error("bake_refmod requires 'refAssetId' and 'name'");

        std::string ref_path;
        std::string out_path;
        std::string log_path;
        TelaConfig cfg;
        {
            std::lock_guard<std::mutex> lk(mu_);
            const auto* a = model_.project().find_asset(ref_id);
            if (!a || a->file_path.empty()) return tool_error("Reference asset not found or missing filePath: " + ref_id);
            ref_path = a->file_path;
            cfg = model_.project().tela_config;
            const std::string req_out = args.value("outPath", "");
            out_path = req_out.empty()
                ? resolve_work_path(make_unique_stem("refmod_" + label) + ".safetensors", "refmods")
                : resolve_work_path(req_out, "refmods");
            log_path = out_path + ".log";
        }

        std::vector<std::string> rargs = {
            "__RAW_SUBCOMMAND__",
            "refmod",
            "--ref", ref_path,
            "--name", label,
            "-o", out_path
        };
        if (args.contains("description") && args.at("description").is_string() && !args.at("description").get<std::string>().empty()) {
            rargs.insert(rargs.end(), {"--description", args.at("description").get<std::string>()});
        }
        if (args.contains("conceptType") && args.at("conceptType").is_string() && !args.at("conceptType").get<std::string>().empty()) {
            rargs.insert(rargs.end(), {"--concept", args.at("conceptType").get<std::string>()});
        }
        if (args.contains("retention") && args.at("retention").is_number()) {
            rargs.insert(rargs.end(), {"--retention", std::to_string(args.at("retention").get<double>())});
        }

        const ProcessRunResult rr = runtime_.run_render_cli(rargs, log_path, 180, nullptr);
        if (rr.exit_code != 0 || !fs::exists(directcut::utf8_to_path(out_path))) {
            return tool_error("tela refmod failed (rc=" + std::to_string(rr.exit_code) + "). Log: " + log_path + "\n" + rr.output);
        }

        StudioAsset rma;
        rma.kind = AssetKind::RefMod;
        rma.name = label;
        rma.file_path = ref_path;
        rma.refmod_path = out_path;
        rma.prompt = args.value("description", "");

        std::string new_id;
        {
            std::lock_guard<std::mutex> lk(mu_);
            new_id = model_.add_asset(rma);
        }
        return tool_ok({
            {"ok", true},
            {"assetId", new_id},
            {"refmodPath", out_path},
            {"fileBytes", fs::file_size(directcut::utf8_to_path(out_path))},
            {"wallSec", rr.wall_sec}
        });
    }

    if (name == "inspect_asset_frame") {
        std::string in_path = args.value("path", "");
        std::string out_path;
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (in_path.empty() && args.contains("assetId") && args.at("assetId").is_string()) {
                if (const auto* a = model_.project().find_asset(args.at("assetId").get<std::string>())) {
                    in_path = a->file_path;
                }
            }
            if (in_path.empty() && args.contains("shotId") && args.at("shotId").is_string()) {
                if (const auto* s = model_.project().find_shot(args.at("shotId").get<std::string>())) {
                    if (const auto* t = s->resolved_take()) in_path = t->output_path;
                }
            }
            const std::string req_out = args.value("outPath", "");
            out_path = req_out.empty() ? resolve_work_path(make_unique_stem("inspect") + ".png", "qa") : resolve_work_path(req_out, "qa");
        }
        if (in_path.empty() || !fs::exists(directcut::utf8_to_path(in_path))) {
            return tool_error("inspect_asset_frame: input file not found: " + in_path);
        }
        const MediaProbeInfo pb = probe_media_file(in_path, false);
        double t_sec = args.contains("timeSec") && args.at("timeSec").is_number()
            ? args.at("timeSec").get<double>()
            : (pb.duration_sec > 0.2 ? pb.duration_sec * 0.5 : 0.0);
        t_sec = std::max(0.0, t_sec);

        const fs::path op = directcut::utf8_to_path(out_path);
        if (op.has_parent_path()) {
            std::error_code ec;
            fs::create_directories(op.parent_path(), ec);
        }
        std::vector<std::string> fargs = {"-y"};
        if (t_sec > 0.01 && pb.nb_frames > 1) {
            fargs.insert(fargs.end(), {"-ss", std::to_string(t_sec)});
        }
        fargs.insert(fargs.end(), {"-i", in_path, "-vframes", "1", out_path});
        const ProcessRunResult fr = run_external_process(resolve_ffmpeg_executable(), fargs, {}, {}, 30, nullptr);
        if (fr.exit_code != 0 || !fs::exists(op)) {
            return tool_error("FFmpeg inspect_asset_frame failed: " + fr.output);
        }
        const MediaProbeInfo out_pb = probe_media_file(out_path, false);
        nlohmann::json res = {
            {"ok", true},
            {"inputPath", in_path},
            {"outputPath", out_path},
            {"timeSec", t_sec},
            {"width", out_pb.width},
            {"height", out_pb.height}
        };
        if (args.value("kittyPreview", false)) {
            KittyPreviewOptions kopts;
            kopts.cols = std::clamp(args.value("kittyCols", 0), 0, 240);
            kopts.rows = std::clamp(args.value("kittyRows", 0), 0, 120);
            kopts.scale = std::clamp(args.value("kittyScale", 1.0), 0.25, 4.0);
            kopts.max_width = 960;
            const auto kres = encode_file_to_kitty_graphics(out_path, kopts);
            res["kittyOk"] = kres.ok;
            res["kittyBytes"] = kres.raw_png_bytes;
            res["kittyChunks"] = kres.chunk_count;
            res["kittySequence"] = kres.sequence;
            res["terminalKittySupported"] = detect_kitty_terminal_support();
            res["cliCommand"] = "directstudio-cli --kitty-preview \"" + in_path + "\" --cols " + std::to_string(kopts.cols > 0 ? kopts.cols : 60);
            if (!kres.ok) res["kittyError"] = kres.error;
        }
        if (args.value("includeImage", false)) {
            const int max_w = std::clamp(args.value("maxImageWidth", 1024), 128, 4096);
            size_t b64_src_bytes = 0;
            const std::string b64 = read_scaled_png_base64(out_path, max_w, out_pb.width, &b64_src_bytes);
            res["imageAttached"] = !b64.empty();
            res["imageBytes"] = b64_src_bytes;
            return tool_ok_with_image(std::move(res), b64, "image/png");
        }
        return tool_ok(std::move(res));
    }

    // 3. Render, Refine, Upscale & Job Queue (8 of 8 in module 4)
    if (name == "lint_h3_prompt") {
        const std::string scope = args.value("scope", "prompt");
        const bool audit_project = (scope == "project") || args.value("auditProject", false);
        if (audit_project) {
            const QualityTier tier = parse_quality_tier(args.value("tier", "draft")).value_or(QualityTier::Draft);
            StudioProject proj_copy;
            {
                std::lock_guard<std::mutex> lk(mu_);
                proj_copy = model_.project();
            }
            const ProjectAuditReport rep = audit_studio_project(proj_copy, tier);
            return tool_ok(to_json(rep));
        }

        const std::string prompt = args.value("prompt", "");
        const std::string mode_s = args.value("mode", "fl2va");
        const auto m = parse_shot_mode(mode_s).value_or(ShotMode::FL2VA);
        const double cfg = args.value("cfg", 1.0);
        const auto lr = lint_h3_prompt(prompt, m, cfg);

        nlohmann::json issues = nlohmann::json::array();
        for (const auto& iss : lr.issues) {
            issues.push_back({
                {"severity", iss.severity},
                {"rule", iss.rule},
                {"message", iss.message},
                {"suggestion", iss.suggestion}
            });
        }
        nlohmann::json out = {{"ok", lr.ok}, {"issues", issues}};
        if (args.contains("frames") && args.at("frames").is_number_integer()) {
            const int af = align_h3_frames(args.at("frames").get<int>());
            out["alignedFrames"] = af;
            out["alignedDurationSec"] = std::round((static_cast<double>(af) / 24.0) * 100.0) / 100.0;
        } else if (args.contains("durationSec") && args.at("durationSec").is_number()) {
            const int af = frames_from_duration_sec(args.at("durationSec").get<double>(), 24.0);
            out["alignedFrames"] = af;
            out["alignedDurationSec"] = std::round((static_cast<double>(af) / 24.0) * 100.0) / 100.0;
        }
        if (args.contains("width") && args.at("width").is_number_integer()) {
            out["alignedWidth"] = align_dim_32(args.at("width").get<int>());
        }
        if (args.contains("height") && args.at("height").is_number_integer()) {
            out["alignedHeight"] = align_dim_32(args.at("height").get<int>());
        }
        return tool_ok(out);
    }

    if (name == "render_shot_draft" || name == "refine_shot") {
        const std::string shot_id = args.value("shotId", "");
        const bool is_async = args.value("async", false);
        const bool reuse_unchanged = args.value("reuseUnchanged", false);
        const std::string vram_ov = args.value("vramBudget", "");

        QualityTier tier = (name == "render_shot_draft") ? QualityTier::Draft : QualityTier::BalancedLatentUp;
        if (name == "refine_shot" && args.contains("tier") && args.at("tier").is_string()) {
            if (auto q = parse_quality_tier(args.at("tier").get<std::string>())) tier = *q;
            else return tool_error("Invalid refine tier: " + args.at("tier").get<std::string>());
        }

        StudioShot shot;
        std::optional<StudioShot> prev_shot;
        std::optional<StudioShot> next_shot;
        TelaConfig cfg;
        std::vector<StudioAsset> assets;
        std::string out_path;
        std::string log_path;
        std::string cache_dir;
        {
            std::lock_guard<std::mutex> lk(mu_);
            const auto& all_shots = model_.project().shots;
            size_t found_idx = all_shots.size();
            for (size_t i = 0; i < all_shots.size(); ++i) {
                if (all_shots[i].id == shot_id) {
                    found_idx = i;
                    break;
                }
            }
            if (found_idx == all_shots.size()) return tool_error("Shot not found: " + shot_id);
            shot = all_shots[found_idx];
            if (found_idx > 0) prev_shot = all_shots[found_idx - 1];
            if (found_idx + 1 < all_shots.size()) next_shot = all_shots[found_idx + 1];
            cfg = model_.project().tela_config;
            assets = model_.project().assets;
            const std::string ext = (shot.mode == ShotMode::Image) ? ".png" : ".mp4";
            const std::string req_out = args.value("outPath", "");
            out_path = req_out.empty()
                ? resolve_work_path(make_unique_stem(shot.code + "_" + to_string(tier)) + ext, "renders")
                : resolve_work_path(req_out, "renders");
            log_path = out_path + ".log";
            cache_dir = resolve_work_path("", "cache");
        }

        const StudioShot* prev_ptr = prev_shot.has_value() ? &*prev_shot : nullptr;
        const StudioShot* next_ptr = next_shot.has_value() ? &*next_shot : nullptr;
        const std::string expected_fp = compute_shot_input_fingerprint(shot, tier, assets, prev_ptr, next_ptr);
        if (reuse_unchanged) {
            if (const auto* rt = find_reusable_take(shot, tier, expected_fp)) {
                return tool_ok({
                    {"ok", true},
                    {"reused", true},
                    {"shotId", shot.id},
                    {"tier", to_string(tier)},
                    {"inputFingerprint", expected_fp},
                    {"activeTakeId", rt->id},
                    {"outputPath", rt->output_path},
                    {"take", to_json(*rt)}
                });
            }
        }

        const auto lr = lint_h3_prompt(shot.prompt, shot.mode, 1.0);
        if (!lr.ok) {
            return tool_error("Prompt lint failed before render: " + lr.issues[0].message);
        }
        std::string prep_err;
        if (!prepare_shot_for_render(shot, tier, cfg, assets, cache_dir, prep_err)) {
            return tool_error(prep_err);
        }
        const auto render_args = build_tela_render_args(shot, tier, cfg, out_path, assets, vram_ov, prev_ptr, next_ptr);
        const std::string compiled_prompt = compile_shot_prompt_with_continuity(shot, prev_ptr, next_ptr);
        RenderJobQueue::FastExecutor fast_exec = nullptr;
        if (tier == QualityTier::Draft && vram_ov.empty()) {
            fast_exec = [this, shot, tier, assets, compiled_prompt, out_path](ProcessRunResult& rres, const std::atomic<bool>* cflag) {
                std::string wid;
                return runtime_.try_render_video_via_serve(shot, tier, assets, compiled_prompt, out_path, rres, wid, cflag);
            };
        }
        const std::string job_id = job_queue_.enqueue_cli_job(
            shot.id, shot.code + " (" + to_string(tier) + ")", tier, render_args, out_path, log_path, expected_fp, std::move(fast_exec));

        if (is_async) {
            return tool_ok({
                {"ok", true},
                {"async", true},
                {"reused", false},
                {"inputFingerprint", expected_fp},
                {"jobId", job_id},
                {"shotId", shot.id},
                {"tier", to_string(tier)},
                {"outputPath", out_path}
            });
        }
        job_queue_.wait_all();
        const auto rec = job_queue_.get_job(job_id);
        if (!rec.has_value() || rec->status != JobStatus::Completed) {
            return tool_error("Render failed: " + (rec.has_value() ? rec->error : "unknown") + " | Log: " + log_path);
        }
        nlohmann::json res = job_to_json(*rec);
        res["ok"] = true;
        res["reused"] = false;
        res["inputFingerprint"] = expected_fp;
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (const auto* s = model_.project().find_shot(shot_id)) {
                res["activeTakeId"] = s->active_take_id.value_or("");
                if (const auto* tk = s->resolved_take()) res["take"] = to_json(*tk);
            }
        }
        return tool_ok(res);
    }

    if (name == "upscale_media") {
        std::string in_path = args.value("inputPath", "");
        const std::string asset_id = args.value("assetId", "");
        const std::string shot_id = args.value("shotId", "");
        const std::string engine = args.value("engine", "relayvsr_x2");
        const std::string vram_ov = args.value("vramBudget", "");
        const bool is_async = args.value("async", false);
        const bool auto_import = args.value("autoImport", false);

        UpscaleOptions uopts;
        uopts.scale = args.contains("scale") && args.at("scale").is_number() ? args.at("scale").get<double>() : 0.0;
        uopts.quant = args.value("quant", "int8");
        uopts.color_fix = args.value("colorFix", "lab");
        uopts.interval = args.value("interval", 15);
        uopts.detail = args.contains("detail") && args.at("detail").is_number() ? args.at("detail").get<double>() : -1.0;
        uopts.batch = args.value("batch", 0);
        uopts.overlap = args.value("overlap", 0);
        uopts.tile = args.value("tile", 0);
        uopts.tile_overlap = args.value("tileOverlap", 0);
        uopts.noise = args.contains("noise") && args.at("noise").is_number() ? args.at("noise").get<double>() : -1.0;
        uopts.seed = args.value("seed", 0LL);
        uopts.vram_budget_override = vram_ov;

        TelaConfig cfg;
        std::string out_path;
        std::string log_path;
        AssetKind src_kind = AssetKind::Scene;
        std::string src_name;
        {
            std::lock_guard<std::mutex> lk(mu_);
            cfg = model_.project().tela_config;
            if (in_path.empty() && !asset_id.empty()) {
                const auto* a = model_.project().find_asset(asset_id);
                if (!a) return tool_error("Asset not found: " + asset_id);
                in_path = a->file_path;
                src_kind = a->kind;
                src_name = a->name;
            } else if (!asset_id.empty()) {
                if (const auto* a = model_.project().find_asset(asset_id)) {
                    src_kind = a->kind;
                    src_name = a->name;
                }
            }
            if (in_path.empty() && !shot_id.empty()) {
                const auto* s = model_.project().find_shot(shot_id);
                if (!s) return tool_error("Shot not found: " + shot_id);
                if (const auto* t = s->resolved_take()) in_path = t->output_path;
                src_name = s->code + "_" + s->title;
            }
            if (in_path.empty() || !fs::exists(directcut::utf8_to_path(in_path))) {
                return tool_error("upscale_media: inputPath missing or not found: " + in_path);
            }
            const std::string ext = directcut::path_to_utf8(directcut::utf8_to_path(in_path).extension());
            const std::string req_out = args.value("outPath", "");
            out_path = req_out.empty()
                ? resolve_work_path(make_unique_stem("upscale_" + engine) + (ext.empty() ? ".mp4" : ext), "upscaled")
                : resolve_work_path(req_out, "upscaled");
            log_path = out_path + ".log";
        }

        const auto bundle = resolve_upscaler_bundle(engine, cfg);
        if (!bundle.available()) {
            std::ostringstream missing_oss;
            for (size_t i = 0; i < bundle.missing_files.size(); ++i) {
                if (i > 0) missing_oss << ", ";
                missing_oss << bundle.missing_files[i];
            }
            return tool_error("upscale_media: upscaler weights unavailable for '" + bundle.engine_id +
                              "'. Missing: " + missing_oss.str());
        }

        const MediaProbeInfo src_pb = probe_media_file(in_path, false);
        const auto uargs = build_tela_upscale_args(in_path, bundle.engine_id, cfg, out_path, uopts);
        const QualityTier qtier = (bundle.family == "seedvr2") ? QualityTier::Refine7B : QualityTier::BalancedLatentUp;
        const double eff_scale = (bundle.family == "seedvr2" && uopts.scale > 0.0)
            ? std::clamp(uopts.scale, 1.25, 4.0)
            : bundle.default_scale;

        const std::string job_id = job_queue_.enqueue_cli_job(shot_id, "Upscale " + bundle.engine_id, qtier, uargs, out_path, log_path);
        if (is_async) {
            return tool_ok({
                {"ok", true},
                {"async", true},
                {"jobId", job_id},
                {"engine", bundle.engine_id},
                {"scale", eff_scale},
                {"outputPath", out_path}
            });
        }
        job_queue_.wait_all();
        const auto rec = job_queue_.get_job(job_id);
        if (!rec.has_value() || rec->status != JobStatus::Completed) {
            return tool_error("upscale_media failed: " + (rec.has_value() ? rec->error : "unknown") + " | Log: " + log_path);
        }
        const MediaProbeInfo pb = probe_media_file(out_path, false);
        const bool is_video = (pb.nb_frames > 1 || pb.duration_sec > 0.1);

        std::string imported_asset_id;
        if (auto_import && fs::exists(directcut::utf8_to_path(out_path))) {
            StudioAsset imp;
            imp.kind = src_kind;
            const std::string base_nm = !src_name.empty()
                ? src_name
                : directcut::path_to_utf8(directcut::utf8_to_path(in_path).stem());
            imp.name = base_nm + "_" + bundle.engine_id;
            imp.file_path = out_path;
            imp.width = pb.width;
            imp.height = pb.height;
            imp.duration = pb.duration_sec;
            imp.has_audio = pb.has_audio;
            imp.tags = {"upscaled", "engine:" + bundle.engine_id, "family:" + bundle.family};
            if (!asset_id.empty()) imp.tags.push_back("source:" + asset_id);
            std::lock_guard<std::mutex> lk(mu_);
            imported_asset_id = model_.add_asset(imp);
        }

        nlohmann::json res = job_to_json(*rec);
        res["ok"] = true;
        res["inputPath"] = in_path;
        res["inputWidth"] = src_pb.width;
        res["inputHeight"] = src_pb.height;
        res["width"] = pb.width;
        res["height"] = pb.height;
        res["fps"] = pb.fps;
        res["durationSec"] = pb.duration_sec;
        res["hasAudio"] = pb.has_audio;
        res["isVideo"] = is_video;
        res["engine"] = bundle.engine_id;
        res["scale"] = eff_scale;
        res["quant"] = uopts.quant;
        res["colorFix"] = (bundle.family == "seedvr2") ? uopts.color_fix : "none";
        res["deloadSafe"] = true;
        if (!imported_asset_id.empty()) res["importedAssetId"] = imported_asset_id;
        return tool_ok(res);
    }

    if (name == "batch_render_shots") {
        const QualityTier tier = parse_quality_tier(args.value("tier", "draft")).value_or(QualityTier::Draft);
        const bool wait = args.value("wait", false);
        const bool reuse_unchanged = args.value("reuseUnchanged", true);
        const bool force_rerun = args.value("forceRerun", false);
        const bool dry_run = args.value("dryRun", false);
        std::vector<std::string> target_ids;
        if (args.contains("shotIds") && args.at("shotIds").is_array()) {
            target_ids = args.at("shotIds").get<std::vector<std::string>>();
        }

        struct BatchItem {
            size_t index = 0;
            StudioShot shot;
            std::string out_path;
            std::string fp;
            bool reused = false;
            std::string reused_take_id;
        };
        std::vector<BatchItem> items;
        std::vector<StudioShot> all_shots;
        TelaConfig cfg;
        std::vector<StudioAsset> assets;
        std::string cache_dir;
        {
            std::lock_guard<std::mutex> lk(mu_);
            cfg = model_.project().tela_config;
            assets = model_.project().assets;
            all_shots = model_.project().shots;
            cache_dir = resolve_work_path("", "cache");
            for (size_t i = 0; i < all_shots.size(); ++i) {
                const auto& s = all_shots[i];
                if (!target_ids.empty() && std::find(target_ids.begin(), target_ids.end(), s.id) == target_ids.end()) {
                    continue;
                }
                const std::string ext = (s.mode == ShotMode::Image) ? ".png" : ".mp4";
                const std::string out_path = resolve_work_path(make_unique_stem(s.code + "_" + to_string(tier)) + ext, "renders");
                items.push_back({i, s, out_path, {}, false, {}});
            }
        }

        std::vector<std::string> queued_jobs;
        nlohmann::json queued_shot_ids = nlohmann::json::array();
        nlohmann::json reused_shot_ids = nlohmann::json::array();

        for (auto& it : items) {
            const StudioShot* prev_ptr = (it.index > 0) ? &all_shots[it.index - 1] : nullptr;
            const StudioShot* next_ptr = (it.index + 1 < all_shots.size()) ? &all_shots[it.index + 1] : nullptr;
            it.fp = compute_shot_input_fingerprint(it.shot, tier, assets, prev_ptr, next_ptr);

            if (reuse_unchanged && !force_rerun) {
                if (const auto* rt = find_reusable_take(it.shot, tier, it.fp)) {
                    it.reused = true;
                    it.reused_take_id = rt->id;
                    reused_shot_ids.push_back(it.shot.id);
                    continue;
                }
            }
            queued_shot_ids.push_back(it.shot.id);
            if (dry_run) continue;

            std::string prep_err;
            if (!prepare_shot_for_render(it.shot, tier, cfg, assets, cache_dir, prep_err)) {
                return tool_error(it.shot.code + ": " + prep_err);
            }
            const auto rargs = build_tela_render_args(it.shot, tier, cfg, it.out_path, assets, {}, prev_ptr, next_ptr);
            const std::string compiled_prompt = compile_shot_prompt_with_continuity(it.shot, prev_ptr, next_ptr);
            RenderJobQueue::FastExecutor fast_exec = nullptr;
            if (tier == QualityTier::Draft) {
                const StudioShot shot_copy = it.shot;
                const std::string op_copy = it.out_path;
                fast_exec = [this, shot_copy, tier, assets, compiled_prompt, op_copy](ProcessRunResult& rres, const std::atomic<bool>* cflag) {
                    std::string wid;
                    return runtime_.try_render_video_via_serve(shot_copy, tier, assets, compiled_prompt, op_copy, rres, wid, cflag);
                };
            }
            queued_jobs.push_back(job_queue_.enqueue_cli_job(
                it.shot.id, it.shot.code + " batch", tier, rargs, it.out_path, it.out_path + ".log", it.fp, std::move(fast_exec)));
        }
        if (wait && !dry_run && !queued_jobs.empty()) {
            job_queue_.wait_all();
        }
        return tool_ok({
            {"ok", true},
            {"jobIds", queued_jobs},
            {"count", queued_jobs.size()},
            {"queuedShotIds", queued_shot_ids},
            {"reusedShotIds", reused_shot_ids},
            {"queuedCount", queued_shot_ids.size()},
            {"reusedCount", reused_shot_ids.size()},
            {"dryRun", dry_run},
            {"waited", wait}
        });
    }

    if (name == "get_job_queue") {
        const auto lp = runtime_.live_preview();
        nlohmann::json lp_json = {
            {"active", lp.active},
            {"stage", lp.stage},
            {"stepText", lp.step_text},
            {"vramText", lp.vram_text},
            {"computeText", lp.compute_text},
            {"proto", lp.proto},
            {"kittyFrameCount", lp.kitty_frame_count},
            {"frameDataUrl", lp.frame_data_url}
        };
        const std::string jid = args.value("jobId", "");
        if (!jid.empty()) {
            const auto rec = job_queue_.get_job(jid);
            if (!rec.has_value()) return tool_error("Job not found: " + jid);
            return tool_ok({{"ok", true}, {"job", job_to_json(*rec)}, {"livePreview", lp_json}});
        }
        const auto jobs = job_queue_.list_jobs();
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& j : jobs) arr.push_back(job_to_json(j));
        return tool_ok({{"ok", true}, {"jobs", arr}, {"count", arr.size()}, {"livePreview", lp_json}});
    }

    if (name == "cancel_job") {
        const std::string jid = args.value("jobId", "");
        if (!job_queue_.cancel_job(jid)) return tool_error("Job not found: " + jid);
        return tool_ok({{"ok", true}, {"cancelledJobId", jid}});
    }

    if (name == "wait_for_jobs") {
        job_queue_.wait_all();
        const auto jobs = job_queue_.list_jobs();
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& j : jobs) arr.push_back(job_to_json(j));
        return tool_ok({{"ok", true}, {"jobs", arr}, {"count", arr.size()}});
    }

    // 4. Visual QA & DirectCut Interop (6 of 6 in module 5)
    if (name == "get_shot_contact_sheet") {
        const std::string sheet_mode = args.value("mode", "single");
        if (sheet_mode == "continuity_strip") {
            std::vector<std::string> req_ids;
            if (args.contains("shotIds") && args.at("shotIds").is_array()) {
                req_ids = args.at("shotIds").get<std::vector<std::string>>();
            }
            struct StripEntry {
                std::string shot_id;
                std::string code;
                std::string scene_tag;
                nlohmann::json cut_to_next;
                std::string prompt;
                std::string source_path;
                std::string source_kind;
            };
            std::vector<StripEntry> entries;
            std::string out_path;
            {
                std::lock_guard<std::mutex> lk(mu_);
                const auto& proj = model_.project();
                const std::string req_out = args.value("outPath", "");
                out_path = req_out.empty()
                    ? resolve_work_path(make_unique_stem("continuity_strip") + ".png", "qa")
                    : resolve_work_path(req_out, "qa");
                for (const auto& s : proj.shots) {
                    if (!req_ids.empty() && std::find(req_ids.begin(), req_ids.end(), s.id) == req_ids.end()) {
                        continue;
                    }
                    std::string src;
                    std::string skind = "none";
                    if (s.first_frame_asset_id.has_value() && !s.first_frame_asset_id->empty()) {
                        if (const auto* a = proj.find_asset(*s.first_frame_asset_id)) {
                            if (!a->file_path.empty() && fs::exists(directcut::utf8_to_path(a->file_path))) {
                                src = a->file_path;
                                skind = "first_frame";
                            }
                        }
                    }
                    if (src.empty()) {
                        if (const auto* tk = s.resolved_take(); tk && !tk->output_path.empty() &&
                            fs::exists(directcut::utf8_to_path(tk->output_path))) {
                            src = tk->output_path;
                            skind = "active_take";
                        }
                    }
                    if (src.empty()) continue;
                    nlohmann::json cjson = nullptr;
                    if (!s.cut_to_next.empty()) {
                        cjson = {
                            {"kind", s.cut_to_next.kind},
                            {"leadOut", s.cut_to_next.lead_out},
                            {"nextFrame", s.cut_to_next.next_frame},
                            {"match", s.cut_to_next.match}
                        };
                    }
                    entries.push_back({s.id, s.code, s.scene_tag, cjson, s.prompt, src, skind});
                }
            }
            if (entries.empty()) {
                return tool_error("get_shot_contact_sheet(continuity_strip): no shots have an opening frame or rendered take yet");
            }
            const fs::path op = directcut::utf8_to_path(out_path);
            if (op.has_parent_path()) {
                std::error_code ec;
                fs::create_directories(op.parent_path(), ec);
            }
            std::vector<std::string> ff_args = {"-y"};
            for (const auto& e : entries) {
                ff_args.push_back("-i");
                ff_args.push_back(e.source_path);
            }
            std::ostringstream fc;
            for (size_t i = 0; i < entries.size(); ++i) {
                fc << "[" << i << ":v]select='eq(n,0)',scale=-2:360,setsar=1[v" << i << "];";
            }
            if (entries.size() == 1) {
                ff_args.insert(ff_args.end(), {"-filter_complex", "[0:v]select='eq(n,0)',scale=-2:360,setsar=1[out]", "-map", "[out]", "-frames:v", "1", out_path});
            } else {
                for (size_t i = 0; i < entries.size(); ++i) fc << "[v" << i << "]";
                fc << "hstack=inputs=" << entries.size() << "[out]";
                ff_args.insert(ff_args.end(), {"-filter_complex", fc.str(), "-map", "[out]", "-frames:v", "1", out_path});
            }
            const ProcessRunResult fr = run_external_process(resolve_ffmpeg_executable(), ff_args, {}, {}, 60, nullptr);
            if (fr.exit_code != 0 || !fs::exists(op)) {
                return tool_error("FFmpeg continuity strip failed: " + fr.output);
            }
            const MediaProbeInfo out_pb = probe_media_file(out_path, false);
            nlohmann::json fmeta = nlohmann::json::array();
            for (const auto& e : entries) {
                fmeta.push_back({
                    {"shotId", e.shot_id},
                    {"code", e.code},
                    {"sceneTag", e.scene_tag},
                    {"cutToNext", e.cut_to_next},
                    {"sourceKind", e.source_kind},
                    {"sourcePath", e.source_path},
                    {"prompt", e.prompt}
                });
            }
            nlohmann::json cs_res = {
                {"ok", true},
                {"mode", "continuity_strip"},
                {"outputPath", out_path},
                {"width", out_pb.width},
                {"height", out_pb.height},
                {"frameCount", entries.size()},
                {"frames", fmeta}
            };
            if (args.value("includeImage", false)) {
                const int max_w = std::clamp(args.value("maxImageWidth", 1280), 128, 4096);
                size_t b64_src_bytes = 0;
                const std::string b64 = read_scaled_png_base64(out_path, max_w, out_pb.width, &b64_src_bytes);
                cs_res["imageAttached"] = !b64.empty();
                cs_res["imageBytes"] = b64_src_bytes;
                return tool_ok_with_image(std::move(cs_res), b64, "image/png");
            }
            return tool_ok(std::move(cs_res));
        }

        std::string in_path = args.value("path", "");
        const std::string shot_id = args.value("shotId", "");
        const int cols = std::clamp(args.value("cols", 3), 1, 6);
        const int rows = std::clamp(args.value("rows", 2), 1, 6);
        std::string out_path;
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (in_path.empty() && !shot_id.empty()) {
                if (const auto* s = model_.project().find_shot(shot_id)) {
                    if (const auto* t = s->resolved_take()) in_path = t->output_path;
                }
            }
            const std::string req_out = args.value("outPath", "");
            out_path = req_out.empty() ? resolve_work_path(make_unique_stem("contact_sheet") + ".png", "qa") : resolve_work_path(req_out, "qa");
        }
        if (in_path.empty() || !fs::exists(directcut::utf8_to_path(in_path))) {
            return tool_error("get_shot_contact_sheet: video not found: " + in_path);
        }
        const MediaProbeInfo pb = probe_media_file(in_path, false);
        const int total_tiles = cols * rows;
        const double dur = std::max(0.25, pb.duration_sec);
        const double rate = static_cast<double>(total_tiles) / dur;

        const fs::path op = directcut::utf8_to_path(out_path);
        if (op.has_parent_path()) {
            std::error_code ec;
            fs::create_directories(op.parent_path(), ec);
        }
        std::ostringstream vf;
        vf << "fps=" << rate << ",scale=480:-2,tile=" << cols << "x" << rows;
        const ProcessRunResult fr = run_external_process(
            resolve_ffmpeg_executable(),
            {"-y", "-i", in_path, "-vf", vf.str(), "-frames:v", "1", out_path},
            {}, {}, 60, nullptr);
        if (fr.exit_code != 0 || !fs::exists(op)) {
            return tool_error("FFmpeg contact sheet failed: " + fr.output);
        }
        const MediaProbeInfo out_pb = probe_media_file(out_path, false);
        nlohmann::json cs_res = {
            {"ok", true},
            {"inputPath", in_path},
            {"outputPath", out_path},
            {"cols", cols},
            {"rows", rows},
            {"width", out_pb.width},
            {"height", out_pb.height}
        };
        if (args.value("includeImage", false)) {
            const int max_w = std::clamp(args.value("maxImageWidth", 1280), 128, 4096);
            size_t b64_src_bytes = 0;
            const std::string b64 = read_scaled_png_base64(out_path, max_w, out_pb.width, &b64_src_bytes);
            cs_res["imageAttached"] = !b64.empty();
            cs_res["imageBytes"] = b64_src_bytes;
            return tool_ok_with_image(std::move(cs_res), b64, "image/png");
        }
        return tool_ok(std::move(cs_res));
    }

    if (name == "compare_takes") {
        const std::string shot_id = args.value("shotId", "");
        const std::string left_id = args.value("leftTakeId", "");
        const std::string right_id = args.value("rightTakeId", "");
        std::string lpath, rpath, out_path;
        ShotTake ltake, rtake;
        {
            std::lock_guard<std::mutex> lk(mu_);
            const auto* s = model_.project().find_shot(shot_id);
            if (!s) return tool_error("Shot not found: " + shot_id);
            const auto* lt = s->find_take(left_id);
            const auto* rt = s->find_take(right_id);
            if (!lt || !rt) return tool_error("compare_takes: take ID not found");
            ltake = *lt;
            rtake = *rt;
            lpath = lt->output_path;
            rpath = rt->output_path;
            const std::string req_out = args.value("outPath", "");
            out_path = req_out.empty() ? resolve_work_path(make_unique_stem("compare_takes") + ".png", "qa") : resolve_work_path(req_out, "qa");
        }
        if (!fs::exists(directcut::utf8_to_path(lpath)) || !fs::exists(directcut::utf8_to_path(rpath))) {
            return tool_error("compare_takes: take output file missing");
        }
        const MediaProbeInfo lp = probe_media_file(lpath, false);
        const MediaProbeInfo rp = probe_media_file(rpath, false);
        const double t_sec = args.contains("timeSec") && args.at("timeSec").is_number()
            ? std::max(0.0, args.at("timeSec").get<double>())
            : std::max(0.0, std::min(lp.duration_sec, rp.duration_sec) * 0.5);

        const fs::path op = directcut::utf8_to_path(out_path);
        if (op.has_parent_path()) {
            std::error_code ec;
            fs::create_directories(op.parent_path(), ec);
        }
        std::vector<std::string> fargs = {"-y"};
        if (t_sec > 0.01 && lp.nb_frames > 1) fargs.insert(fargs.end(), {"-ss", std::to_string(t_sec)});
        fargs.insert(fargs.end(), {"-i", lpath});
        if (t_sec > 0.01 && rp.nb_frames > 1) fargs.insert(fargs.end(), {"-ss", std::to_string(t_sec)});
        fargs.insert(fargs.end(), {
            "-i", rpath,
            "-filter_complex", "[0:v]scale=-2:540[l];[1:v]scale=-2:540[r];[l][r]hstack=inputs=2[v]",
            "-map", "[v]", "-frames:v", "1", out_path
        });
        const ProcessRunResult fr = run_external_process(resolve_ffmpeg_executable(), fargs, {}, {}, 60, nullptr);
        if (fr.exit_code != 0 || !fs::exists(op)) {
            return tool_error("FFmpeg compare_takes failed: " + fr.output);
        }
        const MediaProbeInfo out_pb = probe_media_file(out_path, false);
        return tool_ok({
            {"ok", true},
            {"outputPath", out_path},
            {"width", out_pb.width},
            {"height", out_pb.height},
            {"leftTake", {{"id", ltake.id}, {"tier", to_string(ltake.tier)}, {"width", ltake.width}, {"height", ltake.height}, {"wallSec", ltake.wall_sec}}},
            {"rightTake", {{"id", rtake.id}, {"tier", to_string(rtake.tier)}, {"width", rtake.width}, {"height", rtake.height}, {"wallSec", rtake.wall_sec}}}
        });
    }

    if (name == "export_rough_cut") {
        StudioProject proj;
        std::string out_path;
        std::string req_srt_path;
        {
            std::lock_guard<std::mutex> lk(mu_);
            proj = model_.project();
            const std::string req_out = args.value("outPath", "");
            out_path = req_out.empty() ? resolve_work_path(make_unique_stem("rough_cut") + ".mp4", "deliver") : resolve_work_path(req_out, "deliver");
            if (args.contains("srtPath") && args.at("srtPath").is_string() && !args.at("srtPath").get<std::string>().empty()) {
                req_srt_path = resolve_work_path(args.at("srtPath").get<std::string>(), "deliver");
            }
        }
        const int target_w = align_dim_32(args.value("width", proj.target_width > 0 ? proj.target_width : 1920));
        const int target_h = align_dim_32(args.value("height", proj.target_height > 0 ? proj.target_height : 1080));
        const std::string bgm_path = args.value("bgmPath", "");
        const double bgm_vol = std::clamp(args.value("bgmVolume", 0.18), 0.0, 2.0);
        const bool norm_loudness = args.value("normalizeLoudness", true);
        const bool burn_subs = args.value("burnSubtitles", false);
        const bool embed_subs = args.value("embedSubtitles", true);
        const std::string sub_font = args.value("subtitleFont", "Microsoft YaHei");
        const int sub_font_size = std::clamp(args.value("subtitleFontSize", target_h >= 1080 ? 22 : 18), 10, 72);

        struct Seg { std::string path; bool is_image; bool has_audio; double dur; std::string shot_id; std::string dialogue; std::string speaker; };
        std::vector<Seg> segs;
        for (const auto& s : proj.shots) {
            const auto* t = s.resolved_take();
            if (!t || t->output_path.empty() || !fs::exists(directcut::utf8_to_path(t->output_path))) continue;
            const MediaProbeInfo pb = probe_media_file(t->output_path, false);
            const bool is_img = (s.mode == ShotMode::Image || pb.nb_frames <= 1);
            const double dur = pb.duration_sec > 0.05 ? pb.duration_sec : 2.0;
            segs.push_back({t->output_path, is_img, (!is_img && pb.has_audio), dur, s.id, s.dialogue, s.speaker});
        }
        if (segs.empty()) return tool_error("export_rough_cut: no rendered takes available in storyboard");

        const fs::path op = directcut::utf8_to_path(out_path);
        std::error_code ec;
        if (op.has_parent_path()) {
            fs::create_directories(op.parent_path(), ec);
        }

        // Resolve subtitles (inline args -> external srtPath -> project.subtitles -> shot dialogues)
        std::vector<StudioSubtitleCue> cues;
        if (args.contains("subtitles") && args.at("subtitles").is_array()) {
            for (const auto& item : args.at("subtitles")) {
                if (item.is_object()) cues.push_back(subtitle_cue_from_json(item));
            }
        } else if (!proj.subtitles.empty() && req_srt_path.empty()) {
            cues = proj.subtitles;
        } else if (req_srt_path.empty()) {
            double cursor = 0.0;
            for (const auto& seg : segs) {
                if (!seg.dialogue.empty()) {
                    StudioSubtitleCue c;
                    c.id = directcut::generate_uuid();
                    c.shot_id = seg.shot_id;
                    c.speaker = seg.speaker;
                    c.text = seg.dialogue;
                    c.start_sec = cursor;
                    c.end_sec = cursor + seg.dur;
                    cues.push_back(std::move(c));
                }
                cursor += seg.dur;
            }
        }

        std::string active_srt_path;
        size_t sub_count = cues.size();
        if (!req_srt_path.empty() && fs::exists(directcut::utf8_to_path(req_srt_path), ec)) {
            active_srt_path = req_srt_path;
        } else if (!cues.empty()) {
            fs::path sidecar = op;
            sidecar.replace_extension(".srt");
            active_srt_path = directcut::path_to_utf8(sidecar);
            std::ostringstream sbuf;
            int sidx = 1;
            for (const auto& c : cues) {
                if (c.text.empty()) continue;
                sbuf << sidx++ << "\n"
                     << format_rough_srt_ts(c.start_sec) << " --> " << format_rough_srt_ts(std::max(c.start_sec + 0.1, c.end_sec)) << "\n"
                     << c.text << "\n\n";
            }
            const std::string stext = sbuf.str();
            if (!stext.empty()) {
                std::ofstream sofs(sidecar, std::ios::binary | std::ios::trunc);
                sofs.write(stext.data(), static_cast<std::streamsize>(stext.size()));
            } else {
                active_srt_path.clear();
            }
        }

        std::vector<std::string> fargs = {"-y"};
        std::ostringstream fc;
        int next_in = 0;
        std::vector<std::string> concat_pads;

        for (size_t i = 0; i < segs.size(); ++i) {
            const int vin = next_in++;
            if (segs[i].is_image) {
                fargs.insert(fargs.end(), {"-loop", "1", "-t", std::to_string(segs[i].dur), "-i", segs[i].path});
            } else {
                fargs.insert(fargs.end(), {"-i", segs[i].path});
            }
            int ain = vin;
            if (!segs[i].has_audio) {
                ain = next_in++;
                fargs.insert(fargs.end(), {"-f", "lavfi", "-t", std::to_string(segs[i].dur), "-i", "anullsrc=r=48000:cl=stereo"});
            }
            fc << "[" << vin << ":v]scale=" << target_w << ":" << target_h
               << ":force_original_aspect_ratio=decrease,pad=" << target_w << ":" << target_h
               << ":(ow-iw)/2:(oh-ih)/2,setsar=1,fps=24,format=yuv420p[v" << i << "];";
            fc << "[" << ain << ":a]aresample=48000,aformat=sample_fmts=fltp:sample_rates=48000:channel_layouts=stereo[a" << i << "];";
            concat_pads.push_back("[v" + std::to_string(i) + "][a" + std::to_string(i) + "]");
        }
        for (const auto& pad : concat_pads) fc << pad;

        const bool has_subs = !active_srt_path.empty() && fs::exists(directcut::utf8_to_path(active_srt_path), ec);
        const bool do_burn = burn_subs && has_subs;
        const bool do_embed = embed_subs && has_subs;
        const bool has_bgm = !bgm_path.empty() && fs::exists(directcut::utf8_to_path(bgm_path), ec);

        const std::vector<std::vector<std::string>> enc_profiles = {
            {"-c:v", "h264_nvenc", "-preset", "p4", "-cq", "18"},
            {"-c:v", "libopenh264", "-b:v", "12M"},
            {"-c:v", "mpeg4", "-q:v", "3"}
        };
        const std::string ffmpeg_bin = resolve_ffmpeg_executable();

        auto run_export = [&](bool apply_loudnorm) -> ProcessRunResult {
            std::vector<std::string> base_fargs = fargs;
            std::ostringstream fc_cur;
            fc_cur << fc.str();
            int cur_in = next_in;

            const std::string v_after_concat = do_burn ? "[vcat]" : "[vout]";
            const std::string a_after_concat = "[acat]";
            fc_cur << "concat=n=" << segs.size() << ":v=1:a=1" << v_after_concat << a_after_concat;

            if (do_burn) {
                const std::string esc_srt = escape_ffmpeg_filter_path(active_srt_path);
                fc_cur << ";[vcat]subtitles='" << esc_srt << "':force_style='FontName=" << sub_font
                       << ",FontSize=" << sub_font_size
                       << ",PrimaryColour=&H00FFFFFF,OutlineColour=&H00000000,BorderStyle=1,Outline=2,Shadow=1,MarginV=36'[vout]";
            }

            if (has_bgm) {
                const int bgm_in = cur_in++;
                base_fargs.insert(base_fargs.end(), {"-stream_loop", "-1", "-i", bgm_path});
                fc_cur << ";[" << bgm_in << ":a]aresample=48000,aformat=sample_fmts=fltp:sample_rates=48000:channel_layouts=stereo,volume="
                       << bgm_vol << "[abgm];[acat][abgm]amix=inputs=2:duration=first:dropout_transition=0.5:normalize=0[amixout]";
                if (apply_loudnorm) {
                    fc_cur << ";[amixout]loudnorm=I=-14:TP=-1.5:LRA=11,alimiter=limit=0.85[aout]";
                } else {
                    fc_cur << ";[amixout]alimiter=limit=0.85[aout]";
                }
            } else if (apply_loudnorm) {
                fc_cur << ";[acat]loudnorm=I=-14:TP=-1.5:LRA=11,alimiter=limit=0.85[aout]";
            } else {
                fc_cur << ";[acat]alimiter=limit=0.85[aout]";
            }

            int sub_in = -1;
            if (do_embed) {
                sub_in = cur_in++;
                base_fargs.insert(base_fargs.end(), {"-i", active_srt_path});
            }

            base_fargs.insert(base_fargs.end(), {
                "-filter_complex", fc_cur.str(),
                "-map", "[vout]", "-map", "[aout]"
            });
            if (do_embed && sub_in >= 0) {
                base_fargs.insert(base_fargs.end(), {"-map", std::to_string(sub_in) + ":0", "-c:s", "mov_text"});
            }

            ProcessRunResult out_fr;
            for (const auto& vcodec_args : enc_profiles) {
                std::vector<std::string> try_args = base_fargs;
                try_args.insert(try_args.end(), vcodec_args.begin(), vcodec_args.end());
                try_args.insert(try_args.end(), {
                    "-c:a", "aac", "-b:a", "192k", "-ar", "48000",
                    out_path
                });
                out_fr = run_external_process(ffmpeg_bin, try_args, {}, {}, 180, nullptr);
                if (out_fr.exit_code == 0 && fs::exists(op)) break;
            }
            return out_fr;
        };

        ProcessRunResult fr = run_export(norm_loudness);
        if ((fr.exit_code != 0 || !fs::exists(op)) && norm_loudness &&
            (fr.output.find("NaN") != std::string::npos || fr.output.find("Invalid argument") != std::string::npos)) {
            std::error_code rm_ec;
            fs::remove(op, rm_ec);
            fr = run_export(false);
        }
        if (fr.exit_code != 0 || !fs::exists(op)) {
            return tool_error("FFmpeg export_rough_cut failed: " + fr.output);
        }
        const MediaProbeInfo qa = probe_media_file(out_path, true);
        return tool_ok({
            {"ok", qa.ok && qa.decode_xerror_ok},
            {"outputPath", out_path},
            {"segments", segs.size()},
            {"width", qa.width},
            {"height", qa.height},
            {"durationSec", qa.duration_sec},
            {"audioSr", qa.audio_sr},
            {"avDriftMs", qa.av_drift_ms},
            {"decodeXerrorOk", qa.decode_xerror_ok},
            {"srtPath", active_srt_path},
            {"subtitleCount", sub_count},
            {"burnedSubtitles", do_burn},
            {"embeddedSubtitles", do_embed},
            {"bgmMixed", has_bgm}
        });
    }

    if (name == "verify_media_qa") {
        std::string path = args.value("path", "");
        if (path.empty() && args.contains("shotId") && args.at("shotId").is_string()) {
            std::lock_guard<std::mutex> lk(mu_);
            if (const auto* s = model_.project().find_shot(args.at("shotId").get<std::string>())) {
                if (const auto* t = s->resolved_take()) path = t->output_path;
            }
        }
        if (path.empty()) return tool_error("verify_media_qa requires 'path' or 'shotId'");
        const double max_drift = args.value("maxAvDriftMs", 30.0);
        const MediaProbeInfo qa = probe_media_file(path, true);
        const bool pass = qa.ok && qa.decode_xerror_ok && (!qa.has_audio || qa.av_drift_ms <= max_drift);
        return tool_ok({
            {"ok", pass},
            {"pass", pass},
            {"path", path},
            {"width", qa.width},
            {"height", qa.height},
            {"frames", qa.nb_frames},
            {"fps", qa.fps},
            {"durationSec", qa.duration_sec},
            {"hasAudio", qa.has_audio},
            {"audioSr", qa.audio_sr},
            {"avDriftMs", qa.av_drift_ms},
            {"decodeXerrorOk", qa.decode_xerror_ok},
            {"codec", qa.codec_name},
            {"error", qa.error}
        });
    }

    if (name == "export_to_directcut") {
        std::string room_path;
        StudioProject proj;
        {
            std::lock_guard<std::mutex> lk(mu_);
            proj = model_.project();
            room_path = resolve_work_path(args.value("roomPath", ""), "deliver");
        }
        const auto exp = DirectCutBridge::export_to_room(proj, room_path, true);
        if (!exp.ok) return tool_error("export_to_directcut failed: " + exp.error);

        bool verified = true;
        std::string verr;
        if (args.value("verifyRoundtrip", true)) {
            verified = DirectCutBridge::verify_room_roundtrip(room_path, exp.exported_video_clips, &verr);
            if (!verified) return tool_error("DirectCut .room roundtrip verification failed: " + verr);
        }
        return tool_ok({
            {"ok", true},
            {"roomPath", exp.room_path},
            {"exportedShots", exp.exported_shots},
            {"exportedVideoClips", exp.exported_video_clips},
            {"exportedAudioClips", exp.exported_audio_clips},
            {"exportedMarkers", exp.exported_markers},
            {"totalDurationSec", exp.total_duration_sec},
            {"verifiedRoundtrip", verified}
        });
    }

    if (name == "open_in_directcut") {
        const std::string room_path = resolve_work_path(args.value("roomPath", ""), "deliver");
        const std::string url = args.value("mcpUrl", "http://127.0.0.1:47920/mcp");
        const auto nr = DirectCutBridge::notify_directcut_open(room_path, url);
        return tool_ok({
            {"ok", true},
            {"roomPath", room_path},
            {"mcpUrl", url},
            {"directcutReachable", nr.reachable},
            {"opened", nr.opened},
            {"httpStatus", nr.http_status},
            {"message", nr.message}
        });
    }

    return std::nullopt;
}

} // namespace directstudio
