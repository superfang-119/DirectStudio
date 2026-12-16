// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/studio_templates.hpp"
#include "directstudio/prompt_compiler.hpp"

#include "directcut/room_io.hpp"

namespace directstudio {

namespace {

std::string lower_str(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

StudioShot make_video_shot(
    const std::string& code,
    const std::string& title,
    ShotMode mode,
    const std::string& res,
    const std::string& ratio,
    double dur_sec,
    const std::string& prompt,
    const std::string& scene_tag = {},
    ShotCutToNext cut = {}) {
    StudioShot s;
    s.id = directcut::generate_uuid();
    s.code = code;
    s.title = title;
    s.mode = mode;
    s.preferred_tier = QualityTier::BalancedLatentUp;
    s.video_resolution = res;
    s.video_aspect_ratio = ratio;
    const auto [w, h] = resolve_video_preset_dims(res, ratio);
    s.width = w;
    s.height = h;
    s.frames = frames_from_duration_sec(dur_sec, 24.0);
    s.fps = 24.0;
    s.steps = (mode == ShotMode::Ref2VA || mode == ShotMode::Motion2VA) ? 8 : 4;
    s.prompt = prompt;
    s.scene_tag = scene_tag;
    s.cut_to_next = std::move(cut);
    return s;
}

} // namespace

nlohmann::json to_json(const StudioTemplateInfo& info) {
    return {
        {"id", info.id},
        {"name", info.name},
        {"category", info.category},
        {"aspectRatio", info.aspect_ratio},
        {"resolution", info.resolution},
        {"shotCount", info.shot_count},
        {"description", info.description},
        {"tags", info.tags}
    };
}

std::vector<StudioTemplateInfo> list_studio_templates() {
    return {
        {
            "tpl_short_drama_9x16",
            "9:16 都市悬疑竖屏短剧 (3镜连戏)",
            "short-drama",
            "9:16",
            "544p",
            3,
            "开篇 3 秒钩子 + 同场正反打 action/reaction 连戏，适配竖屏短剧流快速验证。",
            {"9:16 竖屏", "连戏", "短剧钩子"}
        },
        {
            "tpl_comic_16x9",
            "16:9 国风动画漫剧模板 (3镜)",
            "comic-drama",
            "16:9",
            "544p",
            3,
            "锐利工笔墨线 + 明亮日照长街与剑气动态，适合横屏国风动画漫剧。",
            {"16:9 横屏", "漫剧", "国风"}
        },
        {
            "tpl_mv_stage",
            "16:9 音乐舞台 MV 快切模板 (3镜)",
            "music-mv",
            "16:9",
            "768p",
            3,
            "低饱和莫兰迪舞台配独立 5000K 追光、反应切镜不断律动，1.5–3s 快切节奏。",
            {"MV 舞台", "快切", "768p"}
        },
        {
            "tpl_product_tvc",
            "9:16 商业产品广告模板 (3镜)",
            "commercial",
            "9:16",
            "768p",
            3,
            "清透日光棚拍开箱特写 + 手持产品口播节奏 + 质感收尾定格。",
            {"TVC 广告", "手持特写", "清透日光"}
        },
        {
            "tpl_motion2va_dance",
            "9:16 动作参考驱动 (Motion2VA) 模板",
            "motion-ref",
            "9:16",
            "544p",
            2,
            "OmniRef 0.25mp 与 Fun ControlNet 骨骼双路线动作复刻模板，可直接绑定参考舞蹈视频。",
            {"Motion2VA", "动作复刻", "ControlNet"}
        },
        {
            "tpl_ab_compare",
            "16:9 双规格对比评测模板 (2镜)",
            "ab-test",
            "16:9",
            "544p",
            2,
            "同一叙事提示词对比 T2VA 与 Ref2VA / 480p 与 768p 视觉与帧率表现。",
            {"A/B 对比", "评测", "16:9"}
        }
    };
}

std::optional<StudioProject> instantiate_studio_template(
    const std::string& template_id,
    const std::string& project_name) {
    const std::string k = lower_str(template_id);
    StudioProject p = StudioProject::make_default(project_name);

    if (k == "tpl_short_drama_9x16") {
        if (project_name.empty()) p.name = "9:16 都市悬疑竖屏短剧";
        p.target_width = 1088;
        p.target_height = 1920;
        p.shots.push_back(make_video_shot(
            "S01", "天台来电 · 开场钩子", ShotMode::T2VA, "544p", "9:16", 3.0,
            "Vertical 9:16 sunlit rooftop terrace over a modern skyline, crisp morning daylight at 5600K, East Asian man in tailored charcoal coat raises a ringing phone toward his ear with calm urgency, medium close-up, subtle wind lifting hair strands, 35mm film texture, natural matte skin.",
            "SC01",
            {
                "action",
                "Right hand brings smartphone firmly to ear while eyes turn left toward stairwell door",
                "Tighter close-up on his jaw and phone held to right ear, city skyline soft behind shoulder",
                "charcoal coat collar and matte black phone in right hand"
            }));
        p.shots.push_back(make_video_shot(
            "S02", "回头锁定 · 同场反转", ShotMode::T2VA, "544p", "9:16", 3.0,
            "Vertical 9:16 continuous rooftop confrontation, East Asian man lowers phone slightly and locks eyes on someone stepping out from the stairwell door, crisp natural daylight, shallow depth of field, medium shot, quiet rooftop breeze ambiance.",
            "SC01",
            {
                "reaction",
                "Man lowers phone to chest level while maintaining direct eye contact toward stairwell entrance",
                "Reverse over-shoulder angle onto young woman in crisp beige trench coat holding a sealed envelope",
                "concrete rooftop parapet and sunlit glass skyline backdrop"
            }));
        p.shots.push_back(make_video_shot(
            "S03", "交锋递信 · 悬念定格", ShotMode::T2VA, "544p", "9:16", 3.0,
            "Vertical 9:16 reverse shot, East Asian woman in clean beige trench coat extends a sealed cream envelope forward with composed expression, bright soft daylight, 50mm lens portrait framing, clean rooftop parapet behind her.",
            "SC01"));
        p.sanitize();
        return p;
    }

    if (k == "tpl_comic_16x9") {
        if (project_name.empty()) p.name = "16:9 国风动画漫剧";
        p.target_width = 1920;
        p.target_height = 1088;
        p.shots.push_back(make_video_shot(
            "S01", "晨钟长街 · 远景定场", ShotMode::T2VA, "544p", "16:9", 3.0,
            "16:9 high-craft Chinese animated film frame, crisp ink linework and soft painted skies, golden dawn sunbeams illuminating curved timber eaves over a quiet stone bridge, swallows gliding across clear air, gentle wind fluttering silk banners.",
            "SC_GATE",
            {
                "action",
                "Camera glides forward down the stone bridge toward a lone traveler in indigo robe",
                "Medium shot on the stone bridge from behind traveler's left shoulder",
                "stone bridge balustrade and fluttering cyan silk banner"
            }));
        p.shots.push_back(make_video_shot(
            "S02", "长剑出鞘 · 中景蓄势", ShotMode::T2VA, "544p", "16:9", 3.0,
            "16:9 Chinese donghua action beat, young swordsman in clean indigo tunic halts mid-bridge, right thumb slides bronze sword guard three inches clear of scabbard, drifting willow leaves swirling around boots, luminous morning light.",
            "SC_GATE"));
        p.shots.push_back(make_video_shot(
            "S03", "破风一击 · 动态特写", ShotMode::T2VA, "544p", "16:9", 2.0,
            "16:9 dynamic animated close-up, keen sword blade catches warm sunrise gleam as wind ripples sleeves cleanly across frame, decisive gaze locked forward, crisp brush ink contour.",
            "SC_GATE"));
        p.sanitize();
        return p;
    }

    if (k == "tpl_mv_stage") {
        if (project_name.empty()) p.name = "16:9 音乐舞台 MV";
        p.target_width = 1920;
        p.target_height = 1088;
        p.shots.push_back(make_video_shot(
            "S01", "追光入歌 · 前景特写", ShotMode::T2VA, "768p", "16:9", 2.0,
            "16:9 cinema concert stage in muted sage and slate blue Morandi tones, independent 5000K top followspot on lead singer in foreground medium close-up holding vintage chrome microphone, dancers blurred in soft background depth, clean matte skin, calm rhythmic sway.",
            "SC_STAGE"));
        p.shots.push_back(make_video_shot(
            "S02", "副歌纵深 · 环绕推镜", ShotMode::T2VA, "768p", "16:9", 3.0,
            "16:9 smooth orbiting stage dolly shot, lead vocalist steps forward onto illuminated glass floor cue while band silhouettes play clearly behind in warm amber and slate haze, expressive hand phrasing in rhythm, crisp concert acoustics.",
            "SC_STAGE"));
        p.shots.push_back(make_video_shot(
            "S03", "尾奏余韵 · 广角定格", ShotMode::T2VA, "768p", "16:9", 3.0,
            "16:9 wide concert stage pullback, soft spotlight beam holds vocalist center frame as stage fog settles smoothly around monitor wedges, natural cinema color grading.",
            "SC_STAGE"));
        p.sanitize();
        return p;
    }

    if (k == "tpl_product_tvc") {
        if (project_name.empty()) p.name = "9:16 商业产品广告";
        p.target_width = 1088;
        p.target_height = 1920;
        p.shots.push_back(make_video_shot(
            "S01", "桌面特写 · 开场质感", ShotMode::T2VA, "768p", "9:16", 3.0,
            "Vertical 9:16 commercial tabletop macro dolly-in, brushed anodized aluminum camera body resting on warm oak workbench beside soft window curtains, clean morning sunlight at 5500K casting gentle shadows, crisp dust-free texture.",
            "SC_STUDIO"));
        p.shots.push_back(make_video_shot(
            "S02", "手持演示 · 真人开麦", ShotMode::T2VA, "768p", "9:16", 3.0,
            "Vertical 9:16 lifestyle UGC framing, cheerful creator in bright sunlit Scandinavian studio lifts the compact silver camera toward eye level with natural hand motion, matte natural skin tone, clean 50mm lens depth.",
            "SC_STUDIO"));
        p.shots.push_back(make_video_shot(
            "S03", "产品定版 · 优雅收尾", ShotMode::T2VA, "768p", "9:16", 2.0,
            "Vertical 9:16 clean studio hero frame, silver camera placed smoothly beside ceramic coffee cup in soft diffused window light, subtle lens focus rack from mug foreground to crisp engraved metal dial.",
            "SC_STUDIO"));
        p.sanitize();
        return p;
    }

    if (k == "tpl_motion2va_dance") {
        if (project_name.empty()) p.name = "9:16 动作参考驱动 (Motion2VA)";
        p.target_width = 1088;
        p.target_height = 1920;
        StudioShot s1 = make_video_shot(
            "S01", "OmniRef 动作迁移 · 主镜", ShotMode::Motion2VA, "544p", "9:16", 3.0,
            "Vertical 9:16 sunlit dance rehearsal loft with light oak floor and tall north windows, dancer in clean white hoodie and sage track pants reproduces the reference choreography smoothly, crisp fabric motion and steady facial identity.",
            "SC_DANCE");
        s1.motion_engine = "omniref_motion";
        s1.motion_audio_mode = "forced";
        s1.ref_cache_dna = true;
        StudioShot s2 = make_video_shot(
            "S02", "Fun ControlNet 轮廓复刻 · 对照", ShotMode::Motion2VA, "544p", "9:16", 3.0,
            "Vertical 9:16 minimalist gallery studio, dancer in warm sand linen jacket performs crisp rhythmic arm isolation matching reference motion contour, natural 5600K daylight, clean background depth.",
            "SC_DANCE");
        s2.motion_engine = "controlnet_canny";
        s2.motion_strength = 0.90;
        s2.motion_end_pct = 0.65;
        s2.motion_audio_mode = "generate";
        p.shots = {std::move(s1), std::move(s2)};
        p.sanitize();
        return p;
    }

    if (k == "tpl_ab_compare") {
        if (project_name.empty()) p.name = "16:9 双规格对比评测";
        p.target_width = 1920;
        p.target_height = 1088;
        p.shots.push_back(make_video_shot(
            "A01", "基线 544p · 4步快速预览", ShotMode::T2VA, "544p", "16:9", 3.0,
            "16:9 coastal highway at warm golden sunrise, gentle ocean mist rolling along dark cliffs as a silver coupe glides smoothly along the bend, aerial drone tracking shot, clean 35mm cinema tone.",
            "SC_AB"));
        p.shots.push_back(make_video_shot(
            "B01", "高清 768p · 5秒延展对照", ShotMode::T2VA, "768p", "16:9", 5.0,
            "16:9 coastal highway at warm golden sunrise, gentle ocean mist rolling along dark cliffs as a silver coupe glides smoothly along the bend, aerial drone tracking shot, clean 35mm cinema tone.",
            "SC_AB"));
        p.shots.back().preferred_tier = QualityTier::Native1080p;
        p.sanitize();
        return p;
    }

    return std::nullopt;
}

} // namespace directstudio
