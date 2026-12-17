// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/prompt_compiler.hpp"
#include "directstudio/studio_audit.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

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

const StudioAsset* find_asset_by_id(const std::vector<StudioAsset>& assets, const std::string& id) {
    for (const auto& a : assets) {
        if (a.id == id) return &a;
    }
    return nullptr;
}

std::string format_decimal_2(double v) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << v;
    return oss.str();
}

std::string join_lora_strength(const std::string& lora_path, double strength, const std::string& suffix = {}) {
    std::string out = lora_path + ":" + format_decimal_2(strength);
    if (!suffix.empty()) out += ":" + suffix;
    return out;
}

std::string build_upscaler_spec(const std::string& ckpt, const std::string& scale, const std::string& vae, const std::string& extra) {
    std::string spec = ckpt + ":" + scale;
    if (!vae.empty()) spec += ":vae=" + vae;
    if (!extra.empty()) spec += ":" + extra;
    return spec;
}

std::string format_decimal_trim(double v) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << v;
    std::string s = oss.str();
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s.empty() ? "0" : s;
}

std::string normalize_upscaler_engine(const std::string& engine) {
    const std::string low = lower_ascii(engine);
    if (low == "relayvsr_x4" || low == "relayvsr-x4" || low == "relay_x4") return "relayvsr_x4";
    if (low == "seedvr2_3b" || low == "seedvr2-3b" || low == "seedvr_3b") return "seedvr2_3b";
    if (low == "seedvr2_7b_sharp" || low == "seedvr2-7b-sharp" || low == "seedvr_7b_sharp") return "seedvr2_7b_sharp";
    if (low == "seedvr2_7b" || low == "seedvr2-7b" || low == "seedvr_7b") return "seedvr2_7b";
    return "relayvsr_x2";
}

bool is_upscaler_engine_id(const std::string& up) {
    const std::string low = lower_ascii(up);
    return low == "relayvsr_x2" || low == "relayvsr_x4" ||
           low == "seedvr2_3b" || low == "seedvr2_7b" || low == "seedvr2_7b_sharp";
}

std::string read_env_utf8(const char* name) {
#ifdef _WIN32
    if (!name) return {};
    const int wn = MultiByteToWideChar(CP_UTF8, 0, name, -1, nullptr, 0);
    if (wn <= 1) return {};
    std::wstring wname(static_cast<size_t>(wn), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, name, -1, wname.data(), wn);
    const DWORD len = GetEnvironmentVariableW(wname.c_str(), nullptr, 0);
    if (len == 0) return {};
    std::wstring wval(static_cast<size_t>(len), L'\0');
    const DWORD got = GetEnvironmentVariableW(wname.c_str(), wval.data(), len);
    if (got == 0) return {};
    wval.resize(got);
    const int n = WideCharToMultiByte(CP_UTF8, 0, wval.data(), static_cast<int>(wval.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wval.data(), static_cast<int>(wval.size()), out.data(), n, nullptr, nullptr);
    return out;
#else
    const char* v = std::getenv(name);
    return v ? std::string(v) : std::string{};
#endif
}

std::string quant_label_from_dit(const std::string& q) {
    if (q == "bf16") return "BF16";
    if (q == "nvfp4") return "NVFP4";
    if (q == "w4a8") return "W4A8";
    if (q == "int4") return "INT4";
    return "INT8";
}

std::string find_first_existing_model_file(
    const std::string& explicit_path,
    const std::vector<std::string>& roots,
    const std::vector<std::string>& subdirs,
    const std::vector<std::string>& filenames) {
    std::error_code ec;
    if (!explicit_path.empty()) {
        const fs::path ep = directcut::utf8_to_path(explicit_path);
        if (fs::exists(ep, ec) && fs::is_regular_file(ep, ec)) {
            return explicit_path;
        }
        ec.clear();
    }
    for (const auto& root : roots) {
        if (root.empty()) continue;
        const fs::path rp = directcut::utf8_to_path(root);
        if (!fs::exists(rp, ec)) {
            ec.clear();
            continue;
        }
        for (const auto& sub : subdirs) {
            for (const auto& fn : filenames) {
                const fs::path cand = sub.empty() ? (rp / directcut::utf8_to_path(fn))
                                                  : (rp / directcut::utf8_to_path(sub) / directcut::utf8_to_path(fn));
                if (fs::exists(cand, ec) && fs::is_regular_file(cand, ec)) {
                    return directcut::path_to_utf8(cand);
                }
                ec.clear();
            }
        }
    }
    return {};
}

} // namespace

std::string infer_dit_quant_from_filename(const std::string& path) {
    const std::string low = lower_ascii(path);
    if (low.find("nvfp4") != std::string::npos) return "nvfp4";
    if (low.find("w4a8") != std::string::npos)  return "w4a8";
    if (low.find("int4") != std::string::npos)  return "int4";
    if (low.find("bf16") != std::string::npos)  return "bf16";
    if (low.find("int8") != std::string::npos)  return "int8";
    return "int8";
}

std::string infer_text_quant_from_filename(const std::string& path) {
    const std::string low = lower_ascii(path);
    if (low.find("nvfp4") != std::string::npos) return "nvfp4";
    if (low.find("w4a8") != std::string::npos)  return "w4a8";
    if (low.find("int4") != std::string::npos)  return "int4";
    if (low.find("int8") != std::string::npos)  return "int8";
    return "auto";
}

ResolvedImageModelBundle resolve_image_model_bundle(const std::string& model_id, const TelaConfig& cfg) {
    ResolvedImageModelBundle out;
    out.model_id = lower_ascii(model_id);

    std::vector<std::string> roots;
    auto push_root = [&](const std::string& r) {
        if (r.empty()) return;
        for (const auto& ex : roots) {
            if (ex == r) return;
        }
        roots.push_back(r);
    };
    push_root(read_env_utf8("TELA_MODELS"));
    push_root(read_env_utf8("COMFYUI_MODELS"));
    push_root(cfg.models_dir);
    push_root(cfg.comfyui_models_dir);

    if (out.model_id == "h3_image") {
        out.checkpoint_path = find_first_existing_model_file(
            cfg.h3_image_checkpoint,
            roots,
            {"diffusion_models", "diffusion_models/H3", "diffusion_models/MiniMax"},
            {
                "minimax_h3_image_pruned_int8_convrot.safetensors",
                "minimax_h3_image_pruned_nvfp4.safetensors",
                "minimax_h3_image_pruned_w4a8.safetensors",
                "minimax_h3_image_pruned_bf16.safetensors"
            });
        out.text_encoder_path = find_first_existing_model_file(
            "",
            roots,
            {"text_encoders"},
            {
                "qwen3vl_32b_minimax_h3_nvfp4_awq.safetensors",
                "qwen3vl_32b_minimax_h3_int8_convrot.safetensors",
                "qwen3vl_32b_minimax_h3_bf16.safetensors"
            });
        out.vae_path = find_first_existing_model_file(
            cfg.h3_image_vae,
            roots,
            {"vae"},
            {"minimax_h3_image_vae_fp16.safetensors"});

        if (out.checkpoint_path.empty()) {
            out.missing_files.push_back("diffusion_models/minimax_h3_image_pruned_(int8_convrot|bf16|w4a8|nvfp4).safetensors");
        }
        if (out.text_encoder_path.empty()) {
            out.missing_files.push_back("text_encoders/qwen3vl_32b_minimax_h3_(int8_convrot|nvfp4_awq|bf16).safetensors");
        }
        if (out.vae_path.empty()) {
            out.missing_files.push_back("vae/minimax_h3_image_vae_fp16.safetensors");
        }
        out.dit_quant = infer_dit_quant_from_filename(out.checkpoint_path.empty() ? cfg.h3_image_checkpoint : out.checkpoint_path);
        out.text_quant = infer_text_quant_from_filename(out.text_encoder_path);
        out.detected_quant_label = quant_label_from_dit(out.dit_quant);
        return out;
    }

    // Default: ideogram_4_6 (ideogram-ai/Ideogram-4.6-dev-Comfy)
    out.model_id = "ideogram_4_6";
    out.checkpoint_path = find_first_existing_model_file(
        cfg.ideogram_checkpoint,
        roots,
        {"diffusion_models", "diffusion_models/Ideogram", "diffusion_models/ideogram"},
        {
            "ideogram_4.6_int8_convrot.safetensors",
            "ideogram_4.6_bf16.safetensors",
            "ideogram_4.6_dev_bf16.safetensors",
            "ideogram_4.6_dev_int8_convrot.safetensors"
        });
    out.text_encoder_path = find_first_existing_model_file(
        cfg.ideogram_text_encoder,
        roots,
        {"text_encoders"},
        {
            "qwen3vl_8b_int8_convrot.safetensors",
            "qwen3vl_8b_bf16.safetensors"
        });
    out.vae_path = find_first_existing_model_file(
        cfg.ideogram_vae,
        roots,
        {"vae"},
        {"flux2-vae.safetensors"});

    if (out.checkpoint_path.empty()) {
        out.missing_files.push_back("diffusion_models/ideogram_4.6_(int8_convrot|bf16).safetensors");
    }
    if (out.text_encoder_path.empty()) {
        out.missing_files.push_back("text_encoders/qwen3vl_8b_(int8_convrot|bf16).safetensors");
    }
    if (out.vae_path.empty()) {
        out.missing_files.push_back("vae/flux2-vae.safetensors");
    }
    out.dit_quant = infer_dit_quant_from_filename(out.checkpoint_path.empty() ? cfg.ideogram_checkpoint : out.checkpoint_path);
    out.text_quant = infer_text_quant_from_filename(out.text_encoder_path.empty() ? cfg.ideogram_text_encoder : out.text_encoder_path);
    out.detected_quant_label = quant_label_from_dit(out.dit_quant);
    return out;
}

ResolvedUpscalerBundle resolve_upscaler_bundle(const std::string& engine, const TelaConfig& cfg) {
    ResolvedUpscalerBundle out;
    out.engine_id = normalize_upscaler_engine(engine);

    std::vector<std::string> roots;
    auto push_root = [&](const std::string& r) {
        if (r.empty()) return;
        for (const auto& ex : roots) {
            if (ex == r) return;
        }
        roots.push_back(r);
    };
    push_root(read_env_utf8("TELA_MODELS"));
    push_root(read_env_utf8("COMFYUI_MODELS"));
    push_root(cfg.models_dir);
    push_root(cfg.comfyui_models_dir);

    const std::vector<std::string> relay_ckpt_subdirs = {"diffusion_models/Relayvsr", "diffusion_models/relayvsr", "diffusion_models"};
    const std::vector<std::string> relay_vae_subdirs = {"vae", "vae/Relayvsr", "vae/relayvsr"};
    const std::vector<std::string> sv_ckpt_subdirs = {"diffusion_models/Seedvr2", "diffusion_models/seedvr2", "SEEDVR2", "diffusion_models"};
    const std::vector<std::string> sv_vae_subdirs = {"vae/Seedvr2", "vae/seedvr2", "vae", "SEEDVR2"};
    const std::vector<std::string> sv_vae_files = {"seedvr2_ema_vae_fp16.safetensors", "ema_vae_fp16.safetensors"};

    if (out.engine_id == "relayvsr_x4") {
        out.family = "relayvsr";
        out.default_scale = 4.0;
        out.checkpoint_path = find_first_existing_model_file(
            cfg.relayvsr_x4_checkpoint,
            roots,
            relay_ckpt_subdirs,
            {
                "relayvsr_x4_int8_convrot.safetensors",
                "relayvsr_x4_lightx2v_int8_convrot.safetensors",
                "relayvsr_x4_bf16.safetensors"
            });
        out.vae_path = find_first_existing_model_file(
            cfg.relayvsr_x4_vae,
            roots,
            relay_vae_subdirs,
            {"relayvsr_flash_vae_x4_fp32.safetensors", "relayvsr_flash_vae_x4_fp16.safetensors"});
        if (out.checkpoint_path.empty()) {
            out.missing_files.push_back("diffusion_models/Relayvsr/relayvsr_x4_int8_convrot.safetensors");
        }
        if (out.vae_path.empty()) {
            out.missing_files.push_back("vae/relayvsr_flash_vae_x4_fp32.safetensors");
        }
    } else if (out.engine_id == "seedvr2_3b") {
        out.family = "seedvr2";
        out.default_scale = 2.0;
        out.checkpoint_path = find_first_existing_model_file(
            cfg.seedvr2_3b_checkpoint,
            roots,
            sv_ckpt_subdirs,
            {
                "seedvr2_3b_int8_convrot.safetensors",
                "seedvr2_3b_bf16.safetensors",
                "seedvr2_ema_3b_fp16.safetensors",
                "seedvr2_ema_3b_fp8_e4m3fn.safetensors"
            });
        out.vae_path = find_first_existing_model_file(cfg.seedvr2_vae, roots, sv_vae_subdirs, sv_vae_files);
        if (out.checkpoint_path.empty()) {
            out.missing_files.push_back("diffusion_models/Seedvr2/seedvr2_3b_int8_convrot.safetensors");
        }
        if (out.vae_path.empty()) {
            out.missing_files.push_back("vae/Seedvr2/seedvr2_ema_vae_fp16.safetensors");
        }
    } else if (out.engine_id == "seedvr2_7b") {
        out.family = "seedvr2";
        out.default_scale = 2.0;
        out.checkpoint_path = find_first_existing_model_file(
            cfg.seedvr2_7b_checkpoint,
            roots,
            sv_ckpt_subdirs,
            {
                "seedvr2_7b_int8_convrot.safetensors",
                "seedvr2_7b_bf16.safetensors",
                "seedvr2_ema_7b_fp16.safetensors"
            });
        out.vae_path = find_first_existing_model_file(cfg.seedvr2_vae, roots, sv_vae_subdirs, sv_vae_files);
        if (out.checkpoint_path.empty()) {
            out.missing_files.push_back("diffusion_models/Seedvr2/seedvr2_7b_int8_convrot.safetensors");
        }
        if (out.vae_path.empty()) {
            out.missing_files.push_back("vae/Seedvr2/seedvr2_ema_vae_fp16.safetensors");
        }
    } else if (out.engine_id == "seedvr2_7b_sharp") {
        out.family = "seedvr2";
        out.default_scale = 2.0;
        out.checkpoint_path = find_first_existing_model_file(
            cfg.seedvr2_7b_sharp_checkpoint,
            roots,
            sv_ckpt_subdirs,
            {
                "seedvr2_7b_sharp_int8_convrot.safetensors",
                "seedvr2_7b_sharp_bf16.safetensors",
                "seedvr2_ema_7b_sharp_fp16.safetensors",
                "seedvr2_ema_7b_sharp_bf16.safetensors",
                "seedvr2_ema_7b_sharp_fp8_e4m3fn_mixed_block35_fp16.safetensors"
            });
        out.vae_path = find_first_existing_model_file(cfg.seedvr2_vae, roots, sv_vae_subdirs, sv_vae_files);
        if (out.checkpoint_path.empty()) {
            out.missing_files.push_back("diffusion_models/Seedvr2/seedvr2_7b_sharp_(int8_convrot|bf16).safetensors");
        }
        if (out.vae_path.empty()) {
            out.missing_files.push_back("vae/Seedvr2/seedvr2_ema_vae_fp16.safetensors");
        }
    } else {
        out.engine_id = "relayvsr_x2";
        out.family = "relayvsr";
        out.default_scale = 2.0;
        out.checkpoint_path = find_first_existing_model_file(
            cfg.relayvsr_x2_checkpoint,
            roots,
            relay_ckpt_subdirs,
            {
                "relayvsr_x2_lightx2v_int8_convrot.safetensors",
                "relayvsr_x2_int8_convrot.safetensors",
                "relayvsr_x2_bf16.safetensors"
            });
        out.vae_path = find_first_existing_model_file(
            cfg.relayvsr_x2_vae,
            roots,
            relay_vae_subdirs,
            {"relayvsr_flash_vae_x2_fp32.safetensors", "relayvsr_flash_vae_x2_fp16.safetensors"});
        if (out.checkpoint_path.empty()) {
            out.missing_files.push_back("diffusion_models/Relayvsr/relayvsr_x2_lightx2v_int8_convrot.safetensors");
        }
        if (out.vae_path.empty()) {
            out.missing_files.push_back("vae/relayvsr_flash_vae_x2_fp32.safetensors");
        }
    }

    const std::string q_src = !out.checkpoint_path.empty()
        ? out.checkpoint_path
        : (out.engine_id == "relayvsr_x4" ? cfg.relayvsr_x4_checkpoint
           : out.engine_id == "seedvr2_3b" ? cfg.seedvr2_3b_checkpoint
           : out.engine_id == "seedvr2_7b" ? cfg.seedvr2_7b_checkpoint
           : out.engine_id == "seedvr2_7b_sharp" ? cfg.seedvr2_7b_sharp_checkpoint
           : cfg.relayvsr_x2_checkpoint);
    out.default_quant = (lower_ascii(q_src).find("bf16") != std::string::npos) ? "bf16" : "int8";
    out.detected_quant_label = (out.default_quant == "bf16") ? "BF16" : "INT8";
    return out;
}

std::string build_tela_upscaler_spec_string(
    const std::string& engine,
    const TelaConfig& cfg,
    const UpscaleOptions& opts) {
    const ResolvedUpscalerBundle bundle = resolve_upscaler_bundle(engine, cfg);
    std::string ckpt = bundle.checkpoint_path;
    if (ckpt.empty()) {
        if (bundle.engine_id == "relayvsr_x4") ckpt = cfg.relayvsr_x4_checkpoint;
        else if (bundle.engine_id == "seedvr2_3b") ckpt = cfg.seedvr2_3b_checkpoint;
        else if (bundle.engine_id == "seedvr2_7b") ckpt = cfg.seedvr2_7b_checkpoint;
        else if (bundle.engine_id == "seedvr2_7b_sharp") ckpt = cfg.seedvr2_7b_sharp_checkpoint;
        else ckpt = cfg.relayvsr_x2_checkpoint;
    }
    std::string vae = bundle.vae_path;
    if (vae.empty()) {
        if (bundle.engine_id == "relayvsr_x4") vae = cfg.relayvsr_x4_vae;
        else if (bundle.family == "seedvr2") vae = cfg.seedvr2_vae;
        else vae = cfg.relayvsr_x2_vae;
    }

    double eff_scale = bundle.default_scale;
    if (bundle.family == "seedvr2" && opts.scale > 0.0) {
        eff_scale = std::clamp(opts.scale, 1.25, 4.0);
    }
    std::string scale_tok;
    if (std::abs(eff_scale - std::round(eff_scale)) < 0.01) {
        scale_tok = "x" + std::to_string(static_cast<int>(std::lround(eff_scale)));
    } else {
        scale_tok = "x" + format_decimal_trim(eff_scale);
    }

    const std::string q = (lower_ascii(opts.quant) == "bf16") ? "bf16" : "int8";
    std::string extra = "quant=" + q;

    if (bundle.family == "seedvr2") {
        const std::string cf_low = lower_ascii(opts.color_fix);
        const std::string cf = (cf_low == "wavelet" || cf_low == "adain" || cf_low == "off") ? cf_low : "lab";
        extra += ":color-fix=" + cf;
        if (opts.batch > 0) extra += ":batch=" + std::to_string(opts.batch);
        if (opts.overlap > 0) extra += ":overlap=" + std::to_string(opts.overlap);
        if (opts.noise >= 0.0) extra += ":noise=" + format_decimal_trim(std::clamp(opts.noise, 0.0, 1.0));
    } else {
        if (opts.interval > 0 && opts.interval != 15) {
            extra += ":interval=" + std::to_string(opts.interval);
        }
    }

    if (opts.detail >= 0.0) {
        extra += ":detail=" + format_decimal_trim(std::clamp(opts.detail, 0.0, 1.0));
    }
    if (opts.tile > 0) {
        extra += ":tile=" + std::to_string(opts.tile);
        if (opts.tile_overlap > 0) {
            extra += ":tile-overlap=" + std::to_string(opts.tile_overlap);
        }
    }
    if (opts.seed > 0) {
        extra += ":seed=" + std::to_string(opts.seed);
    }

    return build_upscaler_spec(ckpt, scale_tok, vae, extra);
}

std::string resolve_controlnet_union_path(const TelaConfig& cfg) {
    std::vector<std::string> roots;
    auto push_root = [&](const std::string& r) {
        if (r.empty()) return;
        for (const auto& ex : roots) {
            if (ex == r) return;
        }
        roots.push_back(r);
    };
    push_root(read_env_utf8("TELA_MODELS"));
    push_root(read_env_utf8("COMFYUI_MODELS"));
    push_root(cfg.models_dir);
    push_root(cfg.comfyui_models_dir);

    return find_first_existing_model_file(
        cfg.fun_controlnet_union,
        roots,
        {"model_patches", "controlnet", "controlnet/H3"},
        {
            "minimax_h3_fun_controlnet_union_pruned_int8_convrot.safetensors",
            "minimax_h3_fun_controlnet_union_pruned_bf16.safetensors",
            "minimax_h3_fun_controlnet_union_bf16.safetensors"
        });
}

int align_h3_frames(int frames) {
    const int clamped = std::clamp(frames, 5, 362);
    const int k = std::max(0, static_cast<int>(std::lround(static_cast<double>(clamped - 5) / 17.0)));
    return std::clamp(17 * k + 5, 5, 362);
}

int frames_from_duration_sec(double duration_sec, double fps) {
    const double eff_fps = fps > 0.0 ? fps : 24.0;
    const int raw_frames = static_cast<int>(std::lround(std::clamp(duration_sec, 0.2, 20.0) * eff_fps));
    return align_h3_frames(raw_frames);
}

int align_dim_32(int dim) {
    const int clamped = std::max(64, dim);
    const int aligned = ((clamped + 16) / 32) * 32;
    return std::max(64, aligned);
}

std::pair<int, int> resolve_video_preset_dims(const std::string& resolution, const std::string& aspect_ratio) {
    const std::string r = lower_ascii(resolution);
    const std::string a = lower_ascii(aspect_ratio);
    int tier = 1; // 0=480p, 1=544p, 2=768p, 3=1080p
    if (r == "480p" || r == "fast") tier = 0;
    else if (r == "768p" || r == "0.98mp") tier = 2;
    else if (r == "1080p" || r == "fhd" || r == "2k") tier = 3;

    struct Row { const char* ratio; std::array<std::pair<int, int>, 4> dims; };
    static const std::array<Row, 6> kMatrix = {{
        {"16:9", {{{832, 480}, {960, 544},  {1344, 768},  {1920, 1088}}}},
        {"9:16", {{{480, 832}, {544, 960},  {768, 1344},  {1088, 1920}}}},
        {"1:1",  {{{608, 608}, {736, 736},  {992, 992},   {1440, 1440}}}},
        {"4:3",  {{{704, 544}, {832, 640},  {1152, 864},  {1664, 1248}}}},
        {"3:4",  {{{544, 704}, {640, 832},  {864, 1152},  {1248, 1664}}}},
        {"21:9", {{{960, 416}, {1120, 480}, {1536, 640},  {2176, 928}}}}
    }};
    for (const auto& row : kMatrix) {
        if (a == row.ratio) {
            return row.dims[static_cast<size_t>(tier)];
        }
    }
    return kMatrix[0].dims[static_cast<size_t>(tier)];
}

std::pair<int, int> compute_video_render_dims(const StudioShot& shot, QualityTier tier) {
    const int base_w = align_dim_32(shot.width > 0 ? shot.width : 960);
    const int base_h = align_dim_32(shot.height > 0 ? shot.height : 544);
    auto infer_ratio = [&]() -> std::string {
        if (!shot.video_aspect_ratio.empty() && shot.video_aspect_ratio != "custom") {
            return shot.video_aspect_ratio;
        }
        const double r = static_cast<double>(base_w) / std::max(1, base_h);
        if (r >= 2.0) return "21:9";
        if (r >= 1.55) return "16:9";
        if (r >= 1.15) return "4:3";
        if (r <= 0.65) return "9:16";
        if (r <= 0.85) return "3:4";
        return "1:1";
    };
    if (tier == QualityTier::Native1080p) {
        if (static_cast<int64_t>(base_w) * base_h < 1500000LL) {
            return resolve_video_preset_dims("1080p", infer_ratio());
        }
        return {base_w, base_h};
    }
    if (tier == QualityTier::BalancedLatentUp || tier == QualityTier::Refine7B) {
        if (static_cast<int64_t>(base_w) * base_h > 900000LL) {
            return {align_dim_32(base_w / 2), align_dim_32(base_h / 2)};
        }
        return {base_w, base_h};
    }
    return {base_w, base_h};
}

std::pair<int, int> resolve_image_preset_dims(const std::string& resolution, const std::string& aspect_ratio) {
    const std::string r = lower_ascii(resolution);
    const std::string a = lower_ascii(aspect_ratio);
    int tier = 1; // 0=720p, 1=1k, 2=1.5k, 3=2k
    if (r == "720p" || r == "768p" || r == "preview") tier = 0;
    else if (r == "1.5k" || r == "1536") tier = 2;
    else if (r == "2k" || r == "2048") tier = 3;

    struct Row { const char* ratio; std::array<std::pair<int, int>, 4> dims; };
    static const std::array<Row, 8> kMatrix = {{
        {"1:1",  {{{768, 768},   {1024, 1024}, {1344, 1344}, {1536, 1536}}}},
        {"16:9", {{{1024, 576},  {1344, 768},  {1792, 1024}, {2048, 1152}}}},
        {"9:16", {{{576, 1024},  {768, 1344},  {1024, 1792}, {1152, 2048}}}},
        {"3:4",  {{{672, 896},   {896, 1184},  {1152, 1536}, {1344, 1792}}}},
        {"4:3",  {{{896, 672},   {1184, 896},  {1536, 1152}, {1792, 1344}}}},
        {"2:3",  {{{640, 960},   {832, 1248},  {1088, 1632}, {1248, 1888}}}},
        {"3:2",  {{{960, 640},   {1248, 832},  {1632, 1088}, {1888, 1248}}}},
        {"21:9", {{{1152, 512},  {1536, 672},  {2048, 896},  {2304, 992}}}}
    }};
    for (const auto& row : kMatrix) {
        if (a == row.ratio) {
            return row.dims[static_cast<size_t>(tier)];
        }
    }
    return kMatrix[0].dims[static_cast<size_t>(tier)];
}

PromptLintResult lint_h3_prompt(const std::string& prompt, ShotMode mode, double cfg) {
    PromptLintResult res;
    if (prompt.empty()) {
        res.ok = false;
        res.issues.push_back({
            "error",
            "empty_prompt",
            "Prompt cannot be empty.",
            "Provide concrete subject, action, lighting, and acoustic atmosphere description."
        });
        return res;
    }

    const std::string low = lower_ascii(prompt);
    if (mode != ShotMode::Image && cfg <= 1.05) {
        static const std::array<std::pair<const char*, const char*>, 8> kBannedNegatives = {{
            {"no music", "Replace negative music prohibition with diegetic sound description (e.g., quiet ambient room tone)."},
            {"no background music", "Remove negative BGM phrase; CFG=1.0 models invert negative nouns into BGM harmonics."},
            {"no crying", "Describe calm composed facial muscles positively instead of 'no crying'."},
            {"no text", "Omit 'no text'; specify clean wall/surface texture positively."},
            {"no subtitle", "Omit 'no subtitle'; avoid bare quote ellipsis that triggers burned-in captions."},
            {"without music", "Use positive diegetic acoustic wording rather than 'without music'."},
            {"without blur", "Describe crisp sharp focus positively instead of 'without blur'."},
            {"no crowd", "Specify 'empty street' or 'alone in frame' positively rather than 'no crowd'."}
        }};
        for (const auto& [needle, fix] : kBannedNegatives) {
            if (low.find(needle) != std::string::npos) {
                res.ok = false;
                res.issues.push_back({
                    "error",
                    "cfg1_negative_phrase",
                    std::string("Banned negative phrase under CFG=1.0: '") + needle + "'",
                    fix
                });
            }
        }
    }

    if (mode != ShotMode::Image && low.find("...") != std::string::npos &&
        (prompt.find('"') != std::string::npos || prompt.find("“") != std::string::npos)) {
        res.issues.push_back({
            "warning",
            "ellipsis_in_quotes",
            "Quotes containing ellipsis may induce unwanted burned-in subtitles on 16:9 frames.",
            "Use clean dialogue markers (<d>...</d>) or shorten ellipsis."
        });
    }

    return res;
}

std::vector<std::string> build_tela_render_args(
    const StudioShot& shot,
    QualityTier tier,
    const TelaConfig& cfg,
    const std::string& output_path,
    const std::vector<StudioAsset>& assets,
    const std::string& vram_budget_override,
    const StudioShot* prev_shot,
    const StudioShot* next_shot) {
    std::vector<std::string> args;
    const std::string budget = !vram_budget_override.empty() ? vram_budget_override : cfg.vram_budget;

    if (shot.mode == ShotMode::Image) {
        const int w = align_dim_32(shot.width > 0 ? shot.width : 1024);
        const int h = align_dim_32(shot.height > 0 ? shot.height : 1024);
        const std::string model = lower_ascii(shot.image_model.empty() ? "ideogram_4_6" : shot.image_model);
        const int default_steps = (model == "h3_ref2va_still") ? 12 : 8;
        const int steps = std::clamp(shot.steps > 0 ? shot.steps : default_steps, 1, 50);
        const std::string sampler = !shot.sampler.empty() ? shot.sampler : "euler";
        const std::string cfg_str = (shot.cfg_scale > 0.0) ? format_decimal_2(shot.cfg_scale) : "1.0";
        const double lora_strength = std::clamp(shot.lora_strength > 0.0 ? shot.lora_strength : 0.75, 0.05, 2.0);
        const bool suppress_skin_lora = std::find(shot.dials.begin(), shot.dials.end(), "no_skin_lora") != shot.dials.end();

        if (model == "h3_image") {
            const auto bundle = resolve_image_model_bundle("h3_image", cfg);
            const std::string ckpt = !bundle.checkpoint_path.empty() ? bundle.checkpoint_path : cfg.h3_image_checkpoint;
            const std::string vae = !bundle.vae_path.empty() ? bundle.vae_path : cfg.h3_image_vae;
            args.insert(args.end(), {
                "--checkpoint", ckpt,
                "--image-vae", vae,
                "--quant", "dit=" + bundle.dit_quant,
                "--quant", "text=" + (bundle.text_quant.empty() ? "nvfp4" : bundle.text_quant)
            });
            if (!bundle.text_encoder_path.empty()) {
                args.insert(args.end(), {"--text-encoder", bundle.text_encoder_path});
            }
            if (!shot.lora_path.empty()) {
                args.insert(args.end(), {"--lora", join_lora_strength(shot.lora_path, lora_strength)});
            }
        } else if (model == "fasth3_omniref_still") {
            args.insert(args.end(), {
                "--checkpoint", cfg.h3_omniref_checkpoint,
                "--quant", "dit=int8",
                "--quant", "text=nvfp4",
                "--audio", "none"
            });
            if (!shot.lora_path.empty()) {
                args.insert(args.end(), {"--lora", join_lora_strength(shot.lora_path, lora_strength)});
            }
        } else if (model == "h3_fl2va_still") {
            args.insert(args.end(), {
                "--checkpoint", cfg.h3_fl2va_checkpoint,
                "--quant", "dit=int8",
                "--quant", "text=nvfp4",
                "--audio", "none"
            });
            if (!shot.lora_path.empty()) {
                args.insert(args.end(), {"--lora", join_lora_strength(shot.lora_path, lora_strength)});
            } else if (!cfg.h3_turbo8_lora.empty()) {
                args.insert(args.end(), {"--lora", cfg.h3_turbo8_lora + ":1.0"});
            }
        } else if (model == "h3_ref2va_still") {
            args.insert(args.end(), {
                "--checkpoint", cfg.h3_ref2va_checkpoint,
                "--quant", "dit=int8",
                "--quant", "text=nvfp4",
                "--audio", "none"
            });
            if (!shot.lora_path.empty()) {
                args.insert(args.end(), {"--lora", join_lora_strength(shot.lora_path, lora_strength)});
            }
        } else if (model == "custom" && !shot.custom_checkpoint.empty()) {
            const std::string low_ckpt = lower_ascii(shot.custom_checkpoint);
            const std::string dit_q = infer_dit_quant_from_filename(shot.custom_checkpoint);
            args.insert(args.end(), {"--checkpoint", shot.custom_checkpoint});
            if (low_ckpt.find("ideogram") != std::string::npos) {
                const auto bundle = resolve_image_model_bundle("ideogram_4_6", cfg);
                args.insert(args.end(), {
                    "--text-encoder", !bundle.text_encoder_path.empty() ? bundle.text_encoder_path : cfg.ideogram_text_encoder,
                    "--vae", !bundle.vae_path.empty() ? bundle.vae_path : cfg.ideogram_vae,
                    "--quant", "dit=" + dit_q,
                    "--quant", "text=" + bundle.text_quant
                });
            } else if (low_ckpt.find("h3_image") != std::string::npos) {
                const auto bundle = resolve_image_model_bundle("h3_image", cfg);
                args.insert(args.end(), {
                    "--image-vae", !bundle.vae_path.empty() ? bundle.vae_path : cfg.h3_image_vae,
                    "--quant", "dit=" + dit_q,
                    "--quant", "text=" + bundle.text_quant
                });
                if (!bundle.text_encoder_path.empty()) {
                    args.insert(args.end(), {"--text-encoder", bundle.text_encoder_path});
                }
            } else {
                args.insert(args.end(), {
                    "--quant", "dit=" + dit_q,
                    "--quant", "text=auto",
                    "--audio", "none"
                });
            }
            if (!shot.lora_path.empty()) {
                args.insert(args.end(), {"--lora", join_lora_strength(shot.lora_path, lora_strength)});
            }
        } else {
            // Default: Explicit Ideogram 4.6 dev paths (NEVER use --preset ideogram4.6 due to packaged CLI flag bug)
            const auto bundle = resolve_image_model_bundle("ideogram_4_6", cfg);
            const std::string ckpt = !bundle.checkpoint_path.empty() ? bundle.checkpoint_path : cfg.ideogram_checkpoint;
            const std::string te = !bundle.text_encoder_path.empty() ? bundle.text_encoder_path : cfg.ideogram_text_encoder;
            const std::string vae = !bundle.vae_path.empty() ? bundle.vae_path : cfg.ideogram_vae;
            args.insert(args.end(), {
                "--checkpoint", ckpt,
                "--text-encoder", te,
                "--vae", vae,
                "--quant", "dit=" + bundle.dit_quant,
                "--quant", "text=" + bundle.text_quant
            });
            if (!shot.lora_path.empty()) {
                args.insert(args.end(), {"--lora", join_lora_strength(shot.lora_path, lora_strength)});
            } else if (!suppress_skin_lora && !cfg.ideogram_skin_lora.empty() && fs::exists(directcut::utf8_to_path(cfg.ideogram_skin_lora))) {
                args.insert(args.end(), {"--lora", join_lora_strength(cfg.ideogram_skin_lora, lora_strength, "fold")});
            }
        }

        args.insert(args.end(), {
            "--steps", std::to_string(steps),
            "--sampler", sampler,
            "--cfg", cfg_str
        });

        const std::string task = lower_ascii(shot.image_task.empty() ? "t2i" : shot.image_task);
        const bool is_ideogram = (model != "h3_image" && model != "fasth3_omniref_still" &&
                                  model != "h3_fl2va_still" && model != "h3_ref2va_still" &&
                                  (model != "custom" || lower_ascii(shot.custom_checkpoint).find("ideogram") != std::string::npos));

        int ref_count = 0;
        if (!shot.source_image_path.empty() && task != "t2i") {
            if (!is_ideogram && task == "inpaint") {
                args.insert(args.end(), {
                    "--canvas", shot.source_image_path,
                    "--denoise", format_decimal_2(std::clamp(shot.denoise, 0.05, 1.0))
                });
                if (!shot.mask_image_path.empty()) {
                    args.insert(args.end(), {"--mask", shot.mask_image_path + ":feather=8"});
                }
            } else {
                // Instruction edit (--ref <source>:match), plus Ideogram --snapback on;
                // Ideogram inpaint falls back safely here because Tela v0.5.21 Ideogram rejects --canvas.
                args.insert(args.end(), {"--ref", shot.source_image_path + ":match"});
                ++ref_count;
                if (is_ideogram && shot.snapback) {
                    args.insert(args.end(), {"--snapback", "on"});
                }
            }
        }

        for (const auto& b : shot.refs) {
            if (ref_count >= 4) break;
            if (const auto* a = find_asset_by_id(assets, b.asset_id)) {
                if (!a->file_path.empty() && a->file_path != shot.source_image_path) {
                    const std::string sm = b.size_mode.empty() ? "match" : b.size_mode;
                    args.insert(args.end(), {"--ref", a->file_path + ":" + sm});
                    ++ref_count;
                }
            }
        }

        const std::string pmode = (cfg.preview_mode == "off" || cfg.preview_mode == "auto" || cfg.preview_mode == "on")
            ? cfg.preview_mode : std::string("on");
        args.insert(args.end(), {
            "--size", std::to_string(w) + "x" + std::to_string(h),
            "--frames", "1",
            "--seed", std::to_string(shot.seed),
            "--prompt", shot.prompt,
            "--preview", pmode
        });
        if (pmode != "off" && std::abs(cfg.preview_scale - 1.0) > 0.01) {
            args.insert(args.end(), {"--preview-scale", format_decimal_2(std::clamp(cfg.preview_scale, 0.5, 4.0))});
        }

        const std::string up = lower_ascii(shot.upscale_after);
        std::string target_up;
        if (is_upscaler_engine_id(up)) {
            target_up = up;
        } else if (up == "none" || up.empty()) {
            if (tier == QualityTier::Refine7B) target_up = "seedvr2_7b";
            else if (tier == QualityTier::BalancedLatentUp) target_up = "relayvsr_x2";
        }
        if (!target_up.empty()) {
            UpscaleOptions uopts;
            uopts.color_fix = "lab";
            uopts.seed = shot.seed;
            args.insert(args.end(), {
                "--upscaler",
                build_tela_upscaler_spec_string(target_up, cfg, uopts)
            });
        }
        if (!budget.empty() && budget != "auto") {
            args.insert(args.end(), {"--vram-budget", budget});
        } else {
            args.insert(args.end(), {"--cuda-graph", "auto"});
        }
        args.insert(args.end(), {"-o", output_path});
        return args;
    }

    if (shot.mode == ShotMode::UpscaleOnly) {
        std::string in_path;
        if (const auto* t = shot.resolved_take()) in_path = t->output_path;
        if (in_path.empty() && shot.first_frame_asset_id.has_value()) {
            if (const auto* a = find_asset_by_id(assets, *shot.first_frame_asset_id)) in_path = a->file_path;
        }
        const std::string engine = (tier == QualityTier::Refine7B) ? "seedvr2_7b" : "relayvsr_x2";
        return build_tela_upscale_args(in_path, engine, cfg, output_path, 15, "lab", budget);
    }

    // Video generation modes (T2VA / I2VA / FL2VA / Ref2VA / Motion2VA)
    const int frames = align_h3_frames(shot.frames);
    const bool is_ref2va = (shot.mode == ShotMode::Ref2VA);
    const bool is_motion2va = (shot.mode == ShotMode::Motion2VA);
    const bool is_omni = is_ref2va || is_motion2va;
    const std::string& ckpt = is_omni ? cfg.h3_ref2va_checkpoint : cfg.h3_fl2va_checkpoint;

    const auto [gen_w, gen_h] = compute_video_render_dims(shot, tier);

    const int steps = is_omni
        ? (shot.steps > 0 ? std::clamp(shot.steps, 4, 30) : 8)
        : ((tier == QualityTier::Draft) ? 4 : 8);
    args.insert(args.end(), {"--checkpoint", ckpt});
    if (!is_omni) {
        const std::string lora = (steps == 4) ? cfg.h3_turbo4_lora : cfg.h3_turbo8_lora;
        args.insert(args.end(), {"--lora", lora + ":1.0"});
    }
    args.insert(args.end(), {
        "--steps", std::to_string(steps),
        "--sampler", "euler",
        "--cfg", "1.0",
        "--shift", "12/3",
        "--cuda-graph", "auto",
        "--quant", "dit=int8",
        "--quant", "vae-video-enc=fp16",
        "--quant", "text=nvfp4"
    });
    if (shot.spark) {
        args.insert(args.end(), {"--spark", "on", "--spark-reblock-reuse", "on"});
    }
    if (budget == "auto" && cfg.preload_codecs) {
        args.insert(args.end(), {"--preload-codecs", "on"});
    }

    if ((shot.mode == ShotMode::I2VA || shot.mode == ShotMode::FL2VA) && shot.first_frame_asset_id.has_value()) {
        if (const auto* a = find_asset_by_id(assets, *shot.first_frame_asset_id)) {
            if (!a->file_path.empty()) args.insert(args.end(), {"--first-frame", a->file_path});
        }
    }
    if (shot.mode == ShotMode::FL2VA && shot.last_frame_asset_id.has_value()) {
        if (const auto* a = find_asset_by_id(assets, *shot.last_frame_asset_id)) {
            if (!a->file_path.empty()) args.insert(args.end(), {"--last-frame", a->file_path});
        }
    }

    if (is_omni && shot.ref_cache_dna) {
        args.insert(args.end(), {"--ref-cache", "dna"});
    }

    bool has_visual_ref = false;
    bool has_custom_audio = false;
    for (const auto& b : shot.refs) {
        const auto* a = find_asset_by_id(assets, b.asset_id);
        if (!a) continue;
        if (a->kind == AssetKind::RefMod && a->refmod_path.has_value()) {
            args.insert(args.end(), {"--refmod", join_lora_strength(*a->refmod_path, b.strength)});
            has_visual_ref = true;
        } else if (a->kind == AssetKind::Audio && !a->file_path.empty()) {
            args.insert(args.end(), {"--audio", a->file_path});
            has_custom_audio = true;
        } else if (!a->file_path.empty()) {
            const std::string sm = b.size_mode.empty() ? "match" : b.size_mode;
            args.insert(args.end(), {"--ref", a->file_path + ":" + sm});
            has_visual_ref = true;
        }
    }

    // Fallback: if Motion2VA has no explicit ref binding yet, promote bound first_frame as <Picture 1>
    if (is_motion2va && !has_visual_ref && shot.first_frame_asset_id.has_value()) {
        if (const auto* a = find_asset_by_id(assets, *shot.first_frame_asset_id); a && !a->file_path.empty()) {
            args.insert(args.end(), {"--ref", a->file_path + ":match"});
        }
    }

    std::string motion_src = shot.motion_video_path;
    if (is_motion2va && motion_src.empty() && shot.motion_video_asset_id.has_value()) {
        if (const auto* ma = find_asset_by_id(assets, *shot.motion_video_asset_id)) {
            motion_src = ma->file_path;
        }
    }
    const bool is_controlnet_motion = is_motion2va && (lower_ascii(shot.motion_engine) == "controlnet_canny");
    if (is_motion2va && !motion_src.empty()) {
        if (is_controlnet_motion) {
            const std::string cn = resolve_controlnet_union_path(cfg);
            const std::string cn_path = !cn.empty() ? cn : cfg.fun_controlnet_union;
            const double st = std::clamp(shot.motion_strength, 0.1, 2.0);
            const double ep = std::clamp(shot.motion_end_pct, 0.1, 1.0);
            args.insert(args.end(), {
                "--controlnet", cn_path + ":" + format_decimal_2(st) + ":0.0:" + format_decimal_2(ep),
                "--control", motion_src
            });
        } else {
            args.insert(args.end(), {"--ref", motion_src + ":0.25mp"});
        }
    }

    if (!has_custom_audio) {
        if (is_motion2va) {
            const std::string mam = lower_ascii(shot.motion_audio_mode);
            if (!shot.generate_audio || mam == "none") {
                args.insert(args.end(), {"--audio", "none"});
            } else if (mam == "forced" && !is_controlnet_motion) {
                args.insert(args.end(), {"--audio", "forced"});
            } else {
                args.insert(args.end(), {"--audio", "generate"});
            }
        } else if (shot.generate_audio) {
            args.insert(args.end(), {"--audio", "generate"});
        } else {
            args.insert(args.end(), {"--audio", "none"});
        }
    }

    for (const auto& d : shot.dials) {
        if (!d.empty()) args.insert(args.end(), {"--dial", d});
    }

    const std::string compiled_prompt = compile_shot_prompt_with_continuity(shot, prev_shot, next_shot);
    const std::string pmode = (cfg.preview_mode == "off" || cfg.preview_mode == "auto" || cfg.preview_mode == "on")
        ? cfg.preview_mode : std::string("on");
    args.insert(args.end(), {
        "--size", std::to_string(gen_w) + "x" + std::to_string(gen_h),
        "--frames", std::to_string(frames),
        "--seed", std::to_string(shot.seed),
        "--prompt", compiled_prompt,
        "--preview", pmode
    });
    if (pmode != "off" && std::abs(cfg.preview_scale - 1.0) > 0.01) {
        args.insert(args.end(), {"--preview-scale", format_decimal_2(std::clamp(cfg.preview_scale, 0.5, 4.0))});
    }

    if (tier == QualityTier::BalancedLatentUp && !cfg.latent_upscaler_3d.empty()) {
        // Empirical sweet spot: 0.89s latent upscale, near-native LapVar, zero deload!
        args.insert(args.end(), {"--latent-upscaler", cfg.latent_upscaler_3d});
    } else if (tier == QualityTier::Refine7B && !cfg.seedvr2_7b_checkpoint.empty()) {
        UpscaleOptions uopts;
        uopts.color_fix = "lab";
        uopts.seed = shot.seed;
        args.insert(args.end(), {
            "--upscaler",
            build_tela_upscaler_spec_string("seedvr2_7b", cfg, uopts)
        });
    }

    if (!budget.empty() && budget != "auto") {
        args.insert(args.end(), {"--vram-budget", budget});
    }
    args.insert(args.end(), {"-o", output_path});
    return args;
}

std::vector<std::string> build_tela_upscale_args(
    const std::string& input_path,
    const std::string& engine,
    const TelaConfig& cfg,
    const std::string& output_path,
    const UpscaleOptions& opts) {
    std::vector<std::string> args = {"-i", input_path};
    const std::string spec = build_tela_upscaler_spec_string(engine, cfg, opts);
    const std::string pmode = (cfg.preview_mode == "off" || cfg.preview_mode == "auto" || cfg.preview_mode == "on")
        ? cfg.preview_mode : std::string("on");
    args.insert(args.end(), {"--upscaler", spec, "--preview", pmode});
    if (pmode != "off" && std::abs(cfg.preview_scale - 1.0) > 0.01) {
        args.insert(args.end(), {"--preview-scale", format_decimal_2(std::clamp(cfg.preview_scale, 0.5, 4.0))});
    }
    const std::string budget = !opts.vram_budget_override.empty() ? opts.vram_budget_override : cfg.vram_budget;
    if (!budget.empty() && budget != "auto") {
        args.insert(args.end(), {"--vram-budget", budget});
    }
    args.insert(args.end(), {"-o", output_path});
    return args;
}

std::vector<std::string> build_tela_upscale_args(
    const std::string& input_path,
    const std::string& engine,
    const TelaConfig& cfg,
    const std::string& output_path,
    int interval,
    const std::string& color_fix,
    const std::string& vram_budget_override) {
    UpscaleOptions opts;
    opts.interval = interval;
    opts.color_fix = color_fix;
    opts.vram_budget_override = vram_budget_override;
    return build_tela_upscale_args(input_path, engine, cfg, output_path, opts);
}

namespace {

bool is_default_serve_worker_lora(ShotMode mode, const std::string& lora_path) {
    const std::string name = lower_ascii(fs::path(directcut::utf8_to_path(lora_path)).filename().string());
    if (name.empty()) return true;
    if (mode == ShotMode::Image) {
        return name == "id46dev_nb3_000001400.safetensors";
    }
    return name == "minimax_h3_fl2v_turbo_4step_v1.0_768p_comfyui_bf16.safetensors" ||
           name.find("h3_fl2v_turbo_4step") != std::string::npos;
}

void append_serve_lora_option(nlohmann::json& opts, const StudioShot& shot) {
    if (shot.lora_path.empty() || lower_ascii(shot.lora_path) == "none") return;
    if (is_default_serve_worker_lora(shot.mode, shot.lora_path)) return;
    const double strength = std::clamp(shot.lora_strength > 0.0 ? shot.lora_strength : 0.75, 0.05, 2.0);
    opts.push_back("lora=" + join_lora_strength(shot.lora_path, strength));
}

} // namespace

ServePayloadResult build_serve_payload_safe(const StudioShot& shot, bool allow_upscaler_in_serve) {
    ServePayloadResult out;
    if (allow_upscaler_in_serve) {
        out.ok = false;
        out.error = "Safety guard: pixel upscaler inside tela serve requests is forbidden to prevent base generator deload (e.g. 20s 32B TE reload penalty). Use standalone tela render or --latent-upscaler instead.";
        return out;
    }

    // Never inject --spectral / spectral= in serve or CLI defaults (empirical v0.5.23 audit: disables cuda_graph and degrades face/props).
    if (shot.mode == ShotMode::Image) {
        const int w = align_dim_32(shot.width > 0 ? shot.width : 1024);
        const int h = align_dim_32(shot.height > 0 ? shot.height : 1024);
        nlohmann::json opts = nlohmann::json::array();
        append_serve_lora_option(opts, shot);
        out.payload = {
            {"prompt", shot.prompt},
            {"size", std::to_string(w) + "x" + std::to_string(h)},
            {"steps", std::clamp(shot.steps > 0 ? shot.steps : 8, 4, 28)},
            {"seed", shot.seed},
            {"response_format", "b64_json"}
        };
        if (!opts.empty()) {
            out.payload["options"] = std::move(opts);
        }
        return out;
    }

    const int frames = align_h3_frames(shot.frames);
    const int w = align_dim_32(shot.width > 0 ? shot.width : 960);
    const int h = align_dim_32(shot.height > 0 ? shot.height : 544);
    nlohmann::json opts = nlohmann::json::array({"cfg=1.0", "shift=12/3"});
    if (shot.spark) opts.push_back("spark=on");
    if (shot.generate_audio) opts.push_back("audio=generate");
    append_serve_lora_option(opts, shot);

    out.payload = {
        {"prompt", shot.prompt},
        {"size", std::to_string(w) + "x" + std::to_string(h)},
        {"frames", frames},
        {"steps", std::clamp(shot.steps > 0 ? shot.steps : 4, 2, 30)},
        {"seed", shot.seed},
        {"options", std::move(opts)}
    };
    return out;
}

} // namespace directstudio
