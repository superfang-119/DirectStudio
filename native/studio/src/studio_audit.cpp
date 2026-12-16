// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/studio_audit.hpp"
#include "directstudio/prompt_compiler.hpp"
#include "directstudio/tela_runtime.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <unordered_map>

#include "directcut/room_io.hpp"

namespace fs = std::filesystem;

namespace directstudio {

namespace {

class Sha256 {
public:
    Sha256() { reset(); }

    void reset() {
        state_ = {
            0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
            0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
        };
        total_bits_ = 0;
        buf_len_ = 0;
    }

    void update(const uint8_t* data, size_t len) {
        for (size_t i = 0; i < len; ++i) {
            buf_[buf_len_++] = data[i];
            if (buf_len_ == 64) {
                transform(buf_.data());
                total_bits_ += 512;
                buf_len_ = 0;
            }
        }
    }

    void update(std::string_view sv) {
        update(reinterpret_cast<const uint8_t*>(sv.data()), sv.size());
    }

    std::string final_hex() {
        total_bits_ += static_cast<uint64_t>(buf_len_) * 8U;
        size_t i = buf_len_;
        if (buf_len_ < 56) {
            buf_[i++] = 0x80;
            while (i < 56) buf_[i++] = 0x00;
        } else {
            buf_[i++] = 0x80;
            while (i < 64) buf_[i++] = 0x00;
            transform(buf_.data());
            buf_.fill(0x00);
        }
        for (int b = 0; b < 8; ++b) {
            buf_[56 + b] = static_cast<uint8_t>((total_bits_ >> ((7 - b) * 8)) & 0xffU);
        }
        transform(buf_.data());

        static constexpr char kHex[] = "0123456789abcdef";
        std::string out(64, '0');
        for (size_t idx = 0; idx < 8; ++idx) {
            const uint32_t w = state_[idx];
            for (int n = 0; n < 8; ++n) {
                out[idx * 8 + static_cast<size_t>(n)] = kHex[(w >> ((7 - n) * 4)) & 0xfU];
            }
        }
        return out;
    }

private:
    static inline uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32U - n)); }

    void transform(const uint8_t* block) {
        static constexpr std::array<uint32_t, 64> K = {
            0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
            0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
            0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
            0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
            0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
            0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
            0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
            0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
        };
        std::array<uint32_t, 64> w{};
        for (size_t i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
                   (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(block[i * 4 + 3]);
        }
        for (size_t i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
        uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
        for (size_t i = 0; i < 64; ++i) {
            const uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const uint32_t ch = (e & f) ^ ((~e) & g);
            const uint32_t temp1 = h + S1 + ch + K[i] + w[i];
            const uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t temp2 = S0 + maj;
            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
        state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
    }

    std::array<uint32_t, 8> state_{};
    uint64_t total_bits_ = 0;
    std::array<uint8_t, 64> buf_{};
    size_t buf_len_ = 0;
};

const StudioAsset* find_asset(const std::vector<StudioAsset>& assets, const std::string& id) {
    for (const auto& a : assets) {
        if (a.id == id) return &a;
    }
    return nullptr;
}

bool is_non_empty_file(const std::string& utf8_path, uintmax_t* out_size = nullptr) {
    if (utf8_path.empty()) return false;
    std::error_code ec;
    const fs::path p = directcut::utf8_to_path(utf8_path);
    if (!fs::exists(p, ec) || !fs::is_regular_file(p, ec)) return false;
    const uintmax_t sz = fs::file_size(p, ec);
    if (ec) return false;
    if (out_size) *out_size = sz;
    return sz > 0;
}

std::string trim_copy(std::string s) {
    auto not_ws = [](unsigned char c) { return c != ' ' && c != '\t' && c != '\r' && c != '\n'; };
    while (!s.empty() && !not_ws(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && !not_ws(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::string sanitize_zip_leaf(const std::string& raw, const std::string& fallback) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char c : raw) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '.' || c == '_' || c == '-') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('_');
        }
    }
    while (!out.empty() && out.front() == '.') out.erase(out.begin());
    return out.empty() ? fallback : out;
}

} // namespace

nlohmann::json to_json(const AuditIssue& iss) {
    return {
        {"severity", iss.severity},
        {"code", iss.code},
        {"shotId", iss.shot_id},
        {"shotCode", iss.shot_code},
        {"message", iss.message},
        {"suggestion", iss.suggestion}
    };
}

nlohmann::json to_json(const ShotAuditRow& row) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& iss : row.issues) arr.push_back(to_json(iss));
    return {
        {"shotId", row.shot_id},
        {"shotCode", row.shot_code},
        {"title", row.title},
        {"mode", row.mode},
        {"status", row.status},
        {"inputFingerprint", row.input_fingerprint},
        {"reusableTakeId", row.reusable_take_id},
        {"durationSec", row.duration_sec},
        {"issues", arr}
    };
}

nlohmann::json to_json(const ProjectAuditReport& rep) {
    nlohmann::json pi = nlohmann::json::array();
    for (const auto& iss : rep.project_issues) pi.push_back(to_json(iss));
    nlohmann::json rows = nlohmann::json::array();
    for (const auto& r : rep.shots) rows.push_back(to_json(r));
    return {
        {"ok", rep.ok},
        {"tier", rep.tier},
        {"totalShots", rep.total_shots},
        {"reusableShots", rep.reusable_shots},
        {"readyShots", rep.ready_shots},
        {"warningShots", rep.warning_shots},
        {"blockedShots", rep.blocked_shots},
        {"totalDurationSec", rep.total_duration_sec},
        {"aspectRatios", rep.aspect_ratios},
        {"projectIssues", pi},
        {"shots", rows}
    };
}

std::string sha256_hex(std::string_view data) {
    Sha256 ctx;
    ctx.update(data);
    return ctx.final_hex();
}

std::string sha256_file_hex(const std::string& utf8_path) {
    if (utf8_path.empty()) return {};
    std::error_code ec;
    const fs::path p = directcut::utf8_to_path(utf8_path);
    if (!fs::exists(p, ec) || !fs::is_regular_file(p, ec)) return {};
    const uintmax_t sz = fs::file_size(p, ec);
    if (ec) return {};
    const auto mt = fs::last_write_time(p, ec);
    const int64_t mtime_ticks = ec ? -1 : static_cast<int64_t>(mt.time_since_epoch().count());
    ec.clear();

    struct FileHashCacheEntry {
        uintmax_t size = 0;
        int64_t mtime_ticks = -1;
        std::string hex;
    };
    static std::mutex s_hash_mu;
    static std::unordered_map<std::string, FileHashCacheEntry> s_hash_cache;

    if (mtime_ticks >= 0) {
        std::lock_guard<std::mutex> lk(s_hash_mu);
        auto it = s_hash_cache.find(utf8_path);
        if (it != s_hash_cache.end() && it->second.size == sz && it->second.mtime_ticks == mtime_ticks) {
            return it->second.hex;
        }
    }

    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return {};

    Sha256 ctx;
    constexpr uintmax_t kFullLimit = 64ULL * 1024ULL * 1024ULL;
    std::array<char, 65536> buf{};
    if (sz <= kFullLimit) {
        while (ifs.good()) {
            ifs.read(buf.data(), static_cast<std::streamsize>(buf.size()));
            const std::streamsize got = ifs.gcount();
            if (got > 0) ctx.update(reinterpret_cast<const uint8_t*>(buf.data()), static_cast<size_t>(got));
        }
    } else {
        const std::string header = "large:" + std::to_string(sz) + ":";
        ctx.update(header);
        constexpr size_t kEdgeBytes = 1024U * 1024U;
        size_t rem = kEdgeBytes;
        while (rem > 0 && ifs.good()) {
            const size_t want = std::min(rem, buf.size());
            ifs.read(buf.data(), static_cast<std::streamsize>(want));
            const std::streamsize got = ifs.gcount();
            if (got <= 0) break;
            ctx.update(reinterpret_cast<const uint8_t*>(buf.data()), static_cast<size_t>(got));
            rem -= static_cast<size_t>(got);
        }
        ifs.clear();
        ifs.seekg(static_cast<std::streamoff>(sz - kEdgeBytes), std::ios::beg);
        while (ifs.good()) {
            ifs.read(buf.data(), static_cast<std::streamsize>(buf.size()));
            const std::streamsize got = ifs.gcount();
            if (got <= 0) break;
            ctx.update(reinterpret_cast<const uint8_t*>(buf.data()), static_cast<size_t>(got));
        }
    }
    const std::string hex = ctx.final_hex();
    if (mtime_ticks >= 0 && !hex.empty()) {
        std::lock_guard<std::mutex> lk(s_hash_mu);
        if (s_hash_cache.size() >= 1024) s_hash_cache.clear();
        s_hash_cache[utf8_path] = FileHashCacheEntry{sz, mtime_ticks, hex};
    }
    return hex;
}

bool can_connect_continuity(const StudioShot& curr, const StudioShot& next) {
    if (curr.cut_to_next.kind != "action" && curr.cut_to_next.kind != "reaction") return false;
    if (!curr.scene_tag.empty() && !next.scene_tag.empty() && curr.scene_tag != next.scene_tag) {
        return false;
    }
    if (curr.mode == ShotMode::Image || curr.mode == ShotMode::UpscaleOnly ||
        next.mode == ShotMode::Image || next.mode == ShotMode::UpscaleOnly) {
        return false;
    }
    return true;
}

std::string compile_shot_prompt_with_continuity(
    const StudioShot& shot,
    const StudioShot* prev_shot,
    const StudioShot* next_shot) {
    std::string out = trim_copy(shot.prompt);

    if (prev_shot && can_connect_continuity(*prev_shot, shot)) {
        const auto& c = prev_shot->cut_to_next;
        std::string pre;
        if (!c.next_frame.empty()) {
            pre += "Opening composition: " + trim_copy(c.next_frame) + ". ";
        }
        if (!c.match.empty()) {
            pre += "Opening continuity anchor: " + trim_copy(c.match) + ". ";
        }
        pre += (c.kind == "action")
            ? "Continue the movement smoothly from this pose without restarting it."
            : "Show the immediate visual reaction from this viewpoint.";
        if (!out.empty()) out = pre + "\n" + out;
        else out = pre;
    }

    if (next_shot && can_connect_continuity(shot, *next_shot)) {
        const auto& c = shot.cut_to_next;
        std::string post;
        if (!c.lead_out.empty()) {
            post += "Before the cut: " + trim_copy(c.lead_out) + ".";
        }
        if (!c.match.empty()) {
            if (!post.empty()) post += " ";
            post += "End pose anchor: " + trim_copy(c.match) + ".";
        }
        if (!post.empty()) {
            if (!out.empty()) out += "\n" + post;
            else out = post;
        }
    }

    return out;
}

std::string compute_shot_input_fingerprint(
    const StudioShot& shot,
    QualityTier tier,
    const std::vector<StudioAsset>& assets,
    const StudioShot* prev_shot,
    const StudioShot* next_shot) {
    const auto [rw, rh] = (shot.mode == ShotMode::Image)
        ? std::pair<int, int>{shot.width, shot.height}
        : compute_video_render_dims(shot, tier);

    nlohmann::json j = {
        {"mode", to_string(shot.mode)},
        {"tier", to_string(tier)},
        {"compiledPrompt", compile_shot_prompt_with_continuity(shot, prev_shot, next_shot)},
        {"audioPrompt", shot.audio_prompt},
        {"width", rw},
        {"height", rh},
        {"videoResolution", shot.video_resolution},
        {"videoAspectRatio", shot.video_aspect_ratio},
        {"frames", align_h3_frames(shot.frames)},
        {"fps", shot.fps},
        {"steps", shot.steps},
        {"seed", shot.seed},
        {"spark", shot.spark},
        {"generateAudio", shot.generate_audio},
        {"dials", shot.dials}
    };

    if (shot.mode == ShotMode::Motion2VA) {
        j["motionEngine"] = shot.motion_engine;
        j["motionStrength"] = shot.motion_strength;
        j["motionEndPct"] = shot.motion_end_pct;
        j["motionAudioMode"] = shot.motion_audio_mode;
        j["refCacheDna"] = shot.ref_cache_dna;
    } else if (shot.mode == ShotMode::Ref2VA) {
        j["refCacheDna"] = shot.ref_cache_dna;
    } else if (shot.mode == ShotMode::Image) {
        j["imageModel"] = shot.image_model;
        j["customCheckpoint"] = shot.custom_checkpoint;
        j["loraPath"] = shot.lora_path;
        j["loraStrength"] = shot.lora_strength;
        j["sampler"] = shot.sampler;
        j["cfgScale"] = shot.cfg_scale;
        j["upscaleAfter"] = shot.upscale_after;
        j["imageTask"] = shot.image_task;
        j["denoise"] = shot.denoise;
        j["snapback"] = shot.snapback;
        if (!shot.source_image_path.empty()) j["sourceHash"] = sha256_file_hex(shot.source_image_path);
        if (!shot.mask_image_path.empty()) j["maskHash"] = sha256_file_hex(shot.mask_image_path);
    }

    auto asset_hash = [&](const std::optional<std::string>& aid) -> std::string {
        if (!aid.has_value() || aid->empty()) return {};
        const auto* a = find_asset(assets, *aid);
        if (!a) return "missing:" + *aid;
        const std::string p = (a->kind == AssetKind::RefMod && a->refmod_path.has_value() && !a->refmod_path->empty())
            ? *a->refmod_path : a->file_path;
        return *aid + ":" + sha256_file_hex(p);
    };

    j["firstFrame"] = asset_hash(shot.first_frame_asset_id);
    j["lastFrame"] = asset_hash(shot.last_frame_asset_id);
    if (shot.motion_video_asset_id.has_value()) {
        j["motionVideo"] = asset_hash(shot.motion_video_asset_id);
    } else if (!shot.motion_video_path.empty()) {
        j["motionVideoPathHash"] = sha256_file_hex(shot.motion_video_path);
    }

    nlohmann::json refs = nlohmann::json::array();
    for (const auto& r : shot.refs) {
        const auto* a = find_asset(assets, r.asset_id);
        std::string fhash;
        if (a) {
            const std::string p = (a->kind == AssetKind::RefMod && a->refmod_path.has_value() && !a->refmod_path->empty())
                ? *a->refmod_path : a->file_path;
            fhash = sha256_file_hex(p);
        }
        refs.push_back({
            {"assetId", r.asset_id},
            {"role", r.role},
            {"sizeMode", r.size_mode},
            {"strength", r.strength},
            {"hash", fhash}
        });
    }
    j["refs"] = std::move(refs);
    return sha256_hex(j.dump()).substr(0, 24);
}

const ShotTake* find_reusable_take(
    const StudioShot& shot,
    QualityTier tier,
    const std::string& expected_fp) {
    if (expected_fp.empty()) return nullptr;
    if (const auto* active = shot.resolved_take()) {
        if (active->tier == tier && active->input_fingerprint == expected_fp &&
            is_non_empty_file(active->output_path)) {
            return active;
        }
    }
    for (auto it = shot.takes.rbegin(); it != shot.takes.rend(); ++it) {
        if (it->tier == tier && it->input_fingerprint == expected_fp &&
            is_non_empty_file(it->output_path)) {
            return &(*it);
        }
    }
    return nullptr;
}

ProjectAuditReport audit_studio_project(
    const StudioProject& project,
    QualityTier tier) {
    ProjectAuditReport rep;
    rep.tier = to_string(tier);
    rep.total_shots = static_cast<int>(project.shots.size());

    std::set<std::string> ratios;

    for (size_t i = 0; i < project.shots.size(); ++i) {
        const StudioShot& s = project.shots[i];
        const StudioShot* prev = (i > 0) ? &project.shots[i - 1] : nullptr;
        const StudioShot* next = (i + 1 < project.shots.size()) ? &project.shots[i + 1] : nullptr;

        ShotAuditRow row;
        row.shot_id = s.id;
        row.shot_code = s.code;
        row.title = s.title;
        row.mode = to_string(s.mode);
        const double eff_fps = s.fps > 0.0 ? s.fps : (project.target_fps > 0.0 ? project.target_fps : 24.0);
        const int af = align_h3_frames(s.frames);
        row.duration_sec = (s.mode == ShotMode::Image)
            ? 0.0
            : std::round((static_cast<double>(af) / eff_fps) * 100.0) / 100.0;
        rep.total_duration_sec += row.duration_sec;

        if (s.mode != ShotMode::Image && s.mode != ShotMode::UpscaleOnly) {
            if (!s.video_aspect_ratio.empty()) ratios.insert(s.video_aspect_ratio);
        }

        auto add_issue = [&](const std::string& sev, const std::string& code, const std::string& msg, const std::string& sug) {
            row.issues.push_back({sev, code, s.id, s.code, msg, sug});
        };

        // 1) Prompt & CFG=1.0 negative lint
        const double cfg = (s.mode == ShotMode::Image && s.cfg_scale > 0.0) ? s.cfg_scale : 1.0;
        const auto lr = lint_h3_prompt(s.prompt, s.mode, cfg);
        for (const auto& iss : lr.issues) {
            add_issue(iss.severity, iss.rule, iss.message, iss.suggestion);
        }

        // 2) Mode / Slot contract & 3) Bound input file health
        auto verify_bound_asset = [&](const std::optional<std::string>& aid, const std::string& slot_name, bool required) {
            if (!aid.has_value() || aid->empty()) {
                return false;
            }
            const auto* a = project.find_asset(*aid);
            if (!a) {
                add_issue("error", "media_input_missing",
                          slot_name + " 引用的资产不存在: " + *aid,
                          "请重新绑定有效资产或清理失效引用");
                return false;
            }
            const std::string p = (a->kind == AssetKind::RefMod && a->refmod_path.has_value() && !a->refmod_path->empty())
                ? *a->refmod_path : a->file_path;
            uintmax_t sz = 0;
            if (!is_non_empty_file(p, &sz)) {
                std::error_code ec;
                const bool exists = !p.empty() && fs::exists(directcut::utf8_to_path(p), ec);
                add_issue("error", exists ? "media_input_empty" : "media_input_missing",
                          slot_name + " 文件" + (exists ? "为空(0 字节): " : "缺失: ") + p,
                          required ? "请重新生成或重新导入该媒体文件" : "请检查本地资产路径");
                return false;
            }
            return true;
        };

        if (s.mode == ShotMode::I2VA) {
            if (!s.first_frame_asset_id.has_value() || s.first_frame_asset_id->empty()) {
                add_issue("error", "video_i2v_missing_first_frame",
                          "I2VA 模式缺少首帧参考图",
                          "请在素材库中选择一张图片点击「首帧」或改用 T2VA 模式");
            } else {
                verify_bound_asset(s.first_frame_asset_id, "首帧", true);
            }
        } else if (s.mode == ShotMode::FL2VA) {
            const bool has_ff = s.first_frame_asset_id.has_value() && !s.first_frame_asset_id->empty();
            const bool has_lf = s.last_frame_asset_id.has_value() && !s.last_frame_asset_id->empty();
            if (!has_ff || !has_lf) {
                add_issue("error", "video_flf_missing_frames",
                          std::string("FL2VA 首尾帧模式缺少") + (!has_ff && !has_lf ? "首帧与尾帧" : (!has_ff ? "首帧" : "尾帧")),
                          "请补齐首尾帧图片，或改用 I2VA（仅首帧）模式");
            }
            if (has_ff) verify_bound_asset(s.first_frame_asset_id, "首帧", true);
            if (has_lf) verify_bound_asset(s.last_frame_asset_id, "尾帧", true);
        } else if (s.mode == ShotMode::Ref2VA) {
            if (s.refs.empty()) {
                add_issue("error", "video_ref_missing_image",
                          "Ref2VA 多参考图模式未绑定任何参考图或 RefMod",
                          "请至少绑定 1 张角色/场景参考图（或 .safetensors RefMod）");
            }
        } else if (s.mode == ShotMode::Motion2VA) {
            if (s.motion_video_asset_id.has_value() && !s.motion_video_asset_id->empty()) {
                verify_bound_asset(s.motion_video_asset_id, "动作参考视频", true);
            } else if (s.motion_video_path.empty()) {
                add_issue("error", "video_motion_missing_video",
                          "Motion2VA 动作参考模式未指定驱动视频",
                          "请在导演参数栏选择本地参考动作视频 MP4");
            } else if (!is_non_empty_file(s.motion_video_path)) {
                add_issue("error", "media_input_missing",
                          "动作参考视频不存在或为空: " + s.motion_video_path,
                          "请重新选择有效的本地 MP4 参考视频");
            }
            if (s.first_frame_asset_id.has_value() && !s.first_frame_asset_id->empty()) {
                verify_bound_asset(s.first_frame_asset_id, "角色参考图", false);
            }
        } else if (s.mode == ShotMode::Image) {
            if (s.image_task == "edit" || s.image_task == "inpaint") {
                if (s.source_image_path.empty() || !is_non_empty_file(s.source_image_path)) {
                    add_issue("error", "image_i2i_missing_source",
                              "图像编辑/重绘模式缺少有效的原图文件",
                              "请选择待编辑原图或切换为 T2I 文生图");
                }
                if (s.image_task == "inpaint" && (s.mask_image_path.empty() || !is_non_empty_file(s.mask_image_path))) {
                    add_issue("error", "image_inpaint_missing_mask",
                              "局部重绘 (Inpaint) 模式缺少蒙版文件",
                              "请在画板中涂抹重绘区域蒙版");
                }
            }
        } else if (s.mode == ShotMode::UpscaleOnly) {
            const bool has_take = (s.resolved_take() != nullptr && is_non_empty_file(s.resolved_take()->output_path));
            const bool has_ff = verify_bound_asset(s.first_frame_asset_id, "超分源媒体", false);
            if (!has_take && !has_ff) {
                add_issue("error", "video_upscale_missing_video",
                          "UpscaleOnly 模式缺少有效源媒体或已完成 Take",
                          "请先绑定源资产或生成上一版 Take");
            }
        }

        // Check visual refs conflict on I2VA / FL2VA & verify ref asset health
        int visual_ref_count = 0;
        for (const auto& b : s.refs) {
            const auto* a = project.find_asset(b.asset_id);
            if (!a) {
                add_issue("error", "media_input_missing",
                          "参考槽位引用了不存在的资产: " + b.asset_id,
                          "请清理失效引用");
                continue;
            }
            if (a->kind != AssetKind::Audio) ++visual_ref_count;
            const std::string p = (a->kind == AssetKind::RefMod && a->refmod_path.has_value() && !a->refmod_path->empty())
                ? *a->refmod_path : a->file_path;
            if (!is_non_empty_file(p)) {
                add_issue("error", "media_input_missing",
                          "参考资产文件缺失或为空: " + p,
                          "请重新导入或生成该参考资产");
            }
        }
        if ((s.mode == ShotMode::I2VA || s.mode == ShotMode::FL2VA) && visual_ref_count > 0) {
            add_issue("warning", "video_frame_reference_conflict",
                      "I2VA / FL2VA 首尾帧模式下混绑了额外视觉参考，Tela 会以首尾帧为主导",
                      "如需纯多图一致性融合，建议切换为 Ref2VA 模式");
        }

        // 4) Continuity contract
        if (!s.cut_to_next.empty()) {
            if (!next) {
                add_issue("warning", "continuity_unmatched",
                          "末尾镜头配置了 cutToNext 连戏指令但后方已无下一镜",
                          "请清空末尾镜头的 cutToNext 或在其后补充镜头");
            } else if (!can_connect_continuity(s, *next)) {
                add_issue("warning", "continuity_unmatched",
                          "当前镜头与下一镜 (" + next->code + ") 的 sceneTag 或类型无法连戏",
                          "请将相邻同场镜头的 sceneTag 设为一致，且确认两者均为视频镜头");
            }
        }

        // 5) Input fingerprint & reuse check
        row.input_fingerprint = compute_shot_input_fingerprint(s, tier, project.assets, prev, next);
        if (const auto* rt = find_reusable_take(s, tier, row.input_fingerprint)) {
            row.reusable_take_id = rt->id;
        }

        bool has_err = false;
        bool has_warn = false;
        for (const auto& iss : row.issues) {
            if (iss.severity == "error") has_err = true;
            else if (iss.severity == "warning") has_warn = true;
        }

        if (has_err) {
            row.status = "blocked";
            ++rep.blocked_shots;
        } else if (!row.reusable_take_id.empty()) {
            row.status = "reuse";
            ++rep.reusable_shots;
            if (has_warn) ++rep.warning_shots;
        } else if (has_warn) {
            row.status = "warning";
            ++rep.warning_shots;
        } else {
            row.status = "ready";
            ++rep.ready_shots;
        }

        rep.shots.push_back(std::move(row));
    }

    rep.aspect_ratios.assign(ratios.begin(), ratios.end());
    if (ratios.size() > 1) {
        std::string list_s;
        for (size_t i = 0; i < rep.aspect_ratios.size(); ++i) {
            if (i > 0) list_s += ", ";
            list_s += rep.aspect_ratios[i];
        }
        rep.project_issues.push_back({
            "warning",
            "aspect_ratio_mixed",
            "",
            "",
            "工程内视频镜头混用了多种画面比例 (" + list_s + ")，粗剪或送入 DirectCut 时会产生黑边或裁切",
            "建议统一工程内主视频比例，或按成片渠道分工程管理"
        });
    }

    rep.ok = (rep.blocked_shots == 0);
    rep.total_duration_sec = std::round(rep.total_duration_sec * 100.0) / 100.0;
    return rep;
}

bool export_portable_studio_zip(
    const StudioProject& project,
    const std::string& zip_path,
    bool include_takes,
    std::string& out_error) {
    if (zip_path.empty()) {
        out_error = "Output .dstudio.zip path is empty.";
        return false;
    }
    std::error_code ec;
    const fs::path zp = fs::absolute(directcut::utf8_to_path(zip_path), ec);
    if (zp.has_parent_path()) {
        fs::create_directories(zp.parent_path(), ec);
    }

    const fs::path stage = fs::temp_directory_path(ec) / directcut::utf8_to_path("directstudio_pack_" + directcut::generate_uuid());
    fs::create_directories(stage / "assets", ec);
    if (include_takes) fs::create_directories(stage / "renders", ec);

    StudioProject copy = project;
    copy.sanitize();

    for (size_t i = 0; i < copy.assets.size(); ++i) {
        auto& a = copy.assets[i];
        if (!a.file_path.empty() && is_non_empty_file(a.file_path)) {
            const fs::path src = directcut::utf8_to_path(a.file_path);
            const std::string subdir = to_string(a.kind);
            fs::create_directories(stage / "assets" / subdir, ec);
            const std::string ext = directcut::path_to_utf8(src.extension());
            const std::string leaf = std::to_string(i + 1) + "_" + sanitize_zip_leaf(a.name, "asset") + ext;
            const fs::path dst = stage / "assets" / subdir / directcut::utf8_to_path(leaf);
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
            if (!ec) {
                a.relative_path = "assets/" + subdir + "/" + leaf;
                a.file_path = directcut::path_to_utf8(dst);
            }
            ec.clear();
        }
        if (a.refmod_path.has_value() && !a.refmod_path->empty() && is_non_empty_file(*a.refmod_path)) {
            const fs::path src = directcut::utf8_to_path(*a.refmod_path);
            fs::create_directories(stage / "assets" / "refmod", ec);
            const std::string leaf = std::to_string(i + 1) + "_" + sanitize_zip_leaf(src.filename().string(), "refmod.safetensors");
            const fs::path dst = stage / "assets" / "refmod" / directcut::utf8_to_path(leaf);
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
            if (!ec) {
                a.refmod_path = directcut::path_to_utf8(dst);
            }
            ec.clear();
        }
    }

    for (auto& s : copy.shots) {
        if (!include_takes) {
            s.takes.clear();
            s.active_take_id.reset();
            continue;
        }
        for (size_t ti = 0; ti < s.takes.size(); ++ti) {
            auto& tk = s.takes[ti];
            if (!tk.output_path.empty() && is_non_empty_file(tk.output_path)) {
                const fs::path src = directcut::utf8_to_path(tk.output_path);
                const std::string leaf = sanitize_zip_leaf(s.code, "S") + "_" + std::to_string(ti + 1) + directcut::path_to_utf8(src.extension());
                const fs::path dst = stage / "renders" / directcut::utf8_to_path(leaf);
                fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
                if (!ec) {
                    tk.extra_fields["relativeOutputPath"] = "renders/" + leaf;
                }
                ec.clear();
            }
        }
    }

    const fs::path manifest_path = stage / "project.dstudio";
    copy.stamp_relative_paths(directcut::path_to_utf8(stage));
    save_studio_file(directcut::path_to_utf8(manifest_path), copy);

    if (fs::exists(zp, ec)) {
        fs::remove(zp, ec);
        ec.clear();
    }

    const ProcessRunResult rr = run_external_process(
        "tar",
        {"-a", "-c", "-f", directcut::path_to_utf8(zp), "-C", directcut::path_to_utf8(stage), "."},
        {},
        {},
        120);

    fs::remove_all(stage, ec);

    if (rr.exit_code != 0 || !is_non_empty_file(directcut::path_to_utf8(zp))) {
        out_error = "tar archive failed: " + (rr.error.empty() ? rr.output : rr.error);
        return false;
    }
    return true;
}

bool import_portable_studio_zip(
    const std::string& zip_path,
    const std::string& extract_dir,
    StudioProject& out_project,
    std::string& out_dstudio_path,
    std::string& out_error) {
    if (!is_non_empty_file(zip_path)) {
        out_error = "Archive file not found or empty: " + zip_path;
        return false;
    }

    // Reject path traversal entries before extracting
    const ProcessRunResult ls = run_external_process("tar", {"-t", "-f", zip_path}, {}, {}, 30);
    if (ls.exit_code != 0) {
        out_error = "Cannot inspect archive: " + (ls.error.empty() ? ls.output : ls.error);
        return false;
    }
    std::istringstream iss(ls.output);
    std::string line;
    while (std::getline(iss, line)) {
        const std::string clean = trim_copy(line);
        if (clean.empty()) continue;
        if (clean.find("..") != std::string::npos || clean.front() == '/' || clean.front() == '\\' ||
            (clean.size() >= 2 && clean[1] == ':')) {
            out_error = "Unsafe path entry inside archive: " + clean;
            return false;
        }
    }

    std::error_code ec;
    const fs::path target_dir = directcut::utf8_to_path(extract_dir);
    fs::create_directories(target_dir, ec);

    const ProcessRunResult ex = run_external_process("tar", {"-x", "-f", zip_path, "-C", extract_dir}, {}, {}, 120);
    if (ex.exit_code != 0) {
        out_error = "Archive extraction failed: " + (ex.error.empty() ? ex.output : ex.error);
        return false;
    }

    fs::path found_manifest = target_dir / "project.dstudio";
    if (!fs::exists(found_manifest, ec)) {
        ec.clear();
        for (const auto& ent : fs::recursive_directory_iterator(target_dir, ec)) {
            if (ent.is_regular_file() && ent.path().extension() == ".dstudio") {
                found_manifest = ent.path();
                break;
            }
        }
    }
    if (!fs::exists(found_manifest, ec)) {
        out_error = "Archive does not contain a .dstudio manifest file.";
        return false;
    }

    try {
        out_dstudio_path = directcut::path_to_utf8(found_manifest);
        out_project = load_studio_file(out_dstudio_path);
        const fs::path base = found_manifest.parent_path();
        for (auto& a : out_project.assets) {
            if (a.kind == AssetKind::RefMod) {
                const std::string fname = a.refmod_path.has_value()
                    ? directcut::path_to_utf8(directcut::utf8_to_path(*a.refmod_path).filename()) : "";
                if (!fname.empty()) {
                    const fs::path cand = base / "assets" / "refmod" / directcut::utf8_to_path(fname);
                    if (fs::exists(cand, ec)) a.refmod_path = directcut::path_to_utf8(cand);
                    ec.clear();
                }
            }
        }
        for (auto& s : out_project.shots) {
            for (auto& tk : s.takes) {
                if (tk.extra_fields.contains("relativeOutputPath") && tk.extra_fields.at("relativeOutputPath").is_string()) {
                    const fs::path cand = base / directcut::utf8_to_path(tk.extra_fields.at("relativeOutputPath").get<std::string>());
                    if (fs::exists(cand, ec)) {
                        tk.output_path = directcut::path_to_utf8(cand);
                    }
                    ec.clear();
                }
            }
        }
        out_project.sanitize();
        return true;
    } catch (const std::exception& e) {
        out_error = e.what();
        return false;
    }
}

} // namespace directstudio
