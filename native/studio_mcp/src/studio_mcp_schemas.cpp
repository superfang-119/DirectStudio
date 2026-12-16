// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/studio_mcp_engine.hpp"

namespace directstudio {

namespace {

nlohmann::json make_tool(
    const char* name,
    const char* description,
    nlohmann::json properties = nlohmann::json::object(),
    nlohmann::json required = nlohmann::json::array()) {
    return {
        {"name", name},
        {"description", description},
        {"inputSchema", {
            {"type", "object"},
            {"properties", std::move(properties)},
            {"required", std::move(required)},
            {"additionalProperties", false}
        }}
    };
}

nlohmann::json prop_str(const char* desc) { return {{"type", "string"}, {"description", desc}}; }
nlohmann::json prop_int(const char* desc) { return {{"type", "integer"}, {"description", desc}}; }
nlohmann::json prop_num(const char* desc) { return {{"type", "number"}, {"description", desc}}; }
nlohmann::json prop_bool(const char* desc) { return {{"type", "boolean"}, {"description", desc}}; }
nlohmann::json prop_obj(const char* desc) { return {{"type", "object"}, {"description", desc}}; }
nlohmann::json prop_arr(const char* desc, nlohmann::json items = {{"type", "string"}}) {
    return {{"type", "array"}, {"description", desc}, {"items", std::move(items)}};
}

} // namespace

const std::string& StudioMcpEngine::instructions() {
    static const std::string kInst =
        "DirectStudio MCP (38 tools): C++20 local AI video production studio powered by Tela "
        "(Ideogram 4.6 dev, MiniMax H3, LatentUpscaler, RelayVSR 2x/4x, SeedVR2 3B/7B/7B Sharp, RefMod) and DirectCut (.room/.dcut).\n"
        "Workflow: 1) new_studio_project -> 2) generate_asset_image / import_asset / bake_refmod (Character/Prop/Scene 3-cards) -> "
        "3) add_shot + bind_shot_refs + lint_h3_prompt -> 4) render_shot_draft (544p 4-step fast preview) -> "
        "5) refine_shot (balanced_latent_up 1088p default or refine_7b) -> 6) get_shot_contact_sheet / compare_takes / verify_media_qa -> "
        "7) export_to_directcut (.room) + open_in_directcut.";
    return kInst;
}

nlohmann::json StudioMcpEngine::all_tool_schemas() {
    nlohmann::json list = nlohmann::json::array();

    // === 1. Project & Tela Runtime (6) ===
    list.push_back(make_tool(
        "get_studio_state",
        "Get full current DirectStudio project snapshot (assets, shots, takes, job summary, UI state, telaConfig)."));

    list.push_back(make_tool(
        "new_studio_project",
        "Create/reset a fresh DirectStudio project (.dstudio).",
        {
            {"name", prop_str("Project title")},
            {"width", prop_int("Target timeline width, e.g. 1920")},
            {"height", prop_int("Target timeline height, e.g. 1080")},
            {"fps", prop_num("Target timeline FPS, default 24")},
            {"projectPath", prop_str("Optional initial .dstudio path")},
            {"workspaceDir", prop_str("Optional workspace directory for outputs/assets")}
        }));

    list.push_back(make_tool(
        "open_studio_project",
        "Load an existing .dstudio project file from disk.",
        {{"path", prop_str("Path to .dstudio project file")}},
        {"path"}));

    list.push_back(make_tool(
        "save_studio_project",
        "Save current DirectStudio project atomically to .dstudio.",
        {{"path", prop_str("Destination .dstudio path (optional if already saved)")}}));

    list.push_back(make_tool(
        "get_hardware_and_tela_status",
        "Run tela doctor --json and return GPU, VRAM, Tela version, active serve workers, and Adaptive ExecutionPlan."));

    list.push_back(make_tool(
        "manage_tela_workers",
        "Start, stop, or list deload-safe persistent tela serve workers (ideogram / h3_fl2va).",
        {
            {"action", {{"type", "string"}, {"enum", {"list", "start", "stop", "stop_all"}}, {"description", "Worker management action"}}},
            {"workerId", prop_str("Logical worker id, e.g. ideo_main")},
            {"preset", {{"type", "string"}, {"enum", {"ideogram", "h3_fl2va", "custom"}}, {"description", "Model preset when starting worker"}}},
            {"port", prop_int("Loopback port for tela serve (auto if omitted)")},
            {"serveArgs", prop_arr("Extra CLI flags when preset=custom")}
        },
        {"action"}));

    // === 2. Three-Card Assets & RefMod (7) ===
    list.push_back(make_tool(
        "list_assets",
        "List Character / Prop / Scene / RefMod / Audio assets in the studio library.",
        {{"kind", prop_str("Optional filter: character|prop|scene|refmod|audio")}}));

    list.push_back(make_tool(
        "import_asset",
        "Import an existing local image, video, audio, or RefMod safetensors into the studio asset library.",
        {
            {"path", prop_str("Local media file path")},
            {"kind", {{"type", "string"}, {"enum", {"character", "prop", "scene", "refmod", "audio"}}, {"description", "Asset category"}}},
            {"name", prop_str("Display name")},
            {"prompt", prop_str("Optional prompt metadata")},
            {"tags", prop_arr("Optional tags")}
        },
        {"path", "kind"}));

    list.push_back(make_tool(
        "generate_asset_image",
        "Text-to-Image (t2i) and Image Editing (edit / inpaint) using selectable Tela models (Ideogram 4.6 dev with --ref/--snapback, MiniMax-H3-Image with --ref or --canvas/--mask/--denoise, etc.), resolution tier, and aspect ratio.",
        {
            {"kind", {{"type", "string"}, {"enum", {"character", "prop", "scene"}}, {"description", "Target 3-card category"}}},
            {"name", prop_str("Asset name")},
            {"prompt", prop_str("Text-to-image or image-editing instruction prompt")},
            {"task", {{"type", "string"}, {"enum", {"t2i", "edit", "inpaint"}}, {"description", "t2i (default), edit (instruction edit via --ref), or inpaint (mask/canvas edit)"}}},
            {"sourceAssetId", prop_str("Source image asset ID for image editing / inpainting")},
            {"sourceImagePath", prop_str("Direct local source image path for image editing / inpainting")},
            {"maskImagePath", prop_str("Optional mask PNG path (white=edit region, black=keep) for inpainting")},
            {"denoise", prop_num("Inpainting denoise strength 0.05..1.0 (default 0.75)")},
            {"snapback", prop_bool("Enable Ideogram --snapback on to lock unedited pixels (default true)")},
            {"model", {{"type", "string"}, {"enum", {"ideogram_4_6", "h3_image", "fasth3_omniref_still", "h3_fl2va_still", "h3_ref2va_still", "custom"}}, {"description", "Image generation model preset (default ideogram_4_6)"}}},
            {"customCheckpoint", prop_str("Checkpoint path or filename when model=custom")},
            {"resolution", {{"type", "string"}, {"enum", {"720p", "1k", "1.5k", "2k"}}, {"description", "Preset resolution tier combined with aspectRatio when width/height omitted"}}},
            {"aspectRatio", {{"type", "string"}, {"enum", {"1:1", "16:9", "9:16", "3:4", "4:3", "2:3", "3:2", "21:9"}}, {"description", "Aspect ratio preset combined with resolution"}}},
            {"width", prop_int("Explicit width multiple of 32 (overrides resolution/aspectRatio)")},
            {"height", prop_int("Explicit height multiple of 32 (overrides resolution/aspectRatio)")},
            {"steps", prop_int("Sampling steps (default 8, 12 for h3_ref2va_still)")},
            {"seed", prop_int("Deterministic seed")},
            {"sampler", prop_str("Optional sampler (euler|dpmpp_2m|heun|lcm)")},
            {"cfg", prop_num("Optional CFG guidance scale (default 1.0)")},
            {"refAssetIds", prop_arr("Optional additional reference asset IDs (up to 4)")},
            {"useSkinLora", prop_bool("Attach Ideogram skin texture LoRA (:fold) when loraPath is unset")},
            {"loraPath", prop_str("Optional custom LoRA path or filename")},
            {"loraStrength", prop_num("Optional LoRA weight strength (default 0.75)")},
            {"upscaleTier", {{"type", "string"}, {"enum", {"none", "relayvsr_x2", "relayvsr_x4", "seedvr2_3b", "seedvr2_7b", "seedvr2_7b_sharp"}}, {"description", "Optional chained pixel upscale"}}},
            {"upscaler", {{"type", "string"}, {"enum", {"none", "relayvsr_x2", "relayvsr_x4", "seedvr2_3b", "seedvr2_7b", "seedvr2_7b_sharp"}}, {"description", "Alias of upscaleTier for chained pixel upscale"}}},
            {"outPath", prop_str("Optional explicit output PNG path")}
        },
        {"kind", "prompt"}));

    list.push_back(make_tool(
        "bake_refmod",
        "Bake a lightweight (<400KB) concept package via `tela refmod` from a reference asset and register it.",
        {
            {"refAssetId", prop_str("Source image/video asset ID")},
            {"name", prop_str("Concept label")},
            {"description", prop_str("Concept description")},
            {"conceptType", prop_str("Optional concept type (character|style|object)")},
            {"retention", prop_num("Optional retention strength 0..1")},
            {"outPath", prop_str("Optional output .safetensors path")}
        },
        {"refAssetId", "name"}));

    list.push_back(make_tool(
        "update_asset",
        "Update asset name, kind, prompt, filePath, or tags.",
        {
            {"assetId", prop_str("Asset ID")},
            {"patch", prop_obj("Fields to update (name, kind, filePath, refmodPath, prompt, tags)")}
        },
        {"assetId", "patch"}));

    list.push_back(make_tool(
        "delete_asset",
        "Remove an asset from the library and clean shot bindings referencing it.",
        {{"assetId", prop_str("Asset ID to delete")}},
        {"assetId"}));

    list.push_back(make_tool(
        "inspect_asset_frame",
        "Extract a crisp inspection PNG frame from a video/image asset or shot take via FFmpeg, with optional inline Kitty Graphics Protocol output.",
        {
            {"path", prop_str("Direct file path (optional if assetId or shotId supplied)")},
            {"assetId", prop_str("Asset ID to inspect")},
            {"shotId", prop_str("Shot ID to inspect active take")},
            {"timeSec", prop_num("Timestamp in seconds (defaults to midpoint or 0)")},
            {"outPath", prop_str("Optional output PNG path")},
            {"kittyPreview", prop_bool("Encode frame as inline Kitty Graphics Protocol sequence (ESC_G...)")},
            {"kittyCols", prop_int("Optional terminal column width for Kitty sequence")},
            {"kittyRows", prop_int("Optional terminal row height for Kitty sequence")},
            {"kittyScale", prop_num("Optional scale factor (0.5..4.0) for Kitty sequence")}
        }));

    // === 3. Storyboard & Multi-Take Orchestration (8) ===
    list.push_back(make_tool(
        "list_shots",
        "List all storyboard shots in sequence order with bindings and takes."));

    list.push_back(make_tool(
        "add_shot",
        "Add a new storyboard shot card.",
        {
            {"title", prop_str("Shot title")},
            {"code", prop_str("Optional shot code like S01")},
            {"mode", {{"type", "string"}, {"enum", {"image", "t2va", "i2va", "fl2va", "ref2va", "motion2va", "upscale_only"}}, {"description", "Generation mode (t2va | i2va | fl2va | ref2va | motion2va | image | upscale_only)"}}},
            {"preferredTier", {{"type", "string"}, {"enum", {"draft", "balanced_latent_up", "native_1080p", "refine_7b"}}, {"description", "Target quality tier"}}},
            {"prompt", prop_str("Visual/audio prompt")},
            {"width", prop_int("Target width")},
            {"height", prop_int("Target height")},
            {"resolution", {{"type", "string"}, {"enum", {"480p", "544p", "768p", "1080p", "custom"}}, {"description", "Video resolution tier preset combined with aspectRatio when width/height omitted"}}},
            {"aspectRatio", {{"type", "string"}, {"enum", {"16:9", "9:16", "1:1", "4:3", "3:4", "21:9"}}, {"description", "Video aspect ratio preset combined with resolution"}}},
            {"durationSec", prop_num("Video duration in seconds (0.5..15.0); auto-aligned to H3 17k+5 frames when frames omitted")},
            {"frames", prop_int("Target frames (auto-aligned to 17k+5 for H3)")},
            {"fps", prop_num("FPS, default 24")},
            {"steps", prop_int("Steps")},
            {"seed", prop_int("Seed")},
            {"spark", prop_bool("Enable spark optimization")},
            {"generateAudio", prop_bool("Enable native H3 audio generation")},
            {"firstFrameAssetId", prop_str("Optional first frame asset ID")},
            {"lastFrameAssetId", prop_str("Optional last frame asset ID")},
            {"motionVideoAssetId", prop_str("Optional reference motion video asset ID for mode=motion2va")},
            {"motionVideoPath", prop_str("Optional local reference motion video file path for mode=motion2va")},
            {"motionEngine", {{"type", "string"}, {"enum", {"omniref_motion", "controlnet_canny"}}, {"description", "Motion driving engine for motion2va"}}},
            {"motionStrength", prop_num("ControlNet strength (0.2..1.5, default 0.90) for controlnet_canny")},
            {"motionEndPct", prop_num("ControlNet guidance end ratio (0.2..1.0, default 0.65)")},
            {"motionAudioMode", {{"type", "string"}, {"enum", {"forced", "generate", "none"}}, {"description", "Audio mode for motion2va"}}},
            {"refCacheDna", prop_bool("Enable Tela --ref-cache dna for Ref2VA / Motion2VA")},
            {"insertIndex", prop_int("Optional 0-based insertion index")}
        },
        {"title"}));

    list.push_back(make_tool(
        "update_shot",
        "Patch shot properties (title, mode, prompt, frames, seed, preferredTier, dials, etc.).",
        {
            {"shotId", prop_str("Shot ID")},
            {"patch", prop_obj("JSON patch fields")}
        },
        {"shotId", "patch"}));

    list.push_back(make_tool(
        "reorder_shots",
        "Reorder storyboard shots according to an ordered list of shot IDs.",
        {{"orderedShotIds", prop_arr("Ordered array of shot IDs")}},
        {"orderedShotIds"}));

    list.push_back(make_tool(
        "delete_shots",
        "Delete one or more storyboard shots.",
        {{"shotIds", prop_arr("Shot IDs to delete")}},
        {"shotIds"}));

    list.push_back(make_tool(
        "bind_shot_refs",
        "Bind first/last frame assets, motion reference video (Motion2VA), and multi-reference <Picture>/<RefMod>/<Audio> slots to a shot.",
        {
            {"shotId", prop_str("Shot ID")},
            {"firstFrameAssetId", prop_str("Optional first frame asset ID (empty string clears)")},
            {"lastFrameAssetId", prop_str("Optional last frame asset ID (empty string clears)")},
            {"motionVideoAssetId", prop_str("Optional motion reference video asset ID (empty string clears)")},
            {"motionVideoPath", prop_str("Optional local motion reference video file path (empty string clears)")},
            {"refs", prop_arr("Reference bindings array", prop_obj("Binding {assetId, role, sizeMode, strength}"))}
        },
        {"shotId"}));

    list.push_back(make_tool(
        "set_shot_prompt",
        "Validate and update a shot's prompt (optionally rejecting on CFG=1.0 lint errors).",
        {
            {"shotId", prop_str("Shot ID")},
            {"prompt", prop_str("Shot prompt text")},
            {"audioPrompt", prop_str("Optional audio cue notes")},
            {"strictLint", prop_bool("Reject update when H3 lint reports errors (default true)")}
        },
        {"shotId", "prompt"}));

    list.push_back(make_tool(
        "manage_takes",
        "List, add, switch active, or delete rendered Takes for a shot.",
        {
            {"shotId", prop_str("Shot ID")},
            {"action", {{"type", "string"}, {"enum", {"list", "set_active", "delete", "add"}}, {"description", "Take action"}}},
            {"takeId", prop_str("Target take ID for set_active/delete")},
            {"take", prop_obj("Take object when action=add")}
        },
        {"shotId", "action"}));

    // === 4. Tela Rendering & Upscaling Queue (8) ===
    list.push_back(make_tool(
        "render_shot_draft",
        "Run Pass-1 fast draft render (960x544 turbo4 4-step for video, or 8-step 1K for image) via Tela.",
        {
            {"shotId", prop_str("Shot ID")},
            {"async", prop_bool("Enqueue asynchronously and return jobId immediately (default false = sync)")},
            {"vramBudget", prop_str("Optional VRAM budget override (e.g. auto, 3gb, 6gb)")},
            {"outPath", prop_str("Optional explicit output path")}
        },
        {"shotId"}));

    list.push_back(make_tool(
        "refine_shot",
        "Run Pass-2 high-quality refinement (`balanced_latent_up` 1088p default, `native_1080p`, or `refine_7b`).",
        {
            {"shotId", prop_str("Shot ID")},
            {"tier", {{"type", "string"}, {"enum", {"balanced_latent_up", "native_1080p", "refine_7b"}}, {"description", "Target refine tier"}}},
            {"async", prop_bool("Enqueue asynchronously (default false = sync)")},
            {"vramBudget", prop_str("Optional VRAM budget override")},
            {"outPath", prop_str("Optional explicit output path")}
        },
        {"shotId"}));

    list.push_back(make_tool(
        "upscale_media",
        "Run isolated Tela 2D/3D pixel upscaling (RelayVSR 2x/4x & SeedVR2 3B/7B/7B Sharp) without deloading serve workers.",
        {
            {"inputPath", prop_str("Input image or video path (optional if assetId or shotId supplied)")},
            {"assetId", prop_str("Optional studio asset ID to upscale")},
            {"shotId", prop_str("Optional shot ID to upscale its active take and append a new Take")},
            {"engine", {{"type", "string"}, {"enum", {"relayvsr_x2", "relayvsr_x4", "seedvr2_3b", "seedvr2_7b", "seedvr2_7b_sharp"}}, {"description", "Upscaler engine"}}},
            {"scale", prop_num("Optional scale factor (RelayVSR fixed x2/x4; SeedVR2 supports 1.25..4.0)")},
            {"quant", {{"type", "string"}, {"enum", {"int8", "bf16"}}, {"description", "DiT quantization mode (default int8)"}}},
            {"colorFix", {{"type", "string"}, {"enum", {"lab", "wavelet", "adain", "off"}}, {"description", "SeedVR2 color-fix mode (default lab)"}}},
            {"interval", prop_int("RelayVSR keyframe interval (default 15, fast 49)")},
            {"detail", prop_num("Optional detail preservation 0.0..1.0")},
            {"batch", prop_int("Optional SeedVR2 video batch frame size (4k+1)")},
            {"overlap", prop_int("Optional SeedVR2 temporal overlap frames")},
            {"tile", prop_int("Optional spatial tile size in pixels")},
            {"tileOverlap", prop_int("Optional spatial tile overlap in pixels")},
            {"noise", prop_num("Optional SeedVR2 conditioning noise level")},
            {"seed", prop_int("Optional deterministic seed")},
            {"vramBudget", prop_str("Optional VRAM budget override (e.g. auto, 3gb, 6gb, 8gb)")},
            {"autoImport", prop_bool("Automatically register upscaled media into project asset library (sync mode)")},
            {"async", prop_bool("Enqueue asynchronously (default false)")},
            {"outPath", prop_str("Optional explicit output path")}
        }));

    list.push_back(make_tool(
        "batch_render_shots",
        "Enqueue draft or refine renders for multiple shots into the background RenderJobQueue.",
        {
            {"shotIds", prop_arr("Shot IDs to render (all shots if empty)")},
            {"tier", {{"type", "string"}, {"enum", {"draft", "balanced_latent_up", "native_1080p", "refine_7b"}}, {"description", "Tier for all queued shots"}}},
            {"wait", prop_bool("Block until all queued jobs complete (default false)")}
        }));

    list.push_back(make_tool(
        "get_job_queue",
        "Query status, wall time, perf telemetry, and errors of all queued/running/completed render jobs.",
        {{"jobId", prop_str("Optional specific job ID")}}));

    list.push_back(make_tool(
        "cancel_job",
        "Cancel a queued or running Tela render job cleanly (terminating child process via JobObject).",
        {{"jobId", prop_str("Job ID to cancel")}},
        {"jobId"}));

    list.push_back(make_tool(
        "wait_for_jobs",
        "Wait until all queued/running jobs in RenderJobQueue finish and return updated job list.",
        {{"timeoutSec", prop_int("Optional timeout indicator")}}));

    list.push_back(make_tool(
        "lint_h3_prompt",
        "Validate an H3/Ideogram prompt against CFG=1.0 negative-phrase pitfalls and alignment rules.",
        {
            {"prompt", prop_str("Prompt text")},
            {"mode", {{"type", "string"}, {"enum", {"image", "t2va", "i2va", "fl2va", "ref2va", "motion2va", "upscale_only"}}, {"description", "Target generation mode"}}},
            {"durationSec", prop_num("Optional requested duration in seconds to preview aligned 17k+5 frames & seconds")},
            {"frames", prop_int("Optional requested frame count to preview 17k+5 alignment")},
            {"width", prop_int("Optional width to preview 32px alignment")},
            {"height", prop_int("Optional height to preview 32px alignment")},
            {"cfg", prop_num("CFG scale, default 1.0")}
        },
        {"prompt"}));

    // === 5. Visual QA & DirectCut Interop (6) ===
    list.push_back(make_tool(
        "get_shot_contact_sheet",
        "Generate a multi-frame contact sheet grid PNG for a shot take or video path using FFmpeg.",
        {
            {"shotId", prop_str("Shot ID")},
            {"path", prop_str("Direct video path (optional if shotId given)")},
            {"cols", prop_int("Grid columns, default 3")},
            {"rows", prop_int("Grid rows, default 2")},
            {"outPath", prop_str("Optional output PNG path")}
        }));

    list.push_back(make_tool(
        "compare_takes",
        "Generate a side-by-side comparison PNG between two Takes (e.g. Draft vs Refine) using FFmpeg hstack.",
        {
            {"shotId", prop_str("Shot ID")},
            {"leftTakeId", prop_str("Left take ID")},
            {"rightTakeId", prop_str("Right take ID")},
            {"timeSec", prop_num("Timestamp in seconds (defaults to midpoint)")},
            {"outPath", prop_str("Optional output PNG path")}
        },
        {"shotId", "leftTakeId", "rightTakeId"}));

    list.push_back(make_tool(
        "export_rough_cut",
        "Assemble all storyboard shots into a single zero-drift 48kHz MP4 rough cut via FFmpeg concat filter.",
        {
            {"outPath", prop_str("Destination MP4 path")},
            {"width", prop_int("Target width (default project targetWidth)")},
            {"height", prop_int("Target height (default project targetHeight)")}
        }));

    list.push_back(make_tool(
        "export_to_directcut",
        "Export current DirectStudio storyboard and active takes into a lossless DirectCut .room / .dcut project.",
        {
            {"roomPath", prop_str("Destination .room or .dcut path")},
            {"verifyRoundtrip", prop_bool("Verify exported file via directcut::load_room_file (default true)")}
        },
        {"roomPath"}));

    list.push_back(make_tool(
        "open_in_directcut",
        "Notify a running DirectCut MCP server (default http://127.0.0.1:47920/mcp) to open an exported .room file.",
        {
            {"roomPath", prop_str("Exported .room/.dcut file path")},
            {"mcpUrl", prop_str("Optional DirectCut MCP URL, default http://127.0.0.1:47920/mcp")}
        },
        {"roomPath"}));

    list.push_back(make_tool(
        "verify_media_qa",
        "Run FFprobe + `ffmpeg -v error -xerror` integrity & AV-drift audit on a video/image file or shot take.",
        {
            {"path", prop_str("Media file path (optional if shotId given)")},
            {"shotId", prop_str("Shot ID to audit its active take")},
            {"maxAvDriftMs", prop_num("Max allowed AV drift in ms, default 30.0")}
        }));

    // === 6. History, Atomic Batch & UI (3) ===
    list.push_back(make_tool(
        "history",
        "Undo or redo DirectStudio model state changes.",
        {{"action", {{"type", "string"}, {"enum", {"undo", "redo", "status"}}, {"description", "History action"}}}},
        {"action"}));

    list.push_back(make_tool(
        "batch_studio_ops",
        "Execute multiple DirectStudio MCP tool calls atomically inside one Undo transaction (rolls back on first error).",
        {
            {"ops", prop_arr("List of operations {tool, arguments}", prop_obj("Operation {tool, arguments}"))}
        },
        {"ops"}));

    list.push_back(make_tool(
        "set_studio_ui",
        "Get or patch DirectStudio workspace UI state (viewMode, selectedShotId, selectedAssetId, compareTakeIds) and Tela inline Kitty preview config.",
        {
            {"viewMode", {{"type", "string"}, {"enum", {"storyboard", "timeline"}}, {"description", "Workspace bottom view"}}},
            {"selectedShotId", prop_str("Selected shot ID")},
            {"selectedAssetId", prop_str("Selected asset ID")},
            {"leftTakeId", prop_str("Left compare slider take ID")},
            {"rightTakeId", prop_str("Right compare slider take ID")},
            {"previewMode", {{"type", "string"}, {"enum", {"off", "auto", "on"}}, {"description", "Tela --preview mode"}}},
            {"previewProto", {{"type", "string"}, {"enum", {"kitty", "auto", "off"}}, {"description", "Tela TELA_PREVIEW_PROTO protocol"}}},
            {"previewScale", prop_num("Tela --preview-scale factor (0.5..4.0)")}
        }));

    return list;
}

} // namespace directstudio
