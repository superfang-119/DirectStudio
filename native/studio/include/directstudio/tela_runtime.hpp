// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "directstudio/kitty_preview.hpp"
#include "directstudio/studio_types.hpp"

namespace directstudio {

struct DiscoveredModelInfo {
    std::string name;
    std::string path;
    std::string source;
    std::string family;
    double size_mb = 0.0;
    bool can_image = false;
    bool can_video = false;
};

struct TelaHardwareInfo {
    bool ok = false;
    std::string gpu_name;
    int total_vram_mib = 0;
    int free_vram_mib = 0;
    int sm_arch = 0;
    std::string tela_version;
    std::vector<std::string> missing_components;
    std::vector<DiscoveredModelInfo> discovered_checkpoints;
    std::vector<DiscoveredModelInfo> discovered_loras;
    std::string raw_json;
    std::string error;
};

struct ExecutionPlan {
    std::string mode = "low_vram_serial_budget"; // high_vram_split_workers | balanced_split | low_vram_serial_budget
    std::string recommended_vram_budget = "auto";
    bool allow_concurrent_serve_and_upscale = false;
    bool allow_pixel_upscaler_in_serve = false; // always false on >=24GB to avoid base model deload
    std::string rationale;
};

struct TelaPerfStats {
    std::string load_s;
    std::string enc_s;
    std::string dit_s;
    std::string vae_s;
    std::string total_s;
    std::string peak_vram;
    std::string streamed_blocks;
    bool deload_detected = false;
    std::string raw_line;
};

struct ProcessRunResult {
    int exit_code = -1;
    bool timed_out = false;
    bool cancelled = false;
    double wall_sec = 0.0;
    std::string output;
    TelaPerfStats perf;
    std::string error;
};

struct HttpResponse {
    int status_code = 0;
    std::string body;
    std::string error;
    bool ok() const { return error.empty() && status_code >= 200 && status_code < 300; }
};

struct ServeWorkerStatus {
    std::string worker_id;
    std::string model_label;
    int port = 0;
    bool running = false;
    bool ready = false;
    std::string log_path;
};

struct RenderJobRecord {
    std::string job_id;
    std::string shot_id;
    std::string label;
    QualityTier tier = QualityTier::Draft;
    JobStatus status = JobStatus::Queued;
    std::string output_path;
    std::string log_path;
    double wall_sec = 0.0;
    std::string input_fingerprint;
    std::string error;
    TelaPerfStats perf;
};

struct MediaProbeInfo {
    bool ok = false;
    int width = 0;
    int height = 0;
    int nb_frames = 0;
    double fps = 0.0;
    double duration_sec = 0.0;
    bool has_audio = false;
    int audio_sr = 0;
    double av_drift_ms = 0.0;
    bool decode_xerror_ok = true;
    std::string codec_name;
    std::string error;
};

/// Locates `tela.exe` from explicit config, `DIRECTSTUDIO_TELA_EXE`, default path, or PATH.
std::string resolve_tela_executable(const std::string& preferred = {});

/// Locates bundled or system `ffmpeg.exe` / `ffprobe.exe`.
std::string resolve_ffmpeg_executable();
std::string resolve_ffprobe_executable();

/// Executes an arbitrary external CLI safely inside a Windows JobObject.
ProcessRunResult run_external_process(
    const std::string& exe_path,
    const std::vector<std::string>& args,
    const std::map<std::string, std::string>& env_overrides = {},
    const std::string& log_path = {},
    int timeout_sec = 180,
    const std::atomic<bool>* cancel_flag = nullptr);

/// Probes a video/image/audio file via `ffprobe` (and optional `ffmpeg -xerror` full decode verification).
MediaProbeInfo probe_media_file(const std::string& path, bool run_xerror_check = false);

/// Plans high-VRAM split vs low-VRAM streaming execution based on hardware telemetry.
ExecutionPlan plan_execution(const TelaHardwareInfo& hw);

/// Parses `[tela:perf]` and `upscaler deloaded` markers from Tela log output.
TelaPerfStats parse_tela_perf(const std::string& text);

/// WinHTTP GET / POST helpers for local `127.0.0.1` servers (`tela serve` and DirectCut MCP).
HttpResponse http_get(const std::string& url, const std::map<std::string, std::string>& headers = {}, int timeout_ms = 5000);
HttpResponse http_post_json(const std::string& url, const nlohmann::json& body, const std::map<std::string, std::string>& headers = {}, int timeout_ms = 120000);

class TelaRuntime {
public:
    explicit TelaRuntime(TelaConfig config = {});
    ~TelaRuntime();

    TelaRuntime(const TelaRuntime&) = delete;
    TelaRuntime& operator=(const TelaRuntime&) = delete;

    void set_config(TelaConfig cfg);
    const TelaConfig& config() const { return config_; }

    /// Runs `tela doctor --json` and parses GPU/VRAM telemetry (with 30s TTL cache unless force_refresh).
    TelaHardwareInfo run_doctor(bool force_refresh = false) const;

    /// Finds a running & healthy resident `tela serve` worker by preset label ('ideogram' | 'h3_fl2va').
    std::optional<std::pair<ServeWorkerStatus, std::string>> find_ready_worker(const std::string& model_label) const;

    /// Routes eligible still image generation through resident `tela serve` (`/v1/images/generations`), returning false for graceful CLI fallback.
    bool try_render_image_via_serve(
        const StudioShot& shot,
        const std::string& output_path,
        ProcessRunResult& out_res,
        std::string& out_worker_id) const;

    /// Routes eligible Draft video generation (T2VA/I2VA) through resident `tela serve` (`/v1/videos`), returning false for graceful CLI fallback.
    bool try_render_video_via_serve(
        const StudioShot& shot,
        QualityTier tier,
        const std::vector<StudioAsset>& assets,
        const std::string& compiled_prompt,
        const std::string& output_path,
        ProcessRunResult& out_res,
        std::string& out_worker_id,
        const std::atomic<bool>* cancel_flag = nullptr) const;

    /// Executes `tela render ...` synchronously in a Windows JobObject-managed process.
    ProcessRunResult run_render_cli(
        const std::vector<std::string>& args,
        const std::string& log_path = {},
        int timeout_sec = 420,
        const std::atomic<bool>* cancel_flag = nullptr) const;

    /// Manages persistent `tela serve` workers (`deload`-safe split pool).
    bool start_serve_worker(
        const std::string& worker_id,
        const std::string& model_label,
        int port,
        const std::vector<std::string>& serve_args,
        const std::string& api_key,
        const std::string& log_path,
        std::string& out_error);

    bool stop_serve_worker(const std::string& worker_id);
    void stop_all_workers();
    std::vector<ServeWorkerStatus> list_workers() const;

    /// Returns latest parsed inline Kitty/HUD preview telemetry from active/last render.
    LivePreviewSnapshot live_preview() const;

private:
    struct WorkerEntry;

    std::map<std::string, std::string> build_child_env() const;

    TelaConfig config_;
    mutable std::mutex mu_;
    std::map<std::string, std::unique_ptr<WorkerEntry>> workers_;
    mutable std::mutex preview_mu_;
    mutable LivePreviewSnapshot live_preview_;
    mutable std::mutex doctor_mu_;
    mutable std::optional<TelaHardwareInfo> cached_doctor_;
    mutable std::chrono::steady_clock::time_point cached_doctor_at_{};
};

class RenderJobQueue {
public:
    using CompletionCallback = std::function<void(const RenderJobRecord&)>;
    using FastExecutor = std::function<bool(ProcessRunResult&, const std::atomic<bool>*)>;

    explicit RenderJobQueue(TelaRuntime& runtime);
    ~RenderJobQueue();

    void set_on_complete(CompletionCallback cb);

    std::string enqueue_cli_job(
        const std::string& shot_id,
        const std::string& label,
        QualityTier tier,
        const std::vector<std::string>& render_args,
        const std::string& output_path,
        const std::string& log_path,
        std::string input_fingerprint = {},
        FastExecutor fast_executor = nullptr);

    bool cancel_job(const std::string& job_id);
    std::optional<RenderJobRecord> get_job(const std::string& job_id) const;
    std::vector<RenderJobRecord> list_jobs() const;
    void wait_all();

private:
    struct PendingJob;
    void worker_loop();

    TelaRuntime& runtime_;
    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::vector<std::shared_ptr<PendingJob>> queue_;
    std::vector<std::shared_ptr<PendingJob>> all_jobs_;
    bool stopping_ = false;
    CompletionCallback on_complete_;
    std::thread worker_;
};

} // namespace directstudio
