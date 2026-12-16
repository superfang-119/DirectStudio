// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "directstudio/studio_types.hpp"

namespace directstudio {

struct AuditIssue {
    std::string severity;   // "error" | "warning"
    std::string code;       // e.g. video_flf_missing_frames, media_input_missing, aspect_ratio_mixed
    std::string shot_id;
    std::string shot_code;
    std::string message;
    std::string suggestion;
};

struct ShotAuditRow {
    std::string shot_id;
    std::string shot_code;
    std::string title;
    std::string mode;
    std::string status; // "reuse" | "ready" | "warning" | "blocked"
    std::string input_fingerprint;
    std::string reusable_take_id;
    double duration_sec = 0.0;
    std::vector<AuditIssue> issues;
};

struct ProjectAuditReport {
    bool ok = true; // true when blocked_shots == 0 and no error-severity project issues
    std::string tier = "draft";
    int total_shots = 0;
    int reusable_shots = 0;
    int ready_shots = 0;
    int warning_shots = 0;
    int blocked_shots = 0;
    double total_duration_sec = 0.0;
    std::vector<std::string> aspect_ratios;
    std::vector<AuditIssue> project_issues;
    std::vector<ShotAuditRow> shots;
};

nlohmann::json to_json(const AuditIssue& iss);
nlohmann::json to_json(const ShotAuditRow& row);
nlohmann::json to_json(const ProjectAuditReport& rep);

/// Pure C++20 SHA-256 hex digest (64 lowercase hex chars).
std::string sha256_hex(std::string_view data);

/// Computes deterministic content digest for a UTF-8 file path (returns empty string if unreadable).
std::string sha256_file_hex(const std::string& utf8_path);

/// Checks whether adjacent shots satisfy cross-shot continuity pairing rules.
bool can_connect_continuity(const StudioShot& curr, const StudioShot& next);

/// Compiles final shot prompt with bidirectional `cutToNext` cues from adjacent shots.
std::string compile_shot_prompt_with_continuity(
    const StudioShot& shot,
    const StudioShot* prev_shot,
    const StudioShot* next_shot);

/// Computes deterministic 24-hex input fingerprint covering prompt/continuity, params, and input file SHA-256.
std::string compute_shot_input_fingerprint(
    const StudioShot& shot,
    QualityTier tier,
    const std::vector<StudioAsset>& assets,
    const StudioShot* prev_shot = nullptr,
    const StudioShot* next_shot = nullptr);

/// Returns a completed non-empty take matching `tier` and `expected_fp`, or nullptr.
const ShotTake* find_reusable_take(
    const StudioShot& shot,
    QualityTier tier,
    const std::string& expected_fp);

/// Runs 5-dimension Pre-Flight Audit across the entire project before spending GPU compute.
ProjectAuditReport audit_studio_project(
    const StudioProject& project,
    QualityTier tier = QualityTier::Draft);

/// Exports a self-contained portable `.dstudio.zip` archive bundling referenced assets (and optional takes).
bool export_portable_studio_zip(
    const StudioProject& project,
    const std::string& zip_path,
    bool include_takes,
    std::string& out_error);

/// Imports a portable `.dstudio.zip` archive into `extract_dir` and restores resolved paths.
bool import_portable_studio_zip(
    const std::string& zip_path,
    const std::string& extract_dir,
    StudioProject& out_project,
    std::string& out_dstudio_path,
    std::string& out_error);

} // namespace directstudio
