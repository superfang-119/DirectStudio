---
name: directstudio-short-drama
description: DirectStudio 编程 Agent 执导整部短剧端到端 SOP — 从剧本一键搭好无限画布 DAG、角色/场景定妆、48kHz 配音与口型同步、多模态读帧返修到 -14 LUFS 带字幕 MP4 交付与 DirectCut 精剪。
---

# DirectStudio 编程 Agent 执导整部短剧（标准作业流程）

当用户要求用编码 Agent（GPT-6.3 Astra / Codex、Claude Code、DeepSeek DSH、Antigravity、WorkBuddy 等）从头执导一部 9:16 竖屏短剧或 16:9 漫剧时，按以下 6 步推进：

## Step 1：一键搭建短剧工作流 DAG
调用 `build_drama_workflow`，一次性原子创建全剧资产槽位、分镜表（包含 `speaker` 与 `dialogue`）、无限画布 DAG 连线和初始字幕轨：
- 竖屏短剧默认 `aspectRatio: "9:16"`, `resolution: "544p"`（精修阶段升级 `balanced_latent_up` 1088p 或 `native_1080p`）；
- 相邻同场景正反打填写 `sceneTag` 与 `cutToNext`（`kind: "action" | "reaction"`）。

## Step 2：补齐三卡参考图并视觉自检
对 `build_drama_workflow` 创建的角色/道具/场景卡逐个调用 `generate_asset_image`（`ideogram_4_6` 或 `h3_image`）产出高清参考图，并用 `update_asset` 绑定文件路径（如 `generate_asset_image` 会自动注册新资产，也可用 `mutate_canvas_graph` 或 `bind_shot_refs` 挂载）。
随后调用 `inspect_asset_frame({assetId, includeImage: true})` 直接看图确认角色服装与画风统一。

## Step 3：全剧本地配音（48kHz WAV）与口型同步对齐
1. 对每句有 `dialogue` 的分镜调用 `synthesize_voiceover`：
   - 传入 `shotId`, `speaker`, `text`, `engine: "auto"`（优先 IndexTTS 2.5 / VoxCPM2，本地零依赖兜底 Windows SAPI 并自动规范为 48kHz WAV）；
   - 工具会自动将生成的 `Audio` 资产绑定到该镜头的 `audio` 槽并更新台词字段。
2. 对含对白镜头调用 `apply_lip_sync({shotId, tier: "draft"})`：
   - 自动读取配音实长并对齐 H3 `17k+5` 帧网格，驱动 Tela `--audio <wav>` 输出唇形与节奏同步的分镜视频。

## Step 4：全工程巡检 + 批量渲染（增量指纹复用）
1. 先跑 `lint_h3_prompt({scope: "project", tier: "draft"})`，确保 `blockedShots === 0`；
2. 48GB+ 显卡建议先用 `manage_tela_workers({action: "start", preset: "h3_fl2va"})` 开启常驻热机提速 ~5.9×；
3. 调用 `batch_render_shots({tier: "draft", reuseUnchanged: true, wait: true})` 完成无对白空镜与连戏镜的批量出片。

## Step 5：多模态读帧 + 连戏验收 + 字幕校准
1. 调用 `get_shot_contact_sheet({mode: "continuity_strip", includeImage: true})` 审查全片相邻镜连戏；
2. 对重点特写镜头调用 `inspect_asset_frame({shotId, includeImage: true})` 查验面部、手部与景别；
3. 调用 `manage_subtitles({action: "auto_from_shots"})` 按渲染后各 Take 的精确实际时长重新生成时间轴，并可调用 `manage_subtitles({action: "export_srt"})` 核对最终字幕。

## Step 6：-14 LUFS 混音+字幕成片交付 / DirectCut 精剪
- 直接成片：调用 `export_rough_cut({burnSubtitles: true, embedSubtitles: true, normalizeLoudness: true, bgmPath, bgmVolume: 0.18})`，随后调 `verify_media_qa({path})` 验证 `decodeXerrorOk === true` 且 `avDriftMs <= 30.0`。
- 送入精剪：调用 `export_to_directcut({roomPath})` + `open_in_directcut({roomPath})` 在 DirectCut 中完成高级转场、文字动效与成片输出。
