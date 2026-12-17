// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/studio_mcp_engine.hpp"
#include "directstudio/kitty_preview.hpp"
#include "directstudio/prompt_compiler.hpp"
#include "directstudio/studio_audit.hpp"
#include "directstudio/studio_templates.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <stdexcept>

#include "directcut/room_io.hpp"

namespace fs = std::filesystem;

namespace directstudio {

StudioMcpEngine::StudioMcpEngine(std::string workspace_dir)
    : model_(StudioProject::make_default()),
      runtime_(model_.project().tela_config),
      job_queue_(runtime_),
      workspace_dir_(std::move(workspace_dir)),
      ui_state_({
          {"viewMode", "storyboard"},
          {"selectedShotId", ""},
          {"selectedAssetId", ""},
          {"leftTakeId", ""},
          {"rightTakeId", ""}
      }) {
    if (workspace_dir_.empty()) {
        workspace_dir_ = directcut::path_to_utf8(fs::temp_directory_path() / "directstudio_workspace");
    }
    std::error_code ec;
    fs::create_directories(directcut::utf8_to_path(workspace_dir_), ec);

    job_queue_.set_on_complete([this](const RenderJobRecord& rec) {
        this->on_render_job_completed(rec);
    });
}

StudioMcpEngine::~StudioMcpEngine() {
    job_queue_.wait_all();
    runtime_.stop_all_workers();
}

nlohmann::json StudioMcpEngine::tool_ok(const nlohmann::json& payload) {
    return {
        {"content", nlohmann::json::array({
            {{"type", "text"}, {"text", payload.dump(2)}}
        })},
        {"isError", false}
    };
}

nlohmann::json StudioMcpEngine::tool_ok_with_image(
    const nlohmann::json& payload,
    const std::string& base64_data,
    const std::string& mime_type) {
    nlohmann::json content = nlohmann::json::array({
        {{"type", "text"}, {"text", payload.dump(2)}}
    });
    if (!base64_data.empty()) {
        content.push_back({
            {"type", "image"},
            {"data", base64_data},
            {"mimeType", mime_type}
        });
    }
    return {
        {"content", std::move(content)},
        {"isError", false}
    };
}

nlohmann::json StudioMcpEngine::tool_error(const std::string& message) {
    return {
        {"content", nlohmann::json::array({
            {{"type", "text"}, {"text", nlohmann::json({{"error", message}}).dump()}}
        })},
        {"isError", true}
    };
}

void StudioMcpEngine::set_workspace_dir(const std::string& dir) {
    std::lock_guard<std::mutex> lk(mu_);
    workspace_dir_ = dir;
    if (!workspace_dir_.empty()) {
        std::error_code ec;
        fs::create_directories(directcut::utf8_to_path(workspace_dir_), ec);
    }
}

std::string StudioMcpEngine::workspace_dir() const {
    std::lock_guard<std::mutex> lk(mu_);
    return workspace_dir_;
}

StudioProject StudioMcpEngine::snapshot_project() const {
    std::lock_guard<std::mutex> lk(mu_);
    return model_.project();
}

nlohmann::json StudioMcpEngine::ui_state() const {
    std::lock_guard<std::mutex> lk(mu_);
    return ui_state_;
}

std::string StudioMcpEngine::resolve_work_path(const std::string& maybe_rel, const std::string& default_subdir) const {
    if (!maybe_rel.empty()) {
        const fs::path p = directcut::utf8_to_path(maybe_rel);
        if (p.is_absolute()) return maybe_rel;
        return directcut::path_to_utf8(directcut::utf8_to_path(workspace_dir_) / p);
    }
    return directcut::path_to_utf8(directcut::utf8_to_path(workspace_dir_) / default_subdir);
}

StudioMcpEngine::DispatchResult StudioMcpEngine::handle_jsonrpc(const nlohmann::json& req) {
    DispatchResult res;
    if (!req.is_object()) {
        res.response = {
            {"jsonrpc", "2.0"},
            {"id", nullptr},
            {"error", {{"code", -32600}, {"message", "Invalid Request: expected JSON object"}}}
        };
        return res;
    }

    const bool has_id = req.contains("id") && !req.at("id").is_null();
    const nlohmann::json id = has_id ? req.at("id") : nlohmann::json(nullptr);
    const std::string method = req.value("method", "");

    if (method == "notifications/initialized" || method == "notifications/cancelled") {
        res.is_notification = true;
        return res;
    }

    if (method == "initialize") {
        res.response = {
            {"jsonrpc", "2.0"},
            {"id", id},
            {"result", {
                {"protocolVersion", "2025-03-26"},
                {"capabilities", {
                    {"tools", nlohmann::json::object()},
                    {"resources", {{"subscribe", false}, {"listChanged", false}}}
                }},
                {"serverInfo", {{"name", "directstudio"}, {"version", "1.0.0"}}},
                {"instructions", instructions()}
            }}
        };
        return res;
    }

    if (method == "ping") {
        res.response = {{"jsonrpc", "2.0"}, {"id", id}, {"result", nlohmann::json::object()}};
        return res;
    }

    if (method == "resources/list") {
        res.response = {
            {"jsonrpc", "2.0"},
            {"id", id},
            {"result", {{"resources", all_resource_descriptors()}}}
        };
        return res;
    }

    if (method == "resources/read") {
        const std::string uri = (req.contains("params") && req.at("params").is_object())
            ? req.at("params").value("uri", "")
            : std::string();
        if (uri.empty()) {
            res.response = {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"error", {{"code", -32602}, {"message", "Missing uri in resources/read params"}}}
            };
            return res;
        }
        const nlohmann::json contents = read_resource(uri);
        if (contents.is_null()) {
            res.response = {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"error", {{"code", -32002}, {"message", "Resource not found: " + uri}}}
            };
            return res;
        }
        res.response = {
            {"jsonrpc", "2.0"},
            {"id", id},
            {"result", {{"contents", nlohmann::json::array({contents})}}}
        };
        return res;
    }

    if (method == "tools/list") {
        res.response = {
            {"jsonrpc", "2.0"},
            {"id", id},
            {"result", {{"tools", all_tool_schemas()}}}
        };
        return res;
    }

    if (method == "tools/call") {
        if (!req.contains("params") || !req.at("params").is_object()) {
            res.response = {
                {"jsonrpc", "2.0"},
                {"id", id},
                {"error", {{"code", -32602}, {"message", "Missing params object for tools/call"}}}
            };
            return res;
        }
        const auto& params = req.at("params");
        const std::string tname = params.value("name", "");
        const nlohmann::json targs = (params.contains("arguments") && params.at("arguments").is_object())
            ? params.at("arguments")
            : nlohmann::json::object();

        res.response = {
            {"jsonrpc", "2.0"},
            {"id", id},
            {"result", call_tool(tname, targs)}
        };
        return res;
    }

    if (!has_id) {
        res.is_notification = true;
        return res;
    }
    res.response = {
        {"jsonrpc", "2.0"},
        {"id", id},
        {"error", {{"code", -32601}, {"message", "Method not found: " + method}}}
    };
    return res;
}

nlohmann::json StudioMcpEngine::call_tool(const std::string& name, const nlohmann::json& args) {
    if (name.empty()) return tool_error("Tool name cannot be empty");
    try {
        if (auto out = dispatch_core_tool(name, args); out.has_value()) {
            return *out;
        }
        if (auto out = dispatch_byoa_tool(name, args); out.has_value()) {
            return *out;
        }
        if (auto out = dispatch_render_qa_tool(name, args); out.has_value()) {
            return *out;
        }
        return tool_error("Unknown DirectStudio MCP tool: " + name);
    } catch (const std::exception& e) {
        return tool_error(e.what());
    }
}

std::optional<nlohmann::json> StudioMcpEngine::dispatch_core_tool(const std::string& name, const nlohmann::json& args) {
    // 1. Project Management (4 of 6)
    if (name == "get_studio_state") {
        std::lock_guard<std::mutex> lk(mu_);
        const auto jobs = job_queue_.list_jobs();
        int running = 0, queued = 0, completed = 0, failed = 0;
        for (const auto& j : jobs) {
            if (j.status == JobStatus::Running) ++running;
            else if (j.status == JobStatus::Queued) ++queued;
            else if (j.status == JobStatus::Completed) ++completed;
            else if (j.status == JobStatus::Failed) ++failed;
        }
        const auto& tcfg = model_.project().tela_config;
        nlohmann::json tpl_arr = nlohmann::json::array();
        for (const auto& tp : list_studio_templates()) tpl_arr.push_back(to_json(tp));
        return tool_ok({
            {"workspaceDir", workspace_dir_},
            {"projectFilePath", model_.project_file_path()},
            {"canUndo", model_.can_undo()},
            {"canRedo", model_.can_redo()},
            {"undoDepth", model_.undo_depth()},
            {"uiState", ui_state_},
            {"availableTemplates", tpl_arr},
            {"previewConfig", {
                {"previewMode", tcfg.preview_mode},
                {"previewProto", tcfg.preview_proto},
                {"previewScale", tcfg.preview_scale},
                {"terminalKittySupported", detect_kitty_terminal_support()}
            }},
            {"jobSummary", {{"running", running}, {"queued", queued}, {"completed", completed}, {"failed", failed}}},
            {"project", to_json(model_.project())}
        });
    }

    if (name == "new_studio_project") {
        std::lock_guard<std::mutex> lk(mu_);
        if (args.contains("workspaceDir") && args.at("workspaceDir").is_string() && !args.at("workspaceDir").get<std::string>().empty()) {
            workspace_dir_ = args.at("workspaceDir").get<std::string>();
            std::error_code ec;
            fs::create_directories(directcut::utf8_to_path(workspace_dir_), ec);
        }
        const std::string tpl_id = args.value("templateId", "");
        const std::string req_name = args.value("name", "");
        StudioProject p;
        if (!tpl_id.empty()) {
            auto tpl_proj = instantiate_studio_template(tpl_id, req_name);
            if (!tpl_proj.has_value()) {
                return tool_error("Unknown templateId: " + tpl_id);
            }
            p = std::move(*tpl_proj);
        } else {
            p = StudioProject::make_default(req_name.empty() ? "Untitled DirectStudio" : req_name);
        }
        if (args.contains("width") && args.at("width").is_number_integer()) p.target_width = args.at("width").get<int>();
        if (args.contains("height") && args.at("height").is_number_integer()) p.target_height = args.at("height").get<int>();
        if (args.contains("fps") && args.at("fps").is_number()) p.target_fps = args.at("fps").get<double>();
        p.tela_config.output_dir = resolve_work_path("", "outputs");
        p.sanitize();
        const std::string path = args.value("projectPath", "");
        model_.reset(p, path);
        runtime_.set_config(model_.project().tela_config);
        if (!path.empty()) {
            save_studio_file(path, model_.project());
        }
        return tool_ok({
            {"ok", true},
            {"projectId", p.id},
            {"name", p.name},
            {"templateId", tpl_id},
            {"shotCount", p.shots.size()},
            {"projectPath", path},
            {"workspaceDir", workspace_dir_}
        });
    }

    if (name == "open_studio_project") {
        const std::string path = args.value("path", "");
        if (path.empty()) return tool_error("open_studio_project requires 'path'");
        std::string low = path;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const bool is_zip = (low.size() >= 4 && low.compare(low.size() - 4, 4, ".zip") == 0);
        if (is_zip) {
            std::string ex_dir;
            {
                std::lock_guard<std::mutex> lk(mu_);
                const std::string req_ex = args.value("extractDir", "");
                ex_dir = req_ex.empty()
                    ? resolve_work_path("imported_" + directcut::generate_uuid().substr(0, 8), "imports")
                    : resolve_work_path(req_ex, "imports");
            }
            StudioProject loaded;
            std::string dstudio_path;
            std::string err;
            if (!import_portable_studio_zip(path, ex_dir, loaded, dstudio_path, err)) {
                return tool_error("Failed to import .dstudio.zip: " + err);
            }
            std::lock_guard<std::mutex> lk(mu_);
            model_.reset(loaded, dstudio_path);
            runtime_.set_config(model_.project().tela_config);
            return tool_ok({
                {"ok", true},
                {"importedFromZip", true},
                {"zipPath", path},
                {"extractedDir", ex_dir},
                {"path", dstudio_path},
                {"name", loaded.name},
                {"assetCount", loaded.assets.size()},
                {"shotCount", loaded.shots.size()}
            });
        }
        StudioProject loaded = load_studio_file(path);
        std::lock_guard<std::mutex> lk(mu_);
        model_.reset(loaded, path);
        runtime_.set_config(model_.project().tela_config);
        return tool_ok({
            {"ok", true},
            {"path", path},
            {"name", loaded.name},
            {"assetCount", loaded.assets.size()},
            {"shotCount", loaded.shots.size()}
        });
    }

    if (name == "save_studio_project") {
        std::lock_guard<std::mutex> lk(mu_);
        std::string path = args.value("path", "");
        const bool req_bundle = args.value("bundle", false);
        const bool include_takes = args.value("includeTakes", true);
        std::string low = path;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const bool is_zip = req_bundle || (low.size() >= 4 && low.compare(low.size() - 4, 4, ".zip") == 0);
        if (is_zip) {
            if (path.empty()) {
                path = resolve_work_path("project.dstudio.zip", "");
            } else if (low.size() < 4 || low.compare(low.size() - 4, 4, ".zip") != 0) {
                path += ".zip";
            }
            std::string err;
            if (!export_portable_studio_zip(model_.project(), path, include_takes, err)) {
                return tool_error("Failed to export portable .dstudio.zip: " + err);
            }
            return tool_ok({{"ok", true}, {"bundledZip", true}, {"includeTakes", include_takes}, {"path", path}});
        }
        if (path.empty()) path = model_.project_file_path();
        if (path.empty()) {
            path = resolve_work_path("project.dstudio", "");
        }
        save_studio_file(path, model_.project());
        model_.set_project_file_path(path);
        return tool_ok({{"ok", true}, {"path", path}});
    }

    // 2. Three-Card Assets (non-Tela CRUD: 4 of 7)
    if (name == "list_assets") {
        std::lock_guard<std::mutex> lk(mu_);
        const std::string kind_filter = args.value("kind", "");
        std::optional<AssetKind> kf;
        if (!kind_filter.empty()) kf = parse_asset_kind(kind_filter);
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& a : model_.project().assets) {
            if (!kf.has_value() || a.kind == *kf) arr.push_back(to_json(a));
        }
        return tool_ok({{"assets", arr}, {"count", arr.size()}});
    }

    if (name == "import_asset") {
        const std::string path = args.value("path", "");
        const std::string kind_s = args.value("kind", "character");
        if (path.empty()) return tool_error("import_asset requires 'path'");
        std::error_code ec;
        if (!fs::exists(directcut::utf8_to_path(path), ec)) {
            return tool_error("File not found: " + path);
        }
        const auto ak = parse_asset_kind(kind_s);
        if (!ak.has_value()) return tool_error("Invalid asset kind: " + kind_s);

        const MediaProbeInfo pb = (*ak == AssetKind::RefMod) ? MediaProbeInfo{} : probe_media_file(path, false);

        StudioAsset a;
        a.kind = *ak;
        a.file_path = path;
        if (*ak == AssetKind::RefMod) a.refmod_path = path;
        a.name = args.value("name", directcut::path_to_utf8(directcut::utf8_to_path(path).filename()));
        a.prompt = args.value("prompt", "");
        if (args.contains("tags") && args.at("tags").is_array()) {
            a.tags = args.at("tags").get<std::vector<std::string>>();
        }
        if (pb.ok) {
            a.width = pb.width;
            a.height = pb.height;
            a.duration = pb.duration_sec;
            a.has_audio = pb.has_audio;
        }
        std::lock_guard<std::mutex> lk(mu_);
        const std::string id = model_.add_asset(a);
        return tool_ok({{"ok", true}, {"assetId", id}, {"asset", to_json(*model_.project().find_asset(id))}});
    }

    if (name == "update_asset") {
        const std::string id = args.value("assetId", "");
        const nlohmann::json patch = args.contains("patch") ? args.at("patch") : nlohmann::json::object();
        std::lock_guard<std::mutex> lk(mu_);
        if (!model_.update_asset(id, patch)) {
            return tool_error("Asset not found or invalid patch: " + id);
        }
        return tool_ok({{"ok", true}, {"asset", to_json(*model_.project().find_asset(id))}});
    }

    if (name == "delete_asset") {
        const std::string id = args.value("assetId", "");
        std::lock_guard<std::mutex> lk(mu_);
        if (!model_.delete_asset(id)) {
            return tool_error("Asset not found: " + id);
        }
        return tool_ok({{"ok", true}, {"deletedAssetId", id}});
    }

    // 3. Storyboard & Takes (8 of 8)
    if (name == "list_shots") {
        std::lock_guard<std::mutex> lk(mu_);
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& s : model_.project().shots) arr.push_back(to_json(s));
        return tool_ok({{"shots", arr}, {"count", arr.size()}});
    }

    if (name == "add_shot") {
        StudioShot s;
        s.title = args.value("title", "Untitled Shot");
        s.code = args.value("code", "");
        if (args.contains("mode") && args.at("mode").is_string()) {
            if (auto m = parse_shot_mode(args.at("mode").get<std::string>())) s.mode = *m;
            else return tool_error("Invalid mode: " + args.at("mode").get<std::string>());
        }
        if (args.contains("preferredTier") && args.at("preferredTier").is_string()) {
            if (auto q = parse_quality_tier(args.at("preferredTier").get<std::string>())) s.preferred_tier = *q;
            else return tool_error("Invalid preferredTier: " + args.at("preferredTier").get<std::string>());
        }
        s.prompt = args.value("prompt", "");
        s.speaker = args.value("speaker", "");
        s.dialogue = args.value("dialogue", "");
        if (args.contains("audioPrompt") && args.at("audioPrompt").is_string()) {
            s.audio_prompt = args.at("audioPrompt").get<std::string>();
        }
        if (args.contains("fps") && args.at("fps").is_number()) s.fps = args.at("fps").get<double>();
        if (args.contains("resolution") && args.at("resolution").is_string()) {
            s.video_resolution = args.at("resolution").get<std::string>();
        } else if (args.contains("videoResolution") && args.at("videoResolution").is_string()) {
            s.video_resolution = args.at("videoResolution").get<std::string>();
        }
        if (args.contains("aspectRatio") && args.at("aspectRatio").is_string()) {
            s.video_aspect_ratio = args.at("aspectRatio").get<std::string>();
        } else if (args.contains("videoAspectRatio") && args.at("videoAspectRatio").is_string()) {
            s.video_aspect_ratio = args.at("videoAspectRatio").get<std::string>();
        }
        const bool has_explicit_w = args.contains("width") && args.at("width").is_number_integer();
        const bool has_explicit_h = args.contains("height") && args.at("height").is_number_integer();
        if (has_explicit_w) s.width = args.at("width").get<int>();
        if (has_explicit_h) s.height = args.at("height").get<int>();
        if (!has_explicit_w && !has_explicit_h && s.mode != ShotMode::Image && s.video_resolution != "custom") {
            const auto dims = resolve_video_preset_dims(s.video_resolution, s.video_aspect_ratio);
            s.width = dims.first;
            s.height = dims.second;
        }
        if (args.contains("frames") && args.at("frames").is_number_integer()) {
            s.frames = args.at("frames").get<int>();
        } else if (args.contains("durationSec") && args.at("durationSec").is_number()) {
            s.frames = frames_from_duration_sec(args.at("durationSec").get<double>(), s.fps);
        }
        if (args.contains("steps") && args.at("steps").is_number_integer()) s.steps = args.at("steps").get<int>();
        if (args.contains("seed") && args.at("seed").is_number_integer()) s.seed = args.at("seed").get<int64_t>();
        if (args.contains("spark") && args.at("spark").is_boolean()) s.spark = args.at("spark").get<bool>();
        if (args.contains("generateAudio") && args.at("generateAudio").is_boolean()) s.generate_audio = args.at("generateAudio").get<bool>();
        if (args.contains("firstFrameAssetId") && args.at("firstFrameAssetId").is_string()) {
            const std::string fid = args.at("firstFrameAssetId").get<std::string>();
            if (!fid.empty()) s.first_frame_asset_id = fid;
        }
        if (args.contains("lastFrameAssetId") && args.at("lastFrameAssetId").is_string()) {
            const std::string lid = args.at("lastFrameAssetId").get<std::string>();
            if (!lid.empty()) s.last_frame_asset_id = lid;
        }
        if (args.contains("motionVideoAssetId") && args.at("motionVideoAssetId").is_string()) {
            const std::string mid = args.at("motionVideoAssetId").get<std::string>();
            if (!mid.empty()) s.motion_video_asset_id = mid;
        }
        if (args.contains("motionVideoPath") && args.at("motionVideoPath").is_string()) {
            s.motion_video_path = args.at("motionVideoPath").get<std::string>();
        }
        if (args.contains("motionEngine") && args.at("motionEngine").is_string()) {
            s.motion_engine = args.at("motionEngine").get<std::string>();
        }
        if (args.contains("motionStrength") && args.at("motionStrength").is_number()) {
            s.motion_strength = std::clamp(args.at("motionStrength").get<double>(), 0.1, 2.0);
        }
        if (args.contains("motionEndPct") && args.at("motionEndPct").is_number()) {
            s.motion_end_pct = std::clamp(args.at("motionEndPct").get<double>(), 0.1, 1.0);
        }
        if (args.contains("motionAudioMode") && args.at("motionAudioMode").is_string()) {
            s.motion_audio_mode = args.at("motionAudioMode").get<std::string>();
        }
        if (args.contains("refCacheDna") && args.at("refCacheDna").is_boolean()) {
            s.ref_cache_dna = args.at("refCacheDna").get<bool>();
        }
        if (args.contains("sceneTag") && args.at("sceneTag").is_string()) {
            s.scene_tag = args.at("sceneTag").get<std::string>();
        }
        if (args.contains("cutToNext") && args.at("cutToNext").is_object()) {
            const auto& c = args.at("cutToNext");
            const std::string k = c.value("kind", "");
            if (k == "action" || k == "reaction") {
                s.cut_to_next.kind = k;
                s.cut_to_next.lead_out = c.value("leadOut", "");
                s.cut_to_next.next_frame = c.value("nextFrame", "");
                s.cut_to_next.match = c.value("match", "");
            }
        }
        const int idx = args.value("insertIndex", -1);
        std::lock_guard<std::mutex> lk(mu_);
        const std::string id = model_.add_shot(std::move(s), idx);
        return tool_ok({{"ok", true}, {"shotId", id}, {"shot", to_json(*model_.project().find_shot(id))}});
    }

    if (name == "update_shot") {
        const std::string id = args.value("shotId", "");
        const nlohmann::json patch = args.contains("patch") ? args.at("patch") : nlohmann::json::object();
        std::lock_guard<std::mutex> lk(mu_);
        if (!model_.update_shot(id, patch)) return tool_error("Shot not found: " + id);
        return tool_ok({{"ok", true}, {"shot", to_json(*model_.project().find_shot(id))}});
    }

    if (name == "reorder_shots") {
        if (!args.contains("orderedShotIds") || !args.at("orderedShotIds").is_array()) {
            return tool_error("reorder_shots requires orderedShotIds array");
        }
        const auto ids = args.at("orderedShotIds").get<std::vector<std::string>>();
        std::lock_guard<std::mutex> lk(mu_);
        const bool changed = model_.reorder_shots(ids);
        nlohmann::json order = nlohmann::json::array();
        for (const auto& s : model_.project().shots) order.push_back(s.id);
        return tool_ok({{"ok", true}, {"changed", changed}, {"orderedShotIds", order}});
    }

    if (name == "delete_shots") {
        if (!args.contains("shotIds") || !args.at("shotIds").is_array()) {
            return tool_error("delete_shots requires shotIds array");
        }
        const auto ids = args.at("shotIds").get<std::vector<std::string>>();
        std::lock_guard<std::mutex> lk(mu_);
        const int deleted = model_.delete_shots(ids);
        return tool_ok({{"ok", true}, {"deletedCount", deleted}, {"remainingShots", model_.project().shots.size()}});
    }

    if (name == "bind_shot_refs") {
        const std::string id = args.value("shotId", "");
        std::optional<std::string> ff;
        std::optional<std::string> lf;
        if (args.contains("firstFrameAssetId") && args.at("firstFrameAssetId").is_string()) {
            ff = args.at("firstFrameAssetId").get<std::string>();
        }
        if (args.contains("lastFrameAssetId") && args.at("lastFrameAssetId").is_string()) {
            lf = args.at("lastFrameAssetId").get<std::string>();
        }
        std::vector<ShotRefBinding> refs;
        std::lock_guard<std::mutex> lk(mu_);
        const StudioShot* existing = model_.project().find_shot(id);
        if (!existing) return tool_error("Shot not found: " + id);
        if (args.contains("refs") && args.at("refs").is_array()) {
            for (const auto& rj : args.at("refs")) refs.push_back(ref_binding_from_json(rj));
        } else {
            refs = existing->refs;
        }
        model_.bind_shot_refs(id, ff, lf, refs);
        nlohmann::json extra_patch = nlohmann::json::object();
        if (args.contains("motionVideoAssetId") && args.at("motionVideoAssetId").is_string()) {
            extra_patch["motionVideoAssetId"] = args.at("motionVideoAssetId").get<std::string>();
        }
        if (args.contains("motionVideoPath") && args.at("motionVideoPath").is_string()) {
            extra_patch["motionVideoPath"] = args.at("motionVideoPath").get<std::string>();
        }
        if (!extra_patch.empty()) {
            model_.update_shot(id, extra_patch);
        }
        return tool_ok({{"ok", true}, {"shot", to_json(*model_.project().find_shot(id))}});
    }

    if (name == "set_shot_prompt") {
        const std::string id = args.value("shotId", "");
        const std::string prompt = args.value("prompt", "");
        const bool strict_lint = args.value("strictLint", true);

        std::lock_guard<std::mutex> lk(mu_);
        const StudioShot* existing = model_.project().find_shot(id);
        if (!existing) return tool_error("Shot not found: " + id);

        const auto lr = lint_h3_prompt(prompt, existing->mode, 1.0);
        if (strict_lint && !lr.ok) {
            return tool_error("H3 prompt lint failed: " + (lr.issues.empty() ? "invalid prompt" : lr.issues[0].message));
        }
        nlohmann::json patch = {{"prompt", prompt}};
        if (args.contains("audioPrompt") && args.at("audioPrompt").is_string()) {
            patch["audioPrompt"] = args.at("audioPrompt").get<std::string>();
        }
        model_.update_shot(id, patch);
        return tool_ok({
            {"ok", true},
            {"lintOk", lr.ok},
            {"shot", to_json(*model_.project().find_shot(id))}
        });
    }

    if (name == "manage_takes") {
        const std::string id = args.value("shotId", "");
        const std::string action = args.value("action", "list");
        std::lock_guard<std::mutex> lk(mu_);
        const StudioShot* s = model_.project().find_shot(id);
        if (!s) return tool_error("Shot not found: " + id);

        if (action == "list") {
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& t : s->takes) arr.push_back(to_json(t));
            return tool_ok({
                {"ok", true},
                {"shotId", id},
                {"activeTakeId", s->active_take_id.value_or("")},
                {"takes", arr}
            });
        }
        if (action == "set_active") {
            const std::string tid = args.value("takeId", "");
            if (!model_.set_active_take(id, tid)) return tool_error("Take not found: " + tid);
            return tool_ok({{"ok", true}, {"shotId", id}, {"activeTakeId", tid}});
        }
        if (action == "delete") {
            const std::string tid = args.value("takeId", "");
            if (!model_.delete_take(id, tid)) return tool_error("Take not found: " + tid);
            const auto* updated = model_.project().find_shot(id);
            return tool_ok({{"ok", true}, {"shotId", id}, {"activeTakeId", updated->active_take_id.value_or("")}});
        }
        if (action == "add") {
            if (!args.contains("take") || !args.at("take").is_object()) return tool_error("manage_takes action=add requires 'take' object");
            ShotTake t = take_from_json(args.at("take"));
            const std::string tid = model_.add_take(id, std::move(t), true);
            return tool_ok({{"ok", true}, {"shotId", id}, {"takeId", tid}});
        }
        return tool_error("Unknown manage_takes action: " + action);
    }

    // 4. History, Atomic Batch & UI (3 of 3)
    if (name == "history") {
        const std::string action = args.value("action", "status");
        std::lock_guard<std::mutex> lk(mu_);
        if (action == "undo") {
            const bool did = model_.undo();
            return tool_ok({{"ok", true}, {"undone", did}, {"canUndo", model_.can_undo()}, {"canRedo", model_.can_redo()}});
        }
        if (action == "redo") {
            const bool did = model_.redo();
            return tool_ok({{"ok", true}, {"redone", did}, {"canUndo", model_.can_undo()}, {"canRedo", model_.can_redo()}});
        }
        return tool_ok({
            {"ok", true},
            {"canUndo", model_.can_undo()},
            {"canRedo", model_.can_redo()},
            {"undoDepth", model_.undo_depth()},
            {"redoDepth", model_.redo_depth()}
        });
    }

    if (name == "batch_studio_ops") {
        if (!args.contains("ops") || !args.at("ops").is_array()) {
            return tool_error("batch_studio_ops requires 'ops' array");
        }
        const auto& ops = args.at("ops");
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (in_batch_) return tool_error("Nested batch_studio_ops calls are not allowed");
            in_batch_ = true;
            model_.begin_transaction("batch_studio_ops");
        }

        nlohmann::json results = nlohmann::json::array();
        for (size_t i = 0; i < ops.size(); ++i) {
            const auto& op = ops.at(i);
            const std::string op_tool = op.value("tool", "");
            const nlohmann::json op_args = op.contains("arguments") && op.at("arguments").is_object()
                ? op.at("arguments") : nlohmann::json::object();
            if (op_tool == "batch_studio_ops") {
                std::lock_guard<std::mutex> lk(mu_);
                model_.rollback_transaction();
                in_batch_ = false;
                return tool_error("Op #" + std::to_string(i) + ": nested batch_studio_ops forbidden; rolled back");
            }
            const nlohmann::json r = call_tool(op_tool, op_args);
            if (r.value("isError", false)) {
                std::lock_guard<std::mutex> lk(mu_);
                model_.rollback_transaction();
                in_batch_ = false;
                return tool_error("batch_studio_ops rolled back at op #" + std::to_string(i) + " (" + op_tool + "): " + r.dump());
            }
            results.push_back({{"index", i}, {"tool", op_tool}, {"ok", true}});
        }

        {
            std::lock_guard<std::mutex> lk(mu_);
            model_.commit_transaction();
            in_batch_ = false;
        }
        return tool_ok({{"ok", true}, {"executed", results.size()}, {"results", results}});
    }

    if (name == "set_studio_ui") {
        std::lock_guard<std::mutex> lk(mu_);
        for (const char* k : {"viewMode", "selectedShotId", "selectedAssetId", "leftTakeId", "rightTakeId"}) {
            if (args.contains(k) && args.at(k).is_string()) {
                ui_state_[k] = args.at(k).get<std::string>();
            }
        }
        bool tela_cfg_changed = false;
        auto& tcfg = model_.project_mut_unsafe().tela_config;
        if (args.contains("previewMode") && args.at("previewMode").is_string()) {
            const std::string pm = args.at("previewMode").get<std::string>();
            if (pm == "off" || pm == "auto" || pm == "on") {
                tcfg.preview_mode = pm;
                tela_cfg_changed = true;
            }
        }
        if (args.contains("previewProto") && args.at("previewProto").is_string()) {
            const std::string pp = args.at("previewProto").get<std::string>();
            if (pp == "kitty" || pp == "auto" || pp == "off") {
                tcfg.preview_proto = pp;
                tela_cfg_changed = true;
            }
        }
        if (args.contains("previewScale") && args.at("previewScale").is_number()) {
            tcfg.preview_scale = std::clamp(args.at("previewScale").get<double>(), 0.5, 4.0);
            tela_cfg_changed = true;
        }
        if (tela_cfg_changed) {
            runtime_.set_config(tcfg);
        }
        return tool_ok({
            {"ok", true},
            {"uiState", ui_state_},
            {"previewConfig", {
                {"previewMode", tcfg.preview_mode},
                {"previewProto", tcfg.preview_proto},
                {"previewScale", tcfg.preview_scale},
                {"terminalKittySupported", detect_kitty_terminal_support()}
            }}
        });
    }

    return std::nullopt;
}

} // namespace directstudio
