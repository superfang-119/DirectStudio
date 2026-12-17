// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

#include "directcut/room_io.hpp"
#include "directstudio/directcut_bridge.hpp"
#include "directstudio/kitty_preview.hpp"
#include "directstudio/prompt_compiler.hpp"
#include "directstudio/studio_audit.hpp"
#include "directstudio/studio_templates.hpp"
#include "directstudio/studio_mcp_engine.hpp"
#include "directstudio/studio_model.hpp"
#include "directstudio/studio_types.hpp"
#include "directstudio/tela_runtime.hpp"

namespace fs = std::filesystem;

namespace {

int run_doctor_cmd() {
    directstudio::TelaRuntime runtime;
    const auto hw = runtime.run_doctor();
    const auto plan = directstudio::plan_execution(hw);

    const nlohmann::json out = {
        {"telaExe", runtime.config().tela_exe},
        {"telaVersion", hw.tela_version},
        {"gpu", {
            {"ok", hw.ok},
            {"name", hw.gpu_name},
            {"totalVramMiB", hw.total_vram_mib},
            {"freeVramMiB", hw.free_vram_mib},
            {"smArch", hw.sm_arch}
        }},
        {"missingComponents", hw.missing_components},
        {"executionPlan", {
            {"mode", plan.mode},
            {"recommendedVramBudget", plan.recommended_vram_budget},
            {"allowConcurrentServeAndUpscale", plan.allow_concurrent_serve_and_upscale},
            {"allowPixelUpscalerInServe", plan.allow_pixel_upscaler_in_serve},
            {"rationale", plan.rationale}
        }},
        {"error", hw.error}
    };
    std::cout << out.dump(2) << std::endl;
    return hw.ok ? 0 : 1;
}

struct TestRunner {
    int passed = 0;
    int failed = 0;

    void check(const std::string& name, bool cond, const std::string& detail = {}) {
        if (cond) {
            ++passed;
            std::cout << "  [PASS] " << name << "\n";
        } else {
            ++failed;
            std::cout << "  [FAIL] " << name << (detail.empty() ? "" : (" -> " + detail)) << "\n";
        }
    }
};

bool contains_arg(const std::vector<std::string>& args, const std::string& needle) {
    return std::find(args.begin(), args.end(), needle) != args.end();
}

int run_selftest_cmd() {
    using namespace directstudio;
    TestRunner tr;

    const fs::path tmp_dir = fs::temp_directory_path() / "directstudio_selftest_中文路径";
    std::error_code ec;
    fs::remove_all(tmp_dir, ec);
    fs::create_directories(tmp_dir, ec);

    // 1. Project roundtrip & UTF-8 Chinese path serialization
    {
        StudioProject p = StudioProject::make_default("AI 自媒体测试项目");
        StudioAsset char_a;
        char_a.kind = AssetKind::Character;
        char_a.name = "林知夏角色卡";
        char_a.file_path = directcut::path_to_utf8(tmp_dir / "char_hero.png");
        p.assets.push_back(char_a);

        StudioShot s1;
        s1.code = "S01";
        s1.title = "窗边晨光";
        s1.mode = ShotMode::FL2VA;
        s1.prompt = "Natural warm sunlight on smiling woman turning softly.";
        s1.first_frame_asset_id = p.assets[0].id;
        p.shots.push_back(s1);

        const std::string dstudio_path = directcut::path_to_utf8(tmp_dir / "测试工程.dstudio");
        save_studio_file(dstudio_path, p);
        const StudioProject loaded = load_studio_file(dstudio_path);
        tr.check("project.dstudio_utf8_roundtrip",
                 loaded.name == "AI 自媒体测试项目" &&
                 loaded.assets.size() == 1 &&
                 loaded.shots.size() == 1 &&
                 loaded.assets[0].relative_path.has_value());
    }

    // 2. Model 200-step Undo/Redo + Atomic Transaction Rollback + Takes
    {
        StudioModel m(StudioProject::make_default("StateTest"));
        const std::string a1 = m.add_asset(StudioAsset{.kind = AssetKind::Character, .name = "Hero", .file_path = "a.png"});
        const std::string s1 = m.add_shot(StudioShot{.title = "Shot1", .mode = ShotMode::I2VA, .prompt = "Walks forward"});
        tr.check("model.asset_and_shot_added", m.project().assets.size() == 1 && m.project().shots.size() == 1);

        m.begin_transaction("batch");
        m.update_shot(s1, nlohmann::json{{"title", "Mutated"}, {"steps", 4}});
        m.add_shot(StudioShot{.title = "TempShot"});
        tr.check("model.tx_rollback",
                 m.rollback_transaction() &&
                 m.project().shots.size() == 1 &&
                 m.project().shots[0].title == "Shot1");

        const std::string t1 = m.add_take(s1, ShotTake{.tier = QualityTier::Draft, .output_path = "draft.mp4"});
        const std::string t2 = m.add_take(s1, ShotTake{.tier = QualityTier::BalancedLatentUp, .output_path = "refine.mp4"});
        tr.check("model.multi_take_switch",
                 m.project().shots[0].active_take_id == t2 &&
                 m.set_active_take(s1, t1) &&
                 m.project().shots[0].active_take_id == t1);

        tr.check("model.undo_redo_cycle",
                 m.undo() &&
                 m.project().shots[0].active_take_id == t2 &&
                 m.redo() &&
                 m.project().shots[0].active_take_id == t1);

        tr.check("model.delete_asset_cascades_refs", m.delete_asset(a1) && m.project().assets.empty());
    }

    // 3. Prompt Compiler: H3 17k+5 frame grid, 32px alignment, negative lint
    {
        tr.check("compiler.h3_frame_grid",
                 align_h3_frames(49) == 56 &&
                 align_h3_frames(56) == 56 &&
                 align_h3_frames(90) == 90 &&
                 align_h3_frames(500) == 362);

        tr.check("compiler.dim_32px_alignment",
                 align_dim_32(480) == 480 &&
                 align_dim_32(272) == 288 &&
                 align_dim_32(1080) == 1088 &&
                 align_dim_32(544) == 544);

        const auto bad = lint_h3_prompt("A quiet room with no music and no crying.", ShotMode::I2VA, 1.0);
        const auto good = lint_h3_prompt("A quiet sunlit room with gentle breeze rustling curtains.", ShotMode::I2VA, 1.0);
        tr.check("compiler.cfg1_negative_lint", !bad.ok && bad.issues.size() >= 2 && good.ok);
    }

    // 4. Ideogram / H3 / LatentUpscaler / SeedVR2 / Serve Deload Guard
    {
        TelaConfig cfg;
        StudioAsset kf{.id = "kf1", .kind = AssetKind::Scene, .name = "kf", .file_path = "kf.png"};
        StudioShot ideo_shot;
        ideo_shot.mode = ShotMode::Image;
        ideo_shot.width = 1024;
        ideo_shot.height = 1024;
        ideo_shot.prompt = "Sunlit portrait";
        const auto ideo_args = build_tela_render_args(ideo_shot, QualityTier::Draft, cfg, "out.png", {kf});
        tr.check("compiler.ideogram_no_preset_bug",
                 !contains_arg(ideo_args, "--preset") &&
                 contains_arg(ideo_args, "--checkpoint") &&
                 contains_arg(ideo_args, cfg.ideogram_checkpoint));

        const auto p_2k_169 = resolve_image_preset_dims("2k", "16:9");
        const auto p_1k_916 = resolve_image_preset_dims("1k", "9:16");
        const auto p_15k_34 = resolve_image_preset_dims("1.5k", "3:4");

        StudioShot h3_img_shot;
        h3_img_shot.mode = ShotMode::Image;
        h3_img_shot.image_model = "h3_image";
        h3_img_shot.width = p_2k_169.first;
        h3_img_shot.height = p_2k_169.second;
        h3_img_shot.prompt = "Sunlit cafe";
        const auto h3_img_args = build_tela_render_args(h3_img_shot, QualityTier::Draft, cfg, "h3_img.png", {kf});

        StudioShot omni_shot;
        omni_shot.mode = ShotMode::Image;
        omni_shot.image_model = "fasth3_omniref_still";
        omni_shot.prompt = "Match face in warm sunlight";
        omni_shot.refs = {ShotRefBinding{.asset_id = "kf1", .role = "ref", .size_mode = "match"}};
        const auto omni_args = build_tela_render_args(omni_shot, QualityTier::Draft, cfg, "omni.png", {kf});

        StudioShot custom_shot;
        custom_shot.mode = ShotMode::Image;
        custom_shot.image_model = "custom";
        custom_shot.custom_checkpoint = "my_custom_ideogram_ckpt.safetensors";
        custom_shot.upscale_after = "relayvsr_x2";
        custom_shot.prompt = "Custom test";
        const auto custom_args = build_tela_render_args(custom_shot, QualityTier::Draft, cfg, "custom.png", {});

        tr.check("compiler.image_multi_model_and_resolution_routing",
                 p_2k_169.first == 2048 && p_2k_169.second == 1152 &&
                 p_1k_916.first == 768 && p_1k_916.second == 1344 &&
                 p_15k_34.first == 1152 && p_15k_34.second == 1536 &&
                 contains_arg(h3_img_args, cfg.h3_image_checkpoint) &&
                 contains_arg(h3_img_args, "--image-vae") &&
                 contains_arg(h3_img_args, "2048x1152") &&
                 contains_arg(omni_args, cfg.h3_omniref_checkpoint) &&
                 contains_arg(omni_args, "--ref") &&
                 contains_arg(custom_args, "my_custom_ideogram_ckpt.safetensors") &&
                 contains_arg(custom_args, "--upscaler"));

        const auto ideo_bundle = resolve_image_model_bundle("ideogram_4_6", cfg);
        const auto h3_bundle = resolve_image_model_bundle("h3_image", cfg);
        tr.check("compiler.hf_official_variants_auto_quant",
                 infer_dit_quant_from_filename("minimax_h3_image_pruned_bf16.safetensors") == "bf16" &&
                 infer_dit_quant_from_filename("minimax_h3_image_pruned_w4a8.safetensors") == "w4a8" &&
                 infer_dit_quant_from_filename("minimax_h3_image_pruned_nvfp4.safetensors") == "nvfp4" &&
                 infer_dit_quant_from_filename("ideogram_4.6_int8_convrot.safetensors") == "int8" &&
                 ideo_bundle.available() && h3_bundle.available() &&
                 ideo_bundle.missing_files.empty() && h3_bundle.missing_files.empty());

        StudioShot edit_ideo;
        edit_ideo.mode = ShotMode::Image;
        edit_ideo.image_model = "ideogram_4_6";
        edit_ideo.image_task = "edit";
        edit_ideo.source_image_path = "src_portrait.png";
        edit_ideo.snapback = true;
        edit_ideo.prompt = "Add sunglasses";
        const auto edit_ideo_args = build_tela_render_args(edit_ideo, QualityTier::Draft, cfg, "e1.png", {});

        StudioShot inpaint_ideo = edit_ideo;
        inpaint_ideo.image_task = "inpaint";
        const auto inpaint_ideo_args = build_tela_render_args(inpaint_ideo, QualityTier::Draft, cfg, "e2.png", {});

        StudioShot edit_h3;
        edit_h3.mode = ShotMode::Image;
        edit_h3.image_model = "h3_image";
        edit_h3.image_task = "edit";
        edit_h3.source_image_path = "src_portrait.png";
        edit_h3.prompt = "Change jacket";
        const auto edit_h3_args = build_tela_render_args(edit_h3, QualityTier::Draft, cfg, "e3.png", {});

        StudioShot inpaint_h3 = edit_h3;
        inpaint_h3.image_task = "inpaint";
        inpaint_h3.mask_image_path = "mask.png";
        inpaint_h3.denoise = 0.85;
        const auto inpaint_h3_args = build_tela_render_args(inpaint_h3, QualityTier::Draft, cfg, "e4.png", {});

        tr.check("compiler.image_edit_and_inpaint_routing",
                 contains_arg(edit_ideo_args, "src_portrait.png:match") &&
                 contains_arg(edit_ideo_args, "--snapback") &&
                 !contains_arg(edit_ideo_args, "--canvas") &&
                 contains_arg(inpaint_ideo_args, "src_portrait.png:match") &&
                 !contains_arg(inpaint_ideo_args, "--canvas") &&
                 contains_arg(edit_h3_args, "src_portrait.png:match") &&
                 contains_arg(inpaint_h3_args, "--canvas") &&
                 contains_arg(inpaint_h3_args, "--mask") &&
                 contains_arg(inpaint_h3_args, "mask.png:feather=8") &&
                 contains_arg(inpaint_h3_args, "--denoise"));

        std::vector<uint8_t> dummy_png = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
        for (int i = 0; i < 4200; ++i) dummy_png.push_back(static_cast<uint8_t>((i * 37) & 0xFF));
        const auto kenc = encode_png_to_kitty_graphics(dummy_png, {.cols = 60, .rows = 24});
        KittyStreamParser kparser("kitty");
        const size_t half = kenc.sequence.size() / 2;
        kparser.feed(std::string_view(kenc.sequence).substr(0, half));
        kparser.feed(std::string_view(kenc.sequence).substr(half));
        const auto ksnap = kparser.snapshot();
        const std::string decoded_prefix = "data:image/png;base64,";
        std::vector<uint8_t> kdecoded;
        if (ksnap.frame_data_url.rfind(decoded_prefix, 0) == 0) {
            kdecoded = base64_decode(std::string_view(ksnap.frame_data_url).substr(decoded_prefix.size()));
        }
        TelaConfig kcfg;
        kcfg.preview_mode = "on";
        kcfg.preview_scale = 1.5;
        const auto kargs = build_tela_render_args(ideo_shot, QualityTier::Draft, kcfg, "k.png", {});
        tr.check("kitty.encode_decode_roundtrip_and_cli_flags",
                 kenc.ok && kenc.chunk_count >= 2 &&
                 kenc.sequence.find("\x1b_Ga=T,f=100,q=2,c=60,r=24,m=1;") != std::string::npos &&
                 kenc.sequence.find("\x1b_Gm=0;") != std::string::npos &&
                 ksnap.kitty_frame_count == 1 &&
                 kdecoded == dummy_png &&
                 contains_arg(kargs, "--preview") &&
                 contains_arg(kargs, "on") &&
                 contains_arg(kargs, "--preview-scale") &&
                 contains_arg(kargs, "1.50"));

        StudioShot vid_shot;
        vid_shot.mode = ShotMode::FL2VA;
        vid_shot.frames = 49;
        vid_shot.prompt = "Warm breeze portrait";
        vid_shot.first_frame_asset_id = "kf1";
        const auto lat_args = build_tela_render_args(vid_shot, QualityTier::BalancedLatentUp, cfg, "vid.mp4", {kf});
        const auto sv7_args = build_tela_render_args(vid_shot, QualityTier::Refine7B, cfg, "vid_7b.mp4", {kf}, "6gb");
        tr.check("compiler.latent_upscaler_and_7b_lab",
                 contains_arg(lat_args, "--latent-upscaler") &&
                 !contains_arg(lat_args, "--upscaler") &&
                 contains_arg(sv7_args, "--upscaler") &&
                 contains_arg(sv7_args, "--vram-budget") &&
                 contains_arg(sv7_args, "6gb"));

        const auto unsafe_srv = build_serve_payload_safe(vid_shot, true);
        const auto safe_srv = build_serve_payload_safe(vid_shot, false);
        tr.check("compiler.serve_deload_guard", !unsafe_srv.ok && safe_srv.ok && !safe_srv.payload.contains("upscaler"));

        const auto b_rx2 = resolve_upscaler_bundle("relayvsr_x2", cfg);
        const auto b_rx4 = resolve_upscaler_bundle("relayvsr_x4", cfg);
        const auto b_s3b = resolve_upscaler_bundle("seedvr2_3b", cfg);
        const auto b_s7b = resolve_upscaler_bundle("seedvr2_7b", cfg);
        const auto b_sharp = resolve_upscaler_bundle("seedvr2_7b_sharp", cfg);

        UpscaleOptions rx4_opts;
        const auto rx4_args = build_tela_upscale_args("in.mp4", "relayvsr_x4", cfg, "out_4k.mp4", rx4_opts);

        UpscaleOptions rx2_opts;
        rx2_opts.interval = 49;
        const auto rx2_args = build_tela_upscale_args("in.mp4", "relayvsr_x2", cfg, "out_2k.mp4", rx2_opts);

        UpscaleOptions sv_opts;
        sv_opts.scale = 3.0;
        sv_opts.quant = "bf16";
        sv_opts.color_fix = "wavelet";
        sv_opts.batch = 9;
        sv_opts.tile = 512;
        sv_opts.vram_budget_override = "3gb";
        const auto sv_args = build_tela_upscale_args("in.mp4", "seedvr2_7b", cfg, "out_sv.mp4", sv_opts);

        auto find_upscaler_spec = [](const std::vector<std::string>& a) -> std::string {
            for (size_t i = 0; i + 1 < a.size(); ++i) {
                if (a[i] == "--upscaler") return a[i + 1];
            }
            return {};
        };
        const std::string rx4_spec = find_upscaler_spec(rx4_args);
        const std::string rx2_spec = find_upscaler_spec(rx2_args);
        const std::string sv_spec = find_upscaler_spec(sv_args);
        tr.check("upscaler.relayvsr_and_seedvr2_bundle_and_args",
                 b_rx2.available() && b_rx4.available() && b_s3b.available() && b_s7b.available() &&
                 !b_sharp.available() &&
                 rx4_spec.find(":x4:") != std::string::npos &&
                 rx4_spec.find("relayvsr_flash_vae_x4_fp32.safetensors") != std::string::npos &&
                 rx2_spec.find(":interval=49") != std::string::npos &&
                 sv_spec.find(":x3:") != std::string::npos &&
                 sv_spec.find(":quant=bf16") != std::string::npos &&
                 sv_spec.find(":color-fix=wavelet") != std::string::npos &&
                 sv_spec.find(":batch=9") != std::string::npos &&
                 sv_spec.find(":tile=512") != std::string::npos &&
                 contains_arg(sv_args, "--vram-budget") &&
                 contains_arg(sv_args, "3gb"));

        // 4 Video Modes: T2VA, I2VA/FL2VA, Ref2VA (--ref-cache dna), Motion2VA (OmniRef + ControlNet)
        StudioAsset motion_vid{.id = "mv1", .kind = AssetKind::Scene, .name = "DanceMotion", .file_path = "dance_ref.mp4"};
        StudioAsset char_ref{.id = "cr1", .kind = AssetKind::Character, .name = "HeroChar", .file_path = "hero.png"};
        StudioShot t2v_shot{.code = "S1", .mode = ShotMode::T2VA, .prompt = "Golden hour mountain wind", .width = 736, .height = 736, .frames = 56};
        const auto t2v_args = build_tela_render_args(t2v_shot, QualityTier::Draft, cfg, "t2v.mp4", {});

        StudioShot ref_shot{.code = "S2", .mode = ShotMode::Ref2VA, .prompt = "<Picture 1> smiling in garden", .frames = 56};
        ref_shot.ref_cache_dna = true;
        ref_shot.refs = {ShotRefBinding{.asset_id = "cr1", .role = "ref", .size_mode = "match"}};
        const auto ref_args = build_tela_render_args(ref_shot, QualityTier::Draft, cfg, "ref2v.mp4", {char_ref});

        StudioShot mot_omni{.code = "S3", .mode = ShotMode::Motion2VA, .prompt = "<Picture 1> performing motion from <Video 1>", .frames = 56};
        mot_omni.motion_video_asset_id = "mv1";
        mot_omni.motion_engine = "omniref_motion";
        mot_omni.motion_audio_mode = "forced";
        mot_omni.refs = {ShotRefBinding{.asset_id = "cr1", .role = "ref", .size_mode = "match"}};
        const auto mot_omni_args = build_tela_render_args(mot_omni, QualityTier::Draft, cfg, "m_omni.mp4", {char_ref, motion_vid});

        StudioShot mot_cn = mot_omni;
        mot_cn.motion_engine = "controlnet_canny";
        mot_cn.motion_video_path = "canny_edges.mp4";
        mot_cn.motion_strength = 0.90;
        mot_cn.motion_end_pct = 0.65;
        const auto mot_cn_args = build_tela_render_args(mot_cn, QualityTier::Draft, cfg, "m_cn.mp4", {char_ref});
        const std::string cn_path = resolve_controlnet_union_path(cfg);

        tr.check("compiler.four_video_modes_and_motion2va",
                 contains_arg(t2v_args, "736x736") &&
                 !contains_arg(t2v_args, "--first-frame") &&
                 contains_arg(ref_args, cfg.h3_ref2va_checkpoint) &&
                 contains_arg(ref_args, "--ref-cache") &&
                 contains_arg(ref_args, "dna") &&
                 contains_arg(ref_args, "8") &&
                 contains_arg(mot_omni_args, "dance_ref.mp4:0.25mp") &&
                 contains_arg(mot_omni_args, "forced") &&
                 !cn_path.empty() &&
                 contains_arg(mot_cn_args, "--controlnet") &&
                 contains_arg(mot_cn_args, "canny_edges.mp4"));

        const int f2 = frames_from_duration_sec(2.0, 24.0);
        const int f3 = frames_from_duration_sec(3.0, 24.0);
        const int f5 = frames_from_duration_sec(5.0, 24.0);
        const int f8 = frames_from_duration_sec(8.0, 24.0);
        const int f10 = frames_from_duration_sec(10.0, 24.0);
        const int f15 = frames_from_duration_sec(15.0, 24.0);
        const auto d_43_768 = resolve_video_preset_dims("768p", "4:3");
        const auto d_219_544 = resolve_video_preset_dims("544p", "21:9");
        const auto d_916_1080 = resolve_video_preset_dims("1080p", "9:16");
        bool all_32_aligned = true;
        for (const auto* rtier : {"480p", "544p", "768p", "1080p"}) {
            for (const auto* rratio : {"16:9", "9:16", "1:1", "4:3", "3:4", "21:9"}) {
                const auto dd = resolve_video_preset_dims(rtier, rratio);
                if (dd.first % 32 != 0 || dd.second % 32 != 0) all_32_aligned = false;
            }
        }
        StudioShot s768{.code = "V1", .mode = ShotMode::T2VA, .prompt = "Golden hour courtyard", .width = d_43_768.first, .height = d_43_768.second, .frames = f5};
        s768.video_resolution = "768p";
        s768.video_aspect_ratio = "4:3";
        const auto args_768_draft = build_tela_render_args(s768, QualityTier::Draft, cfg, "v768.mp4", {});
        const auto dims_1080_latent = compute_video_render_dims(
            StudioShot{.width = 1920, .height = 1088, .video_resolution = "1080p", .video_aspect_ratio = "16:9"},
            QualityTier::BalancedLatentUp);
        tr.check("compiler.video_duration_resolution_and_aspect_ratio",
                 f2 == 56 && f3 == 73 && f5 == 124 && f8 == 192 && f10 == 243 && f15 == 362 &&
                 d_43_768.first == 1152 && d_43_768.second == 864 &&
                 d_219_544.first == 1120 && d_219_544.second == 480 &&
                 d_916_1080.first == 1088 && d_916_1080.second == 1920 &&
                 all_32_aligned &&
                 contains_arg(args_768_draft, "1152x864") &&
                 contains_arg(args_768_draft, "124") &&
                 dims_1080_latent.first == 960 && dims_1080_latent.second == 544);
    }

    // 5. Execution Planner: 96GB split vs 8GB low-VRAM streaming
    {
        TelaHardwareInfo hw96{.ok = true, .gpu_name = "RTX PRO 6000", .total_vram_mib = 97859, .free_vram_mib = 95000};
        TelaHardwareInfo hw8{.ok = true, .gpu_name = "RTX 4060", .total_vram_mib = 8192, .free_vram_mib = 7200};
        const auto p96 = plan_execution(hw96);
        const auto p8 = plan_execution(hw8);
        tr.check("planner.96gb_vs_8gb",
                 p96.mode == "high_vram_split_workers" &&
                 p96.allow_concurrent_serve_and_upscale &&
                 !p96.allow_pixel_upscaler_in_serve &&
                 p8.mode == "low_vram_serial_budget" &&
                 p8.recommended_vram_budget == "6gb");
    }

    // 6. DirectCut .room export & bidirectional verification
    {
        StudioProject p = StudioProject::make_default("RoomExportProject");
        StudioShot s1{.code = "S01", .title = "Hook", .mode = ShotMode::FL2VA, .frames = 56, .fps = 24.0};
        s1.takes.push_back(ShotTake{
            .id = "t1", .tier = QualityTier::BalancedLatentUp,
            .output_path = directcut::path_to_utf8(tmp_dir / "s01.mp4"),
            .width = 1920, .height = 1088, .frames = 56, .duration_sec = 2.3333, .has_audio = true
        });
        StudioShot s2{.code = "S02", .title = "StillCard", .mode = ShotMode::Image};
        s2.takes.push_back(ShotTake{
            .id = "t2", .tier = QualityTier::Draft,
            .output_path = directcut::path_to_utf8(tmp_dir / "s02.png"),
            .width = 1024, .height = 1024, .duration_sec = 3.0, .has_audio = false
        });
        p.shots = {s1, s2};

        const std::string room_path = directcut::path_to_utf8(tmp_dir / "exported.room");
        const auto exp = DirectCutBridge::export_to_room(p, room_path);
        std::string err;
        const bool verified = exp.ok && DirectCutBridge::verify_room_roundtrip(room_path, 2, &err);
        tr.check("bridge.directcut_room_roundtrip",
                 verified && exp.exported_shots == 2 && exp.exported_video_clips == 2 &&
                 exp.exported_audio_clips == 1 && exp.exported_markers == 2,
                 err);
    }

    // 7. Perf log parser + live Tela doctor probe
    {
        const std::string sample_log =
            "upscaler deloaded base generator (free_vram): upscaler_deload_base_mib=23286\n"
            "[tela:perf] cuda_graph=ON load=0.01s enc=0.51s dit=3.40s vae=1.15s total=5.24s peak_vram=25.23GiB";
        const auto perf = parse_tela_perf(sample_log);
        tr.check("runtime.perf_parser",
                 perf.deload_detected && perf.dit_s == "3.40s" && perf.peak_vram == "25.23GiB");

        TelaRuntime rt;
        const auto hw = rt.run_doctor();
        tr.check("runtime.live_tela_doctor",
                 hw.ok && hw.total_vram_mib > 0 && !hw.gpu_name.empty(),
                 hw.error);
    }

    // 8. MCP Engine 44-tool catalog, JSON-RPC handshake, atomic rollback & DNS rebinding guard
    {
        const auto schemas = StudioMcpEngine::all_tool_schemas();
        std::set<std::string> names;
        for (const auto& t : schemas) names.insert(t.value("name", ""));
        tr.check("mcp.schema_44_tools_unique",
                 schemas.is_array() && schemas.size() == 44 && names.size() == 44,
                 "got size=" + std::to_string(schemas.size()) + " unique=" + std::to_string(names.size()));

        StudioMcpEngine engine(directcut::path_to_utf8(tmp_dir / "mcp_ws"));
        const auto init_res = engine.handle_jsonrpc({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "initialize"}});
        const auto list_res = engine.handle_jsonrpc({{"jsonrpc", "2.0"}, {"id", 2}, {"method", "tools/list"}});
        tr.check("mcp.jsonrpc_initialize_and_list",
                 init_res.response["result"]["serverInfo"]["name"] == "directstudio" &&
                 list_res.response["result"]["tools"].size() == 44);

        engine.call_tool("new_studio_project", {{"name", "AtomicTest"}});
        engine.call_tool("add_shot", {{"title", "InitialShot"}});
        const auto bad_batch = engine.call_tool("batch_studio_ops", {
            {"ops", nlohmann::json::array({
                {{"tool", "add_shot"}, {"arguments", {{"title", "ShouldRollBack"}}}},
                {{"tool", "non_existent_tool"}, {"arguments", nlohmann::json::object()}}
            })}
        });
        const auto shots_after = engine.snapshot_project().shots;
        tr.check("mcp.batch_atomic_rollback",
                 bad_batch.value("isError", false) == true &&
                 shots_after.size() == 1 &&
                 shots_after[0].title == "InitialShot");

        StudioMcpHttpServer srv(engine);
        const bool started = srv.start(0);
        bool guard_ok = false;
        if (started) {
            const std::string base = "http://127.0.0.1:" + std::to_string(srv.port());
            const auto h_ok = http_get(base + "/health", {}, 2000);
            const auto h_evil = http_get(base + "/health", {{"Host", "evil.example.com"}}, 2000);
            const auto o_evil = http_get(base + "/health", {{"Origin", "https://evil.example.com"}}, 2000);
            guard_ok = h_ok.ok() && (h_evil.status_code == 403) && (o_evil.status_code == 403) &&
                       !StudioMcpHttpServer::is_loopback_host("evil.com") &&
                       StudioMcpHttpServer::is_loopback_host("127.0.0.1:47921");
            srv.stop();
        }
        tr.check("mcp.http_dns_rebinding_403", started && guard_ok);
    }

    // 9. SHA-256 input fingerprint reuse, cascade invalidation, 5-dim pre-flight audit & continuity compiler
    {
        const std::string fp_file = directcut::path_to_utf8(tmp_dir / "hero_ref.png");
        const std::string take_file = directcut::path_to_utf8(tmp_dir / "shot1_draft.mp4");
        {
            std::ofstream f1(directcut::utf8_to_path(fp_file), std::ios::binary);
            f1 << "PNG_PIXEL_DATA_V1";
            std::ofstream f2(directcut::utf8_to_path(take_file), std::ios::binary);
            f2 << "MP4_MOCK_STREAM_BYTES";
        }
        StudioAsset hero;
        hero.id = "asset_hero";
        hero.kind = AssetKind::Character;
        hero.name = "Hero";
        hero.file_path = fp_file;

        StudioShot s1;
        s1.id = "sh1";
        s1.code = "S01";
        s1.mode = ShotMode::I2VA;
        s1.first_frame_asset_id = hero.id;
        s1.scene_tag = "SC01";
        s1.prompt = "Sunlit courtyard portrait, gentle turn.";
        s1.cut_to_next = {"action", "Turns head toward wooden gate", "Close-up entering gate", "charcoal coat collar"};

        StudioShot s2;
        s2.id = "sh2";
        s2.code = "S02";
        s2.mode = ShotMode::T2VA;
        s2.scene_tag = "SC01";
        s2.prompt = "Stepping across courtyard threshold.";

        const std::vector<StudioAsset> assets = {hero};
        const std::string fp1_a = compute_shot_input_fingerprint(s1, QualityTier::Draft, assets, nullptr, &s2);
        const std::string fp2_a = compute_shot_input_fingerprint(s2, QualityTier::Draft, assets, &s1, nullptr);

        ShotTake tk1;
        tk1.id = "tk_s1";
        tk1.tier = QualityTier::Draft;
        tk1.output_path = take_file;
        tk1.input_fingerprint = fp1_a;
        s1.takes.push_back(tk1);
        s1.active_take_id = tk1.id;

        const bool hit_initial = (find_reusable_take(s1, QualityTier::Draft, fp1_a) != nullptr);
        {
            std::ofstream f1(directcut::utf8_to_path(fp_file), std::ios::binary);
            f1 << "PNG_PIXEL_DATA_V2_MODIFIED";
        }
        const std::string fp1_b = compute_shot_input_fingerprint(s1, QualityTier::Draft, assets, nullptr, &s2);
        const bool miss_after_file_edit = (find_reusable_take(s1, QualityTier::Draft, fp1_b) == nullptr);

        s1.cut_to_next.next_frame = "Wide doorway opening as wind blows leaves";
        const std::string fp2_b = compute_shot_input_fingerprint(s2, QualityTier::Draft, assets, &s1, nullptr);
        const bool cascade_hit = (fp2_a != fp2_b);

        tr.check("audit.sha256_and_input_fingerprint_reuse",
                 sha256_hex("abc").rfind("ba7816bf", 0) == 0 &&
                 hit_initial && fp1_a != fp1_b && miss_after_file_edit && cascade_hit);

        // Continuity prompt compilation + 5-dimension Pre-Flight Audit
        const std::string compiled_s1 = compile_shot_prompt_with_continuity(s1, nullptr, &s2);
        const std::string compiled_s2 = compile_shot_prompt_with_continuity(s2, &s1, nullptr);
        const bool continuity_ok =
            compiled_s1.find("Before the cut: Turns head toward wooden gate.") != std::string::npos &&
            compiled_s2.find("Opening composition: Wide doorway opening") != std::string::npos &&
            compiled_s2.find("Continue the movement smoothly") != std::string::npos;

        StudioProject ap = StudioProject::make_default("AuditProj");
        ap.assets = {hero};
        StudioShot bad_flf;
        bad_flf.id = "bad1";
        bad_flf.code = "S01";
        bad_flf.mode = ShotMode::FL2VA;
        bad_flf.video_aspect_ratio = "9:16";
        bad_flf.prompt = "Sunlit alley walk with no music.";
        bad_flf.first_frame_asset_id = hero.id; // missing last_frame
        StudioShot other_ratio;
        other_ratio.id = "ok2";
        other_ratio.code = "S02";
        other_ratio.mode = ShotMode::T2VA;
        other_ratio.video_aspect_ratio = "16:9";
        other_ratio.prompt = "Bright sunny street scene.";
        ap.shots = {bad_flf, other_ratio};

        const ProjectAuditReport rep = audit_studio_project(ap, QualityTier::Draft);
        bool saw_missing_flf = false;
        bool saw_mixed_ratio = false;
        for (const auto& iss : rep.shots[0].issues) {
            if (iss.code == "video_flf_missing_frames") saw_missing_flf = true;
        }
        for (const auto& iss : rep.project_issues) {
            if (iss.code == "aspect_ratio_mixed") saw_mixed_ratio = true;
        }
        tr.check("audit.preflight_5dim_and_continuity_compiler",
                 continuity_ok && !rep.ok && rep.blocked_shots == 1 && saw_missing_flf && saw_mixed_ratio);
    }

    // 10. MCP Resources (7 entries) & Built-in 6 Templates + Portable .dstudio.zip roundtrip
    {
        StudioMcpEngine engine(directcut::path_to_utf8(tmp_dir / "mcp_res_ws"));
        const auto init_r = engine.handle_jsonrpc({{"jsonrpc", "2.0"}, {"id", 10}, {"method", "initialize"}});
        const auto rlist = engine.handle_jsonrpc({{"jsonrpc", "2.0"}, {"id", 11}, {"method", "resources/list"}});
        const auto rread1 = engine.handle_jsonrpc({{"jsonrpc", "2.0"}, {"id", 12}, {"method", "resources/read"}, {"params", {{"uri", "directstudio://skills/director"}}}});
        const auto rread2 = engine.handle_jsonrpc({{"jsonrpc", "2.0"}, {"id", 13}, {"method", "resources/read"}, {"params", {{"uri", "directstudio://project/current/state"}}}});
        const auto rread3 = engine.handle_jsonrpc({{"jsonrpc", "2.0"}, {"id", 14}, {"method", "resources/read"}, {"params", {{"uri", "directstudio://skills/drama-byoa"}}}});
        const auto rread4 = engine.handle_jsonrpc({{"jsonrpc", "2.0"}, {"id", 15}, {"method", "resources/read"}, {"params", {{"uri", "directstudio://project/current/canvas"}}}});

        const bool has_res_cap = init_r.response["result"]["capabilities"].contains("resources");
        const auto& resources = rlist.response["result"]["resources"];
        const std::string dir_txt = rread1.response["result"]["contents"][0].value("text", "");
        const std::string state_txt = rread2.response["result"]["contents"][0].value("text", "");
        const std::string byoa_txt = rread3.response["result"]["contents"][0].value("text", "");
        const std::string canvas_txt = rread4.response["result"]["contents"][0].value("text", "");
        tr.check("mcp.resources_list_and_read_7_entries",
                 has_res_cap && resources.size() == 7 &&
                 dir_txt.find("CFG=1.0") != std::string::npos &&
                 state_txt.find("\"audit\"") != std::string::npos &&
                 byoa_txt.find("build_drama_workflow") != std::string::npos &&
                 canvas_txt.find("\"canvas\"") != std::string::npos);

        const auto tpls = list_studio_templates();
        bool all_tpl_ok = (tpls.size() == 6);
        for (const auto& info : tpls) {
            auto inst = instantiate_studio_template(info.id);
            if (!inst.has_value() || inst->shots.empty()) all_tpl_ok = false;
        }
        StudioProject zip_proj = *instantiate_studio_template("tpl_short_drama_9x16", "ZipBundleTest");
        const std::string z_asset_file = directcut::path_to_utf8(tmp_dir / "zip_src_card.png");
        {
            std::ofstream zf(directcut::utf8_to_path(z_asset_file), std::ios::binary);
            zf << "PNG_ZIP_ASSET_BYTES_12345";
        }
        StudioAsset za;
        za.id = "zip_card_1";
        za.kind = AssetKind::Character;
        za.name = "ZipCard";
        za.file_path = z_asset_file;
        zip_proj.assets.push_back(za);

        const std::string zip_path = directcut::path_to_utf8(tmp_dir / "portable_bundle.dstudio.zip");
        const std::string extract_dir = directcut::path_to_utf8(tmp_dir / "portable_extracted");
        std::string z_err;
        const bool exp_ok = export_portable_studio_zip(zip_proj, zip_path, false, z_err);
        StudioProject imported;
        std::string imported_dstudio;
        std::string imp_err;
        const bool imp_ok = exp_ok && import_portable_studio_zip(zip_path, extract_dir, imported, imported_dstudio, imp_err);
        tr.check("templates.builtin_6_and_portable_zip_roundtrip",
                 all_tpl_ok && exp_ok && imp_ok &&
                 imported.shots.size() == 3 && imported.assets.size() == 1 &&
                 fs::exists(directcut::utf8_to_path(imported.assets[0].file_path)),
                 z_err + " " + imp_err);
    }

    // 11. Performance caches & Tela acceleration compiler flags
    {
        const std::string cpath = directcut::path_to_utf8(tmp_dir / "cache_test.bin");
        {
            std::ofstream cf(directcut::utf8_to_path(cpath), std::ios::binary);
            cf << "INITIAL_PAYLOAD_AAA";
        }
        const std::string h1 = sha256_file_hex(cpath);
        const std::string h2 = sha256_file_hex(cpath);
        {
            std::ofstream cf(directcut::utf8_to_path(cpath), std::ios::binary);
            cf << "MODIFIED_PAYLOAD_BBBBBBB";
        }
        const std::string h3 = sha256_file_hex(cpath);
        TelaRuntime cache_rt;
        const auto d1 = cache_rt.run_doctor(false);
        const auto t_doc0 = std::chrono::steady_clock::now();
        const auto d2 = cache_rt.run_doctor(false);
        const double doc_cached_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_doc0).count();
        tr.check("perf.sha256_and_doctor_cache_hit_and_invalidation",
                 !h1.empty() && h1 == h2 && h3 != h1 && d1.ok && d2.ok && doc_cached_ms < 50.0,
                 "doc_cached_ms=" + std::to_string(doc_cached_ms));

        TelaConfig pcfg;
        StudioShot pshot;
        pshot.mode = ShotMode::T2VA;
        pshot.spark = true;
        pshot.prompt = "Bright sunlit coastal highway";
        const auto auto_args = build_tela_render_args(pshot, QualityTier::Draft, pcfg, "fast.mp4", {});
        const auto low_args = build_tela_render_args(pshot, QualityTier::Draft, pcfg, "low.mp4", {}, "6gb");
        StudioShot img_shot;
        img_shot.mode = ShotMode::Image;
        img_shot.image_model = "ideogram_4_6";
        img_shot.prompt = "Sunlit portrait";
        const auto img_args = build_tela_render_args(img_shot, QualityTier::Draft, pcfg, "fast.png", {});
        const auto img_srv = build_serve_payload_safe(img_shot, false);
        tr.check("perf.cuda_graph_and_serve_payload_deload_guard",
                 contains_arg(auto_args, "--cuda-graph") &&
                 contains_arg(auto_args, "--spark-reblock-reuse") &&
                 contains_arg(auto_args, "--preload-codecs") &&
                 !contains_arg(low_args, "--preload-codecs") &&
                 contains_arg(img_args, "--cuda-graph") &&
                 img_srv.ok && !img_srv.payload.contains("upscaler"));
    }

    // 12. Native BYOA Infinite Canvas DAG, Drama Workflow, Voiceover, Lip-Sync DryRun & Subtitled Rough Cut
    {
        const auto ws_byoa = tmp_dir / "byoa_ws";
        StudioMcpEngine byoa_eng(directcut::path_to_utf8(ws_byoa));
        auto parse_ok_text = [](const nlohmann::json& res) {
            return nlohmann::json::parse(res.at("content").at(0).at("text").get<std::string>());
        };

        const auto wf = byoa_eng.call_tool("build_drama_workflow", {
            {"projectName", "BYOA_Drama_Test"},
            {"aspectRatio", "9:16"},
            {"resolution", "544p"},
            {"resetProject", true},
            {"characters", nlohmann::json::array({
                {{"name", "Heroine"}, {"prompt", "Bright natural daylight portrait of young detective, crisp face."}}
            })},
            {"shots", nlohmann::json::array({
                {{"code", "S01"}, {"title", "Opening"}, {"mode", "ref2va"}, {"durationSec", 2.0}, {"speaker", "Heroine"}, {"dialogue", "雨停之前，证据必须找到。"}, {"prompt", "Heroine walks out onto bright rooftop balcony in wind."}, {"refNames", nlohmann::json::array({"Heroine"})}},
                {{"code", "S02"}, {"title", "Reveal"}, {"mode", "t2va"}, {"durationSec", 2.0}, {"speaker", "Heroine"}, {"dialogue", "原来线索一直在这里。"}, {"prompt", "Close-up of silver key glinting in morning sunlight."}}
            })},
            {"autoGenerateSubtitles", true}
        });
        const auto wf_j = parse_ok_text(wf);
        const std::string s1_id = wf_j["createdShotIds"][0].get<std::string>();

        const auto g1 = parse_ok_text(byoa_eng.call_tool("get_canvas_graph", {{"autoSync", true}}));
        const int64_t rev1 = g1["revision"].get<int64_t>();
        const auto m_bad = byoa_eng.call_tool("mutate_canvas_graph", {
            {"expectedRevision", rev1 + 99},
            {"autoLayout", true}
        });
        const auto m_ok = byoa_eng.call_tool("mutate_canvas_graph", {
            {"expectedRevision", rev1},
            {"addNodes", nlohmann::json::array({
                {{"id", "note_dir"}, {"kind", "script"}, {"label", "Director Note"}, {"x", 80}, {"y", 420}}
            })}
        });
        const auto m_ok_j = parse_ok_text(m_ok);
        tr.check("byoa.canvas_dag_optimistic_lock_and_sync",
                 !wf.value("isError", true) &&
                 wf_j["shotCount"] == 2 &&
                 g1["nodes"].size() >= 4 &&
                 m_bad.value("isError", false) == true &&
                 m_ok_j["revision"].get<int64_t>() == rev1 + 1);

        const std::string srt_out = directcut::path_to_utf8(ws_byoa / "deliver" / "byoa_test.srt");
        const auto sub_gen = parse_ok_text(byoa_eng.call_tool("manage_subtitles", {{"action", "auto_from_shots"}}));
        const auto sub_exp = parse_ok_text(byoa_eng.call_tool("manage_subtitles", {{"action", "export_srt"}, {"srtPath", srt_out}}));
        byoa_eng.call_tool("manage_subtitles", {{"action", "clear"}});
        const auto sub_imp = parse_ok_text(byoa_eng.call_tool("manage_subtitles", {{"action", "import_srt"}, {"srtPath", srt_out}}));
        tr.check("byoa.drama_workflow_subtitles_and_srt_roundtrip",
                 sub_gen["cueCount"] == 2 &&
                 fs::exists(directcut::utf8_to_path(srt_out)) &&
                 sub_exp["srtText"].get<std::string>().find("00:00:") != std::string::npos &&
                 sub_imp["cueCount"] == 2);

        const auto vo = byoa_eng.call_tool("synthesize_voiceover", {
            {"text", "雨停之前，证据必须找到。"},
            {"speaker", "Heroine"},
            {"engine", "sapi"},
            {"shotId", s1_id},
            {"bindToShot", true},
            {"updateSubtitle", true}
        });
        const auto vo_j = parse_ok_text(vo);
        const auto ls = byoa_eng.call_tool("apply_lip_sync", {
            {"shotId", s1_id},
            {"dryRun", true},
            {"alignFramesToAudio", true}
        });
        const auto ls_j = parse_ok_text(ls);

        // Generate a quick synthetic MP4 via bundled ffmpeg to test multimodal includeImage + burned-in subtitle rough cut
        const std::string sample_clip = directcut::path_to_utf8(ws_byoa / "sample_s01.mp4");
        const ProcessRunResult mk_vid = run_external_process(
            resolve_ffmpeg_executable(),
            {"-y", "-f", "lavfi", "-i", "color=c=#224466:s=320x544:d=1.2", "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo:d=1.2", "-c:v", "libopenh264", "-c:a", "aac", "-shortest", sample_clip},
            {}, {}, 30, nullptr);
        const auto insp = byoa_eng.call_tool("inspect_asset_frame", {
            {"path", sample_clip},
            {"includeImage", true},
            {"maxImageWidth", 256}
        });
        const auto insp_j = parse_ok_text(insp);
        byoa_eng.call_tool("manage_takes", {
            {"shotId", s1_id},
            {"action", "add"},
            {"take", {{"outputPath", sample_clip}, {"tier", "draft"}, {"width", 320}, {"height", 544}, {"durationSec", 1.2}}}
        });
        const std::string sub_mp4 = directcut::path_to_utf8(ws_byoa / "deliver" / "byoa_subtitled.mp4");
        const auto rc = byoa_eng.call_tool("export_rough_cut", {
            {"outPath", sub_mp4},
            {"width", 320},
            {"height", 544},
            {"burnSubtitles", true},
            {"embedSubtitles", true}
        });
        const auto rc_j = parse_ok_text(rc);

        const std::string rc_detail =
            "vo_err=" + std::to_string(vo.value("isError", true)) +
            " ls_err=" + std::to_string(ls.value("isError", true)) +
            " ls_args=" + ls_j.value("compiledTelaArgs", nlohmann::json::array()).dump() +
            " mk_rc=" + std::to_string(mk_vid.exit_code) +
            " insp_cnt=" + std::to_string(insp.at("content").size()) +
            " rc=" + rc.dump();
        tr.check("byoa.voiceover_lipsync_dryrun_and_multimodal_frame_b64",
                 !vo.value("isError", true) && vo_j["ok"] == true &&
                 fs::exists(directcut::utf8_to_path(vo_j["outputPath"].get<std::string>())) &&
                 ls_j["ok"] == true && ls_j["dryRun"] == true &&
                 contains_arg(ls_j["compiledTelaArgs"].get<std::vector<std::string>>(), "--audio") &&
                 mk_vid.exit_code == 0 &&
                 insp.at("content").size() == 2 &&
                 insp.at("content").at(1).value("type", "") == "image" &&
                 !insp.at("content").at(1).value("data", "").empty() &&
                 insp_j["imageAttached"] == true &&
                 rc_j["ok"] == true && rc_j["burnedSubtitles"] == true &&
                 fs::exists(directcut::utf8_to_path(sub_mp4)),
                 rc_detail);
    }

    // 37. v0.5.23 serve per-request dynamic LoRA switching (video & image) + default dedup + --spectral guard
    {
        auto array_has = [](const nlohmann::json& arr, const std::string& exact) {
            if (!arr.is_array()) return false;
            for (const auto& item : arr) {
                if (item.is_string() && item.get<std::string>() == exact) return true;
            }
            return false;
        };
        auto array_has_prefix = [](const nlohmann::json& arr, const std::string& prefix) {
            if (!arr.is_array()) return false;
            for (const auto& item : arr) {
                if (item.is_string() && item.get<std::string>().rfind(prefix, 0) == 0) return true;
            }
            return false;
        };

        StudioShot v_custom;
        v_custom.id = "shot_v_lora";
        v_custom.mode = ShotMode::T2VA;
        v_custom.prompt = "Sunlit courtyard martial arts rehearsal.";
        v_custom.width = 960;
        v_custom.height = 544;
        v_custom.frames = 39;
        v_custom.steps = 4;
        v_custom.lora_path = "E:/ai/tela/models/loras/Motion_Repair_V2.safetensors";
        v_custom.lora_strength = 0.55;
        const auto sp_v_custom = build_serve_payload_safe(v_custom, false);

        StudioShot v_dup = v_custom;
        v_dup.lora_path = "E:/ai/tela/models/loras/minimax_h3_fl2v_turbo_4step_v1.0_768p_comfyui_bf16.safetensors";
        v_dup.lora_strength = 1.0;
        const auto sp_v_dup = build_serve_payload_safe(v_dup, false);

        StudioShot i_custom;
        i_custom.id = "shot_i_lora";
        i_custom.mode = ShotMode::Image;
        i_custom.image_model = "ideogram_4_6";
        i_custom.prompt = "Golden hour sunlit portrait studio.";
        i_custom.width = 1024;
        i_custom.height = 1024;
        i_custom.lora_path = "E:/ai/tela/models/loras/custom_portrait_style.safetensors";
        i_custom.lora_strength = 0.65;
        const auto sp_i_custom = build_serve_payload_safe(i_custom, false);

        StudioShot i_dup = i_custom;
        i_dup.lora_path = "E:/ai/tela/models/loras/ID46dev_NB3_000001400.safetensors";
        const auto sp_i_dup = build_serve_payload_safe(i_dup, false);

        const auto sp_guard = build_serve_payload_safe(v_custom, true);
        TelaConfig cfg_no_spec;
        const auto cli_args = build_tela_render_args(v_custom, QualityTier::Draft, cfg_no_spec, "out_v37.mp4", {});

        const nlohmann::json& v_opts = sp_v_custom.payload.contains("options") ? sp_v_custom.payload.at("options") : nlohmann::json::array();
        const nlohmann::json& v_dup_opts = sp_v_dup.payload.contains("options") ? sp_v_dup.payload.at("options") : nlohmann::json::array();
        const nlohmann::json& i_opts = sp_i_custom.payload.contains("options") ? sp_i_custom.payload.at("options") : nlohmann::json::array();
        const nlohmann::json& i_dup_opts = sp_i_dup.payload.contains("options") ? sp_i_dup.payload.at("options") : nlohmann::json::array();

        const bool ok_37 =
            sp_v_custom.ok &&
            array_has(v_opts, "lora=E:/ai/tela/models/loras/Motion_Repair_V2.safetensors:0.55") &&
            !array_has_prefix(v_opts, "spectral") &&
            !sp_v_custom.payload.contains("upscaler") &&
            sp_v_dup.ok &&
            !array_has_prefix(v_dup_opts, "lora=") &&
            sp_i_custom.ok &&
            array_has(i_opts, "lora=E:/ai/tela/models/loras/custom_portrait_style.safetensors:0.65") &&
            sp_i_dup.ok &&
            !sp_i_dup.payload.contains("options") &&
            !i_dup_opts.contains("lora=") &&
            !sp_guard.ok &&
            !contains_arg(cli_args, "--spectral");

        tr.check("perf.v0523_serve_per_request_lora_and_no_spectral",
                 ok_37,
                 "v_opts=" + v_opts.dump() + " v_dup_opts=" + v_dup_opts.dump() + " i_opts=" + i_opts.dump());
    }

    fs::remove_all(tmp_dir, ec);
    std::cout << "\nSTUDIO SELFTEST " << (tr.failed == 0 ? "OK" : "FAILED")
              << " (" << tr.passed << "/" << (tr.passed + tr.failed) << " passed, "
              << tr.failed << " failed)\n";
    return tr.failed == 0 ? 0 : 1;
}

std::atomic<bool> g_stop_serve{false};

void on_sig_stop(int) {
    g_stop_serve.store(true, std::memory_order_release);
}

#ifdef _WIN32
BOOL WINAPI on_ctrl_event(DWORD) {
    g_stop_serve.store(true, std::memory_order_release);
    return TRUE;
}
#endif

int run_serve_cmd(const std::vector<std::string>& args) {
    uint16_t port = directstudio::StudioMcpEngine::kDefaultPort;
    std::string workspace;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--port" && i + 1 < args.size()) {
            try { port = static_cast<uint16_t>(std::stoul(args[++i])); } catch (...) {}
        } else if (args[i] == "--workspace" && i + 1 < args.size()) {
            workspace = args[++i];
        }
    }

    directstudio::StudioMcpEngine engine(workspace);
    directstudio::StudioMcpHttpServer server(engine);
    if (!server.start(port)) {
        std::cerr << "Failed to bind DirectStudio MCP HTTP server on port " << port << "\n";
        return 1;
    }

    std::signal(SIGINT, on_sig_stop);
    std::signal(SIGTERM, on_sig_stop);
#ifdef _WIN32
    SetConsoleCtrlHandler(on_ctrl_event, TRUE);
#endif

    std::cout << "READY url=http://127.0.0.1:" << server.port() << "/mcp port=" << server.port() << std::endl;
    while (!g_stop_serve.load(std::memory_order_acquire) && server.is_running()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    server.stop();
    return 0;
}

int run_kitty_preview_cmd(const std::vector<std::string>& args) {
    std::string target;
    directstudio::KittyPreviewOptions opts;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--kitty-preview" && i + 1 < args.size()) {
            target = args[++i];
        } else if (args[i] == "--cols" && i + 1 < args.size()) {
            try { opts.cols = std::max(0, std::stoi(args[++i])); } catch (...) {}
        } else if (args[i] == "--rows" && i + 1 < args.size()) {
            try { opts.rows = std::max(0, std::stoi(args[++i])); } catch (...) {}
        } else if (args[i] == "--scale" && i + 1 < args.size()) {
            try { opts.scale = std::clamp(std::stod(args[++i]), 0.25, 4.0); } catch (...) {}
        }
    }
    if (target.empty()) {
        std::cerr << "Usage: directstudio-cli --kitty-preview <image_or_video_path> [--cols N] [--rows N] [--scale F]\n";
        return 1;
    }
    const auto res = directstudio::encode_file_to_kitty_graphics(target, opts);
    if (!res.ok) {
        std::cerr << "Kitty preview failed: " << res.error << "\n";
        return 1;
    }
    std::cout << res.sequence << "\n";
    return 0;
}

int run_upscale_cmd(const std::vector<std::string>& args) {
    std::string input;
    std::string output;
    std::string engine = "relayvsr_x2";
    directstudio::UpscaleOptions opts;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--upscale" && i + 1 < args.size()) {
            input = args[++i];
        } else if (args[i] == "--engine" && i + 1 < args.size()) {
            engine = args[++i];
        } else if (args[i] == "--scale" && i + 1 < args.size()) {
            try { opts.scale = std::stod(args[++i]); } catch (...) {}
        } else if (args[i] == "--quant" && i + 1 < args.size()) {
            opts.quant = args[++i];
        } else if (args[i] == "--color-fix" && i + 1 < args.size()) {
            opts.color_fix = args[++i];
        } else if (args[i] == "--interval" && i + 1 < args.size()) {
            try { opts.interval = std::stoi(args[++i]); } catch (...) {}
        } else if (args[i] == "--vram-budget" && i + 1 < args.size()) {
            opts.vram_budget_override = args[++i];
        } else if (args[i] == "-o" && i + 1 < args.size()) {
            output = args[++i];
        }
    }
    if (input.empty()) {
        std::cerr << "Usage: directstudio-cli --upscale <input> [--engine relayvsr_x2|relayvsr_x4|seedvr2_3b|seedvr2_7b|seedvr2_7b_sharp] [--scale N] [--quant int8|bf16] [--color-fix lab|wavelet|adain|off] [--interval N] [--vram-budget auto|3gb|6gb] [-o <output>]\n";
        return 1;
    }
    if (output.empty()) {
        const fs::path ip = directcut::utf8_to_path(input);
        const std::string ext = directcut::path_to_utf8(ip.extension());
        output = directcut::path_to_utf8(ip.parent_path() / (directcut::path_to_utf8(ip.stem()) + "_" + engine + (ext.empty() ? ".mp4" : ext)));
    }

    directstudio::TelaConfig cfg;
    const auto bundle = directstudio::resolve_upscaler_bundle(engine, cfg);
    if (!bundle.available()) {
        std::cerr << "Upscaler weights missing for '" << bundle.engine_id << "':";
        for (const auto& m : bundle.missing_files) std::cerr << " " << m;
        std::cerr << "\n";
        return 1;
    }

    directstudio::TelaRuntime rt(cfg);
    const auto uargs = directstudio::build_tela_upscale_args(input, bundle.engine_id, cfg, output, opts);
    const std::string log_path = output + ".log";
    const auto rr = rt.run_render_cli(uargs, log_path, 600, nullptr);
    if (rr.exit_code != 0 || !fs::exists(directcut::utf8_to_path(output))) {
        std::cerr << "Tela upscale failed (rc=" << rr.exit_code << "). Log: " << log_path << "\n" << rr.error << "\n";
        return 1;
    }
    const auto pb = directstudio::probe_media_file(output, false);
    std::cout << nlohmann::json({
        {"ok", true},
        {"engine", bundle.engine_id},
        {"inputPath", input},
        {"outputPath", output},
        {"width", pb.width},
        {"height", pb.height},
        {"wallSec", rr.wall_sec},
        {"peakVram", rr.perf.peak_vram}
    }).dump(2) << "\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    std::vector<std::string> args;
    int wargc = 0;
    if (LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc)) {
        for (int i = 1; i < wargc; ++i) {
            const std::wstring ws(wargv[i]);
            const int n = WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
            std::string s(n > 0 ? static_cast<size_t>(n) : 0, '\0');
            if (n > 0) WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), s.data(), n, nullptr, nullptr);
            args.push_back(std::move(s));
        }
        LocalFree(wargv);
    } else {
        args.assign(argv + 1, argv + argc);
    }
    (void)argc;
    (void)argv;
#else
    std::vector<std::string> args(argv + 1, argv + argc);
#endif
    try {
        if (std::find(args.begin(), args.end(), "--version") != args.end() ||
            std::find(args.begin(), args.end(), "-v") != args.end()) {
            std::cout << "DirectStudio CLI v1.0.0 — Copyright (c) 2026 方知微 (Fang Zhiwei) (@superfang119)\n"
                      << "License: GPL-3.0-or-later OR Commercial (see LICENSE & COMMERCIAL_LICENSE.md)\n";
            return 0;
        }
        if (args.empty() || std::find(args.begin(), args.end(), "--selftest") != args.end()) {
            return run_selftest_cmd();
        }
        if (std::find(args.begin(), args.end(), "--doctor") != args.end()) {
            return run_doctor_cmd();
        }
        if (std::find(args.begin(), args.end(), "--kitty-preview") != args.end()) {
            return run_kitty_preview_cmd(args);
        }
        if (std::find(args.begin(), args.end(), "--upscale") != args.end()) {
            return run_upscale_cmd(args);
        }
        if (std::find(args.begin(), args.end(), "--serve") != args.end()) {
            return run_serve_cmd(args);
        }
        if (std::find(args.begin(), args.end(), "--mcp") != args.end()) {
            std::string workspace;
            for (size_t i = 0; i + 1 < args.size(); ++i) {
                if (args[i] == "--workspace") workspace = args[i + 1];
            }
            directstudio::StudioMcpEngine engine(workspace);
            return directstudio::run_studio_mcp_stdio(engine);
        }
        std::cout << "DirectStudio CLI v1.0.0 — Copyright (c) 2026 方知微 (Fang Zhiwei) (@superfang119)\n"
                  << "License: GPL-3.0-or-later OR Commercial (see LICENSE & COMMERCIAL_LICENSE.md)\n"
                  << "Usage: directstudio-cli [--version | --selftest | --doctor | --kitty-preview <path> [--cols N] [--rows N] [--scale F] | --upscale <path> [--engine ID] [--scale F] [--quant int8|bf16] [--color-fix lab|wavelet|adain|off] [--interval N] [--vram-budget auto|3gb|6gb] [-o OUT] | --serve [--port N] [--workspace DIR] | --mcp [--workspace DIR]]\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Fatal exception: " << e.what() << "\n";
        return 1;
    }
}
