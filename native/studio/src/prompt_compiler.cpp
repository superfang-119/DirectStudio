// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/prompt_compiler.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <utility>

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

std::string join_lora_strength(const std::string& lora_path, double strength, const std::string& suffix = {}) {
    std::string out = lora_path + ":" + std::to_string(strength);
    if (!suffix.empty()) out += ":" + suffix;
    return out;
}

std::string build_upscaler_spec(const std::string& ckpt, const std::string& scale, const std::string& vae, const std::string& extra) {
    std::string spec = ckpt + ":" + scale;
    if (!vae.empty()) spec += ":vae=" + vae;
    if (!extra.empty()) spec += ":" + extra;
    return spec;
}

} // namespace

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
        // Explicit Ideogram 4.6 dev paths (NEVER use --preset ideogram4.6 due to packaged CLI flag bug)
        const int w = align_dim_32(shot.width > 0 ? shot.width : 1024);
        const int h = align_dim_32(shot.height > 0 ? shot.height : 1024);
        const int steps = (tier == QualityTier::Draft) ? 8 : std::clamp(shot.steps > 0 ? shot.steps : 12, 6, 28);

        args.insert(args.end(), {
            "--checkpoint", cfg.ideogram_checkpoint,
            "--text-encoder", cfg.ideogram_text_encoder,
            "--vae", cfg.ideogram_vae,
            "--steps", std::to_string(steps),
            "--sampler", "euler",
            "--cfg", "1.0",
            "--quant", "dit=int8",
            "--quant", "text=int8"
        });
        if (!cfg.ideogram_skin_lora.empty() && fs::exists(directcut::utf8_to_path(cfg.ideogram_skin_lora))) {
            args.insert(args.end(), {"--lora", cfg.ideogram_skin_lora + ":0.75:fold"});
        }
        for (const auto& b : shot.refs) {
            if (const auto* a = find_asset_by_id(assets, b.asset_id)) {
                if (!a->file_path.empty()) {
                    args.insert(args.end(), {"--ref", a->file_path + ":" + b.size_mode});
                }
            }
        }
        args.insert(args.end(), {
            "--size", std::to_string(w) + "x" + std::to_string(h),
            "--frames", "1",
            "--seed", std::to_string(shot.seed),
            "--prompt", shot.prompt,
            "--preview", "off"
        });
        if (tier == QualityTier::Refine7B && !cfg.seedvr2_7b_checkpoint.empty()) {
            args.insert(args.end(), {
                "--upscaler",
                build_upscaler_spec(cfg.seedvr2_7b_checkpoint, "x2", cfg.seedvr2_vae, "quant=int8:color-fix=lab:seed=" + std::to_string(shot.seed))
            });
        } else if (tier == QualityTier::BalancedLatentUp && !cfg.relayvsr_x2_checkpoint.empty()) {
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

    args.insert(args.end(), {
        "--size", std::to_string(gen_w) + "x" + std::to_string(gen_h),
        "--frames", std::to_string(frames),
        "--seed", std::to_string(shot.seed),
        "--prompt", shot.prompt,
        "--preview", "off"
    });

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
    args.insert(args.end(), {"--upscaler", spec, "--preview", "off"});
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
