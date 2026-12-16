# DirectStudio Phase 4 验收报告：CDP 点击级 UI、DirectCut 双向联调压测与 Windows 独立打包

> **结论**：DirectStudio Phase 4 全量交付物已通过真机实测与零回归四门禁验收，Windows 独立安装包（NSIS + Portable）已隔离输出至 `dist-studio/` 并完成脱离源码树冷启动视觉验证；既有 `DirectCut`（`dist/` 与 `274/274` 门禁）零破坏。

---

## 一、交付物清单与运行时加固

1. **打包运行时路径与 Win32 UTF-8 修复**
   - [tela_runtime.cpp](../../native/studio/src/tela_runtime.cpp)：`resolve_ffmpeg_tool()` 补充 `resources/native/` 与 `resources/ffmpeg/bin/` 查找路径；`read_env_str()` 改为 `GetEnvironmentVariableW` + `wide_to_utf8`，修复含中文工作目录写入 `DIRECTCUT_FFMPEG` / `DIRECTCUT_FFPROBE` 时 `std::filesystem` UTF-8 转换抛出 `ERROR_NO_UNICODE_TRANSLATION` 的问题。
   - [studio_addon.cpp](../../native/studio_addon/src/studio_addon.cpp)：`CallToolWorker::Execute()` 启用 `nlohmann::json::error_handler_t::replace` 兜底非 UTF-8 子进程日志字节。
   - [studioBridge.ts](../../apps/studio/src/main/studioBridge.ts)：在加载 `directstudio_core.node` 前自动注入随包/本地 FFmpeg 9.1 路径环境变量。
   - [index.ts](../../apps/studio/src/main/index.ts)：支持默认单实例锁（`DIRECTSTUDIO_ALLOW_MULTI_INSTANCE=1` 时允许隔离多开用于自动化测试）与自动绑定应用图标。
   - 桌面前端各核心组件：[App.tsx](../../apps/studio/src/renderer/src/App.tsx)（补充 `Escape` 键关闭任意弹窗及 `modal-*`/`studio-toast` `data-testid`）、[TopBar.tsx](../../apps/studio/src/renderer/src/components/TopBar.tsx)、[AssetSidebar.tsx](../../apps/studio/src/renderer/src/components/AssetSidebar.tsx)、[MonitorStage.tsx](../../apps/studio/src/renderer/src/components/MonitorStage.tsx)、[ShotInspector.tsx](../../apps/studio/src/renderer/src/components/ShotInspector.tsx)、[StoryboardDock.tsx](../../apps/studio/src/renderer/src/components/StoryboardDock.tsx)。

2. **品牌图标与自动化/打包工程配置**
   - [make-studio-icon.mjs](../../scripts/make-studio-icon.mjs)：零依赖生成 `apps/studio/build/icon.png`（1024×1024，`207,605` B）与 `apps/studio/build/icon.ico`（16..256 六尺寸 PNG-in-ICO，`61,192` B）。
   - [studio-ui-e2e-selftest.mjs](../../scripts/studio-ui-e2e-selftest.mjs)：纯 Node 22 WebSocket CDP 点击级 E2E 测试脚本，包含真实鼠标点击/键盘操作、PNG 像素统计、8 路并发 MCP 压测、403 DNS Rebinding 防护与无头 `directcut-cli --mcp-serve` 双向联调。
   - [electron-builder.yml](../../apps/studio/electron-builder.yml) 与 [studio-release.mjs](../../scripts/studio-release.mjs)：完全隔离输出至 `dist-studio/`，自动校验版本号三端一致性（`1.0.0`）并生成 `SHA256SUMS.txt`、`latest.yml` 与 `appcast.xml`。

---

## 二、12 项 CDP 点击级 UI 与 DirectCut 真实联调压测实测（`pnpm studio:test:ui`）

执行命令：`pnpm studio:test:ui`（日志：`outputs/p4_studio_ui.log`；带截图留痕：`outputs/p4_ui_e2e_step3.log`）

| 用例编号 | 实测结果 | 实测关键指标 |
|---|---|---|
| `STUDIO_UI.01_boot_and_5_regions_mounted` | **PASS** | 5 大区域非零挂载，3232×1901，`stdLuma=70.7`，`colors=361` |
| `STUDIO_UI.02_preloaded_project_media_and_pixels` | **PASS** | 预载 3 张资产缩略图完成加载，监视器 `S01 · Morning Turn` `stdLuma=79.1` |
| `STUDIO_UI.03_asset_tabs_and_search_filter` | **PASS** | 分类筛选 (`char=1`, `refmod=1`, `all=3`) + `LinZhixia` 搜索过滤与恢复 (`3`) |
| `STUDIO_UI.04_monitor_take_switch_and_split_compare` | **PASS** | `Draft (960p) <-> LatentUp (1920p)` 切换与卷帘对比模式开关通过 |
| `STUDIO_UI.05_director_inspector_cfg1_negative_lint` | **PASS** | 输入 `"no background music"` 触发 `CFG=1.0` 禁用告警，恢复正向词通过门禁 |
| `STUDIO_UI.06_add_reorder_delete_shot_and_undo_redo` | **PASS** | 分镜数 `2 -> 3 -> undo(2) -> redo(3) -> undo(2)` 全状态闭环 |
| `STUDIO_UI.07_timeline_view_and_queue_drawer` | **PASS** | 时间线 `V1`/`A1` 双轨 (`timelineClips=3`) 与渲染队列抽屉收展正常 |
| `STUDIO_UI.08_theme_toggle_dark_light_pixel_diff` | **PASS** | 暗黑 (`meanLuma=64.3`) 切换亮色 (`meanLuma=201.0`) 真实像素差异明显 |
| `STUDIO_UI.09_modals_mcp_tela_ai_card_and_esc` | **PASS** | MCP（`mcpBlocks=2`）/ Tela / AI 建卡三大弹窗点击打开与 `Escape` 关闭正常 |
| `STUDIO_UI.10_monitor_contact_sheet_and_qa_click` | **PASS** | 真实点击生成 `3×2` 接触表 PNG；真实点击 QA 输出 `QA PASS · 1920×1088 · Drift=0.333ms · XError=true` |
| `STUDIO_UI.11_directcut_live_bridge_and_concurrent_stress` | **PASS** | 8 路并发 JSON-RPC 全 200 OK；伪造 `Host` 返回 `403`；与真实 `directcut-cli --mcp-serve` 双向联调 `exportedShots=2, opened=true, dcClips=3` |
| `STUDIO_UI.12_zero_console_errors_and_uncaught_exceptions` | **PASS** | `exceptions=0, consoleErrors=0` |

- **截图留痕**：`outputs/studio_ui_e2e_shots/`（`01_initial_dark.png`、`02_split_compare.png`、`03_timeline_view.png`、`04_light_theme.png`）均已完成人工目视核验。

---

## 三、Windows 独立打包产物与脱离源码树冷启动验尸（`pnpm studio:dist:win`）

- 版本一致性预检（`pnpm studio:release:dry-run`）：`studioPkg=1.0.0, mcpEngine=1.0.0, mcpTransport=1.0.0` **PASS**。
- `dist-studio/` 打包实测产物：
  - `DirectStudio-1.0.0-win-x64-setup.exe`：`144,150,883` bytes（SHA-256: `a1a4639a13809b815a29660f5319c6c83930e8c6b982cac75cda9251c2e5cda0`）
  - `DirectStudio-1.0.0-win-x64-portable.exe`：`128,440,944` bytes（SHA-256: `6a4bfae13184c6a12b15f32fea9b4dd435f14d274dd5a8ba7c93b1370c2717f9`）
  - `win-unpacked/resources/native/`：已打包 `directstudio_core.node`（`1,211,904` B）、`directstudio-cli.exe`（`994,816` B）、内置 FFmpeg 9.1 LGPL（`ffmpeg.exe`、`ffprobe.exe` 及 7 枚 `av*/sw*` 动态库）。
  - 元数据：`SHA256SUMS.txt`、`latest.yml`、`appcast.xml`。
- **脱离源码树冷启动**：以 `$env:TEMP` 为工作目录直接运行 `dist-studio/win-unpacked/DirectStudio.exe` 加载 `e2e_pilot.dstudio`，退出码 `0`，生成 `outputs/studio_packaged_smoke.png`（`2,378,198` B），目视核验 GPU 体检胶囊、MCP 38 状态、三卡缩略图与视频监视器完整渲染。

---

## 四、全量四门禁零回归终验（打包与全部修复完成后串行执行）

| 门禁命令 | 实测结果 | 日志文件路径 |
|---|---|---|
| `pnpm studio:selftest` | **20/20 passed, 0 failed (`STUDIO SELFTEST OK`)** | [p4_studio_selftest.log](../../outputs/p4_studio_selftest.log) |
| `pnpm studio:test:unit` | **4/4 pass, 0 fail** | [p4_studio_unit.log](../../outputs/p4_studio_unit.log) |
| `pnpm studio:test:ui` | **12 passed, 0 failed (`STUDIO UI E2E SELFTEST OK`, 13.96s)** | [p4_studio_ui.log](../../outputs/p4_studio_ui.log) |
| `pnpm selftest` (DirectCut) | **274 passed, 0 failed (`SELFTEST OK`)** | [p4_directcut_selftest.log](../../outputs/p4_directcut_selftest.log) |
