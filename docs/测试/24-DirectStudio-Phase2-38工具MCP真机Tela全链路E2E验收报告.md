# DirectStudio Phase 2：38 工具 MCP 与真机 Tela 全链路 E2E 验收报告

> **测试日期**：2026-12-16  
> **测试环境**：Windows 11 x64、`NVIDIA RTX PRO 6000 Blackwell Workstation Edition`（`97859 MiB` VRAM, `sm_120`）、`Tela v0.5.21`、DirectCut 内置 LGPL FFmpeg `9.1`（`h264_nvenc`）  
> **覆盖范围**：`native/studio` + `native/studio_mcp` + `native/studio_cli` + `scripts/studio-mcp-e2e-selftest.mjs`

---

## 一、四项验收门禁总览

| 门禁 | 执行命令 | 实测结果 | 状态 |
| :--- | :--- | :--- | :---: |
| **C++20 零警告编译** | `pnpm studio:build:native` | MSVC 19.50 `/W4 /utf-8 /EHsc` 0 Error / 0 Warning | **PASS** |
| **DirectStudio 无头自测** | `pnpm studio:selftest` | **`20 / 20 passed, 0 failed`**（含 38 工具 Schema、事务回滚、403 DNS Rebinding、`.room` 往返与真机 `tela doctor`） | **PASS** |
| **38 工具真机 Tela MCP E2E** | `pnpm studio:test:mcp` | **`called=38/38 missing=none`** + `--mcp` Stdio 双传输通过 + FFmpeg QA + DirectCut `.room` 校验 | **PASS** |
| **DirectCut 既有全栈回归** | `pnpm selftest` | **`274 / 274 passed, 0 failed`**（零回归） | **PASS** |

---

## 二、真机 E2E 实测关键环节与耗时记录（零 Mock）

完整运行日志见 [studio_mcp_e2e_run.log](file:///E:/codexproject/%E8%87%AA%E5%8A%A8%E5%89%AA%E8%BE%91/outputs/studio_mcp_e2e_run.log)，视觉验收图见 [qa_s01_contact_sheet.png](file:///E:/codexproject/%E8%87%AA%E5%8A%A8%E5%89%AA%E8%BE%91/outputs/studio_mcp_e2e/qa_s01_contact_sheet.png) 与 [qa_s01_draft_vs_refine.png](file:///E:/codexproject/%E8%87%AA%E5%8A%A8%E5%89%AA%E8%BE%91/outputs/studio_mcp_e2e/qa_s01_draft_vs_refine.png)。

1. **安全门禁与协议握手**：
   - `GET /health`、`Host: evil.attacker.com` 与 `Origin: https://evil.attacker.com` 均严格返回 **`403 Forbidden`**；
   - `initialize`（`serverInfo.name = "directstudio"`）与 `tools/list` 精确返回 **38 个唯一工具**；
   - `directstudio-cli.exe --mcp` Stdio 模式实测 `initialize` 与 `tools/list`（`38` 工具）同步通过。
2. **Tela 常驻池管理 & 三卡资产闭环**：
   - `manage_tela_workers` 启动 `ideogram` 常驻（`7.17s` 就绪）、查询存活并安全停止清理显存；
   - `generate_asset_image` 真机调用 `Ideogram 4.6 dev INT8 + Skin LoRA(:fold)` 8 步出图（`10.52s`, `1024×1024`）；
   - `upscale_media` 走隔离 `RelayVSR x2` 超分至 `2048×2048`（`2.68s`, `deloadSafe=true`）；
   - `bake_refmod` 真机调用 `tela refmod` 烘焙概念包 `.safetensors`（`1.23s`）。
3. **FreeVideo 两阶段工作流（Draft → Refine）与取消测试**：
   - `lint_h3_prompt` 与 `set_shot_prompt(strictLint=true)` 成功拦截 `CFG=1.0` 负向词并对齐 `49→56` 帧 / `272→288` 像素；
   - `render_shot_draft`（`I2VA 960×544 turbo4 22f` + 原生音频）：**`17.11s`** 出片；
   - `refine_shot`（`balanced_latent_up`, `--latent-upscaler` 异步入队 + `wait_for_jobs`）：**`25.00s`** 输出 **`1920×1088`** 有声 MP4，回调自动写入 Take；
   - `batch_render_shots` + `cancel_job` 验证 JobObject 干净取消（`0.15s`）。
4. **FFmpeg 质检、48kHz 粗剪拼装与 DirectCut `.room` 联动**：
   - `get_shot_contact_sheet`（3×2 接触表 `0.38s`）、`compare_takes`（左右 `hstack` 对比 `0.47s`）与 `verify_media_qa`（`decodeXerrorOk=true`, `avDriftMs <= 30ms`）全绿；
   - `export_rough_cut` 通过内置 LGPL `h264_nvenc` + `48kHz` `aresample` concat 拼接 2 段不同格式素材为 `1920×1088` 有声 MP4（`1.28s`, `audioSr=48000`, `decodeXerrorOk=true`）；
   - `export_to_directcut` 写出 [e2e_to_directcut.room](file:///E:/codexproject/%E8%87%AA%E5%8A%A8%E5%89%AA%E8%BE%91/outputs/studio_mcp_e2e/e2e_to_directcut.room) 并通过 `directcut::load_room_file` 双向校验。

---

## 三、本轮暴露与修复的工程问题

1. **Windows ANSI `argv` 中文路径乱码**：修复 `studio_cli/src/main.cpp`，改用 `CommandLineToArgvW(GetCommandLineW())` 转 UTF-8，根治中文目录 `--workspace` 启动崩坏；
2. **LGPL FFmpeg 编码器适配**：DirectCut 随附的 FFmpeg `9.1` 严格按 LGPL 编译（无 GPL `libx264`），`export_rough_cut` 已切换为优先 `h264_nvenc` 并支持自动降级 `libopenh264` / `mpeg4`。
