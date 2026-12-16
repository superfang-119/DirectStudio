# DirectStudio 四阶段实施路线图与 Phase 1 任务书

> **路线原则**：渐进式开发、每阶段严格自测闭环、零破坏既有 DirectCut `274/274` 与 `83/83` 门禁。

---

## 一、四阶段总体路线图

- **Phase 1（✅ 已完成）— C++20 制片引擎基座 + 独立无头 CLI**：文档归档、`native/studio` 静态库、`native/studio_cli`（`--doctor` / `--selftest`）、`.dstudio` 状态机、H3 防坑编译器、Tela 隔离调度、DirectCut `.room` 导出与零回归自测。
- **Phase 2（✅ 已完成）— 38 工具 C++20 MCP 控制中枢与真机 Tela E2E**：已落地 `native/studio_mcp`（Streamable HTTP `:47921/mcp` + Stdio `--mcp` + DNS Rebinding `403` 防护 + 原子回滚）与 `scripts/studio-mcp-e2e-selftest.mjs`（`called=38/38 missing=none` 全绿通过，验收报告见 [24-DirectStudio-Phase2-38工具MCP真机Tela全链路E2E验收报告.md](../测试/24-DirectStudio-Phase2-38工具MCP真机Tela全链路E2E验收报告.md)）。
- **Phase 3（✅ 已完成）— `apps/studio` 桌面工作台**：已完成 `directstudio_core.node`（Node-API v8 原生插件）、炭黑/橘红 Electron 35 + React 19 UI（三卡资产库、监视器/Draft vs Refine 卷帘对比、故事板墙/时间线、导演检查器与 `CFG=1.0` 正向门禁、渲染队列抽屉、一键送入 DirectCut）、`start-directstudio.bat`，并通过 `studio:typecheck`、`studio:test:unit`（4/4）、`studio:build`、Electron 实机截图视觉核验及双端零回归自测（`studio:selftest` 20/20 + `DirectCut selftest` 274/274）。
- **Phase 4（✅ 已完成）— CDP 点击级 UI 验收与独立打包**：已完成 Win32 UTF-8 环境变量读取修复、品牌图标生成器（`make-studio-icon.mjs`）、`pnpm studio:test:ui`（`12/12 PASS`，含 8 路并发与 DirectCut 真实双向联调）、Windows NSIS/Portable 独立打包至 `dist-studio/` 及脱离源码树冷启动验收，详见证照报告 [25-DirectStudio-Phase4-CDP点击级UI与DirectCut联调及独立打包验收报告.md](../测试/25-DirectStudio-Phase4-CDP点击级UI与DirectCut联调及独立打包验收报告.md)。

---

## 二、Phase 1 任务分解与验收清单（✅ 已完成并真机通过）

- [x] **T1.1 文档与索引归档**：创建需求、模块设计、路线图 3 份文档并同步 `INDEX.md`。
- [x] **T1.2 `.dstudio` 数据模型与状态机**：实现 `studio_types` 与 `studio_model`（200 步 Undo/Redo + `begin/commit/rollback` 原子事务 + 三卡/分镜/Take CRUD）。
- [x] **T1.3 H3/Tela 防坑编译器**：实现 `align_h3_frames`、`align_dim_32`、`lint_h3_prompt`、`build_tela_render_args` 与 `build_serve_payload_safe`（禁传 `upscaler` 防 `deload`）。
- [x] **T1.4 Windows `TelaRuntime`**：实现 `CreateProcessW` + `JobObject`、`WinHTTP` 封装、`doctor` 解析、96GB/低显存双模规划器与 `RenderJobQueue` 框架。
- [x] **T1.5 DirectCut `.room` 桥接**：链接 `directcut_core_lib` 实现 `export_to_directcut_room`、`verify_exported_room` 与 `notify_directcut_open`。
- [x] **T1.6 接入构建与双轨门禁验证**：
  - `pnpm studio:build:native`（0 Error，MSVC `/W4` 零警告通过）
  - `pnpm studio:selftest`（`16/16 passed, 0 failed`，含真机 `tela doctor` 验证）
  - `pnpm studio:doctor`（真机识别 `NVIDIA RTX PRO 6000 Blackwell Workstation Edition`、`97859 MiB`、`high_vram_split_workers`）
  - `pnpm selftest`（DirectCut 原有 `274/274` 自测 **0 回归**）
