// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/prompt_compiler.hpp"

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

int align_h3_frames(int frames) {
    const int clamped = std::clamp(frames, 5, 362);
    const int k = std::max(0, static_cast<int>(std::lround(static_cast<double>(clamped - 5) / 17.0)));
    return std::clamp(17 * k + 5, 5, 362);
}

int align_dim_32(int dim) {
    const int clamped = std::max(64, dim);
    const int aligned = ((clamped + 16) / 32) * 32;
    return std::max(64, aligned);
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
    const std::string& vram_budget_override) {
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
        const bool do_7b = (up == "seedvr2_7b") || (up != "relayvsr_x2" && tier == QualityTier::Refine7B);
        const bool do_rv = (up == "relayvsr_x2") || (up != "seedvr2_7b" && tier == QualityTier::BalancedLatentUp);
        if (do_7b && !cfg.seedvr2_7b_checkpoint.empty()) {
            args.insert(args.end(), {
                "--upscaler",
                build_upscaler_spec(cfg.seedvr2_7b_checkpoint, "x2", cfg.seedvr2_vae, "quant=int8:color-fix=lab:seed=" + std::to_string(shot.seed))
            });
        } else if (do_rv && !cfg.relayvsr_x2_checkpoint.empty()) {
            args.insert(args.end(), {
                "--upscaler",
                build_upscaler_spec(cfg.relayvsr_x2_checkpoint, "x2", cfg.relayvsr_x2_vae, "quant=int8:seed=" + std::to_string(shot.seed))
            });
        }
        if (!budget.empty() && budget != "auto") {
            args.insert(args.end(), {"--vram-budget", budget});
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

    // Video generation modes (T2VA / I2VA / FL2VA / Ref2VA)
    const int frames = align_h3_frames(shot.frames);
    const bool is_ref2va = (shot.mode == ShotMode::Ref2VA);
    const std::string& ckpt = is_ref2va ? cfg.h3_ref2va_checkpoint : cfg.h3_fl2va_checkpoint;

    int gen_w = 960;
    int gen_h = 544;
    if (tier == QualityTier::Native1080p) {
        gen_w = align_dim_32(shot.width > 1280 ? shot.width : 1920);
        gen_h = align_dim_32(shot.height > 720 ? shot.height : 1088);
    } else if (shot.height > shot.width && shot.width > 0) {
        // Portrait aspect
        gen_w = 544;
        gen_h = 960;
    }

    const int steps = (tier == QualityTier::Draft) ? 4 : 8;
    args.insert(args.end(), {"--checkpoint", ckpt});
    if (!is_ref2va) {
        const std::string lora = (steps == 4) ? cfg.h3_turbo4_lora : cfg.h3_turbo8_lora;
        args.insert(args.end(), {"--lora", lora + ":1.0"});
    }
    args.insert(args.end(), {
        "--steps", std::to_string(steps),
        "--sampler", "euler",
        "--cfg", "1.0",
        "--shift", "12/3",
        "--quant", "dit=int8",
        "--quant", "vae-video-enc=fp16",
        "--quant", "text=nvfp4"
    });
    if (shot.spark) {
        args.insert(args.end(), {"--spark", "on"});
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

    for (const auto& b : shot.refs) {
        const auto* a = find_asset_by_id(assets, b.asset_id);
        if (!a) continue;
        if (a->kind == AssetKind::RefMod && a->refmod_path.has_value()) {
            args.insert(args.end(), {"--refmod", join_lora_strength(*a->refmod_path, b.strength)});
        } else if (a->kind == AssetKind::Audio && !a->file_path.empty()) {
            args.insert(args.end(), {"--audio", a->file_path});
        } else if (!a->file_path.empty()) {
            args.insert(args.end(), {"--ref", a->file_path + ":" + b.size_mode});
        }
    }

    if (shot.generate_audio) {
        bool has_custom_audio = false;
        for (const auto& b : shot.refs) {
            if (const auto* a = find_asset_by_id(assets, b.asset_id); a && a->kind == AssetKind::Audio) {
                has_custom_audio = true;
                break;
            }
        }
        if (!has_custom_audio) {
            args.insert(args.end(), {"--audio", "generate"});
        }
    } else {
        args.insert(args.end(), {"--audio", "none"});
    }

    for (const auto& d : shot.dials) {
        if (!d.empty()) args.insert(args.end(), {"--dial", d});
    }

    const std::string pmode = (cfg.preview_mode == "off" || cfg.preview_mode == "auto" || cfg.preview_mode == "on")
        ? cfg.preview_mode : std::string("on");
    args.insert(args.end(), {
        "--size", std::to_string(gen_w) + "x" + std::to_string(gen_h),
        "--frames", std::to_string(frames),
        "--seed", std::to_string(shot.seed),
        "--prompt", shot.prompt,
        "--preview", pmode
    });
    if (pmode != "off" && std::abs(cfg.preview_scale - 1.0) > 0.01) {
        args.insert(args.end(), {"--preview-scale", format_decimal_2(std::clamp(cfg.preview_scale, 0.5, 4.0))});
    }

    if (tier == QualityTier::BalancedLatentUp && !cfg.latent_upscaler_3d.empty()) {
        // Empirical sweet spot: 0.89s latent upscale, near-native LapVar, zero deload!
        args.insert(args.end(), {"--latent-upscaler", cfg.latent_upscaler_3d});
    } else if (tier == QualityTier::Refine7B && !cfg.seedvr2_7b_checkpoint.empty()) {
        args.insert(args.end(), {
            "--upscaler",
            build_upscaler_spec(cfg.seedvr2_7b_checkpoint, "x2", cfg.seedvr2_vae, "quant=int8:color-fix=lab:seed=" + std::to_string(shot.seed))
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
    int interval,
    const std::string& color_fix,
    const std::string& vram_budget_override) {
    std::vector<std::string> args = {"-i", input_path};
    std::string spec;
    if (engine == "seedvr2_7b") {
        const std::string cf = color_fix.empty() ? "lab" : color_fix;
        spec = build_upscaler_spec(cfg.seedvr2_7b_checkpoint, "x2", cfg.seedvr2_vae, "quant=int8:color-fix=" + cf);
    } else if (engine == "relayvsr_x4") {
        spec = "relayvsr_x4_int8_convrot.safetensors:x4:quant=int8";
    } else {
        const std::string extra = (interval > 0 && interval != 15) ? ("quant=int8:interval=" + std::to_string(interval)) : "quant=int8";
        spec = build_upscaler_spec(cfg.relayvsr_x2_checkpoint, "x2", cfg.relayvsr_x2_vae, extra);
    }
    const std::string pmode = (cfg.preview_mode == "off" || cfg.preview_mode == "auto" || cfg.preview_mode == "on")
        ? cfg.preview_mode : std::string("on");
    args.insert(args.end(), {"--upscaler", spec, "--preview", pmode});
    if (pmode != "off" && std::abs(cfg.preview_scale - 1.0) > 0.01) {
        args.insert(args.end(), {"--preview-scale", format_decimal_2(std::clamp(cfg.preview_scale, 0.5, 4.0))});
    }
    const std::string budget = !vram_budget_override.empty() ? vram_budget_override : cfg.vram_budget;
    if (!budget.empty() && budget != "auto") {
        args.insert(args.end(), {"--vram-budget", budget});
    }
    args.insert(args.end(), {"-o", output_path});
    return args;
}

ServePayloadResult build_serve_payload_safe(const StudioShot& shot, bool allow_upscaler_in_serve) {
    ServePayloadResult out;
    if (allow_upscaler_in_serve) {
        out.ok = false;
        out.error = "Safety guard: pixel upscaler inside tela serve requests is forbidden to prevent base generator deload (e.g. 20s 32B TE reload penalty). Use standalone tela render or --latent-upscaler instead.";
        return out;
    }

    if (shot.mode == ShotMode::Image) {
        const int w = align_dim_32(shot.width > 0 ? shot.width : 1024);
        const int h = align_dim_32(shot.height > 0 ? shot.height : 1024);
        out.payload = {
            {"prompt", shot.prompt},
            {"size", std::to_string(w) + "x" + std::to_string(h)},
            {"steps", std::clamp(shot.steps > 0 ? shot.steps : 8, 4, 28)},
            {"seed", shot.seed},
            {"response_format", "b64_json"}
        };
        return out;
    }

    const int frames = align_h3_frames(shot.frames);
    const int w = align_dim_32(shot.width > 0 ? shot.width : 960);
    const int h = align_dim_32(shot.height > 0 ? shot.height : 544);
    nlohmann::json opts = nlohmann::json::array({"cfg=1.0", "shift=12/3"});
    if (shot.spark) opts.push_back("spark=on");
    if (shot.generate_audio) opts.push_back("audio=generate");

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
