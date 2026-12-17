---
name: directstudio-director
description: DirectStudio Headless BYOA 总控导演技能 — 通过 44 个 MCP 工具让编码 Agent（GPT-6.3 Astra / Codex、Claude Code、DeepSeek DSH、Antigravity、WorkBuddy、OpenCode、Cursor 等）在无限画布上编排三卡资产、渲染分镜、配音口型同步、多模态读帧 QA 与 FFmpeg 字幕成片。
---

# DirectStudio Native BYOA 总控导演协议（44 Tools + 7 Resources）

适用于接入 `http://127.0.0.1:47921/mcp`（Streamable HTTP）或 `directstudio-cli.exe --mcp`（Headless Stdio）的全部本地编程 Agent。

## 一、核心原则（必读）

1. **先读状态与规范资源**：开工前读取 `directstudio://skills/director` 与 `directstudio://project/current/canvas`，确认当前画布版本 `revision`、GPU 显存规划及已有资产/分镜。
2. **一镜三卡前置 + CFG=1.0 正向词门禁**：
   - 角色/道具/场景均使用干净 3 卡参考图（`generate_asset_image` 或 `import_asset`）。
   - MiniMax H3 使用 `CFG=1.0`，**严禁**写入负向词（`no music` / `no subtitle` / `without blur`），改用正向现场收音和清晰光学词汇。
   - 时长自动对齐 H3 `17k + 5` 帧网格（2s=56f, 3s=73f, 5s=124f, 8s=192f）。
3. **无限画布 DAG 并发与乐观锁**：
   - 通过 `get_canvas_graph` 获取 `{revision, nodes, edges}`；
   - 更新节点位置或建立连线时传入 `expectedRevision` 到 `mutate_canvas_graph`，触发冲突时重新拉取画布再合并；
   - 资产节点连接到分镜节点（`port: 'first_frame' | 'last_frame' | 'audio' | 'ref'`）会自动双向同步到故事板分镜绑定。
4. **多模态读帧质检闭环（GPT-6.3 Astra / VLM 读帧）**：
   - 生成静帧或视频后，调用 `inspect_asset_frame({shotId | assetId, includeImage: true})` 或 `get_shot_contact_sheet({includeImage: true})` 获取 Base64 PNG 图像内容块，直接检查人物一致性、构图与光影；发现问题用 `update_shot` 微调提示词后仅重跑改动分镜（`reuseUnchanged: true`）。
5. **防 `deload` 隔离铁律**：
   - 常驻热机 `tela serve`（`manage_tela_workers`）仅用于生成，像素级超分一律走独立 `upscale_media`（`RelayVSR 2x/4x` / `SeedVR2 7B`）。

## 二、44 工具按场景速查

- **工程与环境（6）**：`get_studio_state`, `new_studio_project`, `open_studio_project`, `save_studio_project`, `get_hardware_and_tela_status`, `manage_tela_workers`
- **三卡生图与 RefMod（7）**：`list_assets`, `import_asset`, `generate_asset_image`, `bake_refmod`, `update_asset`, `delete_asset`, `inspect_asset_frame`
- **故事板编排（8）**：`list_shots`, `add_shot`, `update_shot`, `reorder_shots`, `delete_shots`, `bind_shot_refs`, `set_shot_prompt`, `manage_takes`
- **渲染队列与超分（8）**：`render_shot_draft`, `refine_shot`, `upscale_media`, `batch_render_shots`, `get_job_queue`, `cancel_job`, `wait_for_jobs`, `lint_h3_prompt`
- **画布、配音、口型与字幕（6）**：`get_canvas_graph`, `mutate_canvas_graph`, `build_drama_workflow`, `synthesize_voiceover`, `apply_lip_sync`, `manage_subtitles`
- **视觉质检与交付（6）**：`get_shot_contact_sheet`, `compare_takes`, `export_rough_cut`, `export_to_directcut`, `open_in_directcut`, `verify_media_qa`
- **事务与界面（3）**：`history`, `batch_studio_ops`, `set_studio_ui`
