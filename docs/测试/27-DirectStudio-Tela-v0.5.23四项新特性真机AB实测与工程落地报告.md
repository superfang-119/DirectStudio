# DirectStudio × Tela v0.5.23 四项新特性真机 A/B 实测与工程落地报告

- **日期**：2026-12-17
- **工程路径**：`E:\codexproject\DirectStudio`
- **基础版本**：Tela `v0.5.23`（`sfumato tela 0.5.23 (abi v5)`, `cu134`, `SHA256SUMS.txt` 校验 `7b345092fd3275c417b1a3fb90b2b7b94cc9ca97d015395399b573aedf60bc0a`）
- **实测基准目录**：`outputs/tela_0523_bench/`（`run_bench_0523.py`、`results.json`、`board_portrait.png`、`board_action.png`）

---

## 一、实测结论总览（先真机 A/B 对照，后择优入库）

在固定同 Seed、控制变量（RTX PRO 6000 Blackwell Workstation Edition 96GB）条件下，对 Tela `v0.5.23` 四项核心升级逐一完成真机对比实测与像素级拼板核验，结论如下：

| 评测项 | 实测对比结果 | 关键量化指标 / 伪影观测 | 工程落地决策 |
| :--- | :--- | :--- | :--- |
| **1. `bt709` 色彩空间 VUI 标签** | `p1 (v0.5.21)` VUI 为空，`p2 (v0.5.23)` 显式写入 `bt709/bt709/bt709` | DiT 耗时基本持平（`18.51s` vs `18.70s`），跨版本像素一致性 `PSNR = 43.776 dB` | **全量启用**：默认引擎已升级至 `v0.5.23`，自动获得规范化 `bt709` VUI 标签 |
| **2. 视频 VAE 量化路径核验** | 磁盘 `minimax_h3_video_vae_fp16.safetensors` (`3024.7 MB`) 与 `int8_convrot` 同尺寸；`v0.5.23` 显式拦截 `--quant vae-video-dec=fp16` (`p3_v0523_vaefp16.log`) | `vae-video-dec=int8:bf16` 正常运行，`vae=2.34s`，与基线 `PSNR = 44.658 dB` | **保持现状**：保留 `vae-video-enc=fp16`（worker 侧）与 `v0.5.23` 默认安全回退，不强推 `vae-video-dec=fp16` |
| **3. `--spectral on / fixed` 频域加速** | DiT 步时缩短约 `~34%`（人像 `18.70s -> 12.28s`，动作 `16.39s -> 10.09s`） | **严重画质退化**：被迫关闭 `cuda_graph`（`cuda_graph=OFF(spectral_trace)`）；构图与五官明显偏移（`PSNR ~11.4–13.6 dB`）；人像背景出现亮条纹伪影与额头油光高光（`p4`）；动作场直接丢失核心道具（`a2/a3` 中 `long wooden staff` 消失） | **明确封禁**：严格禁止在 `build_serve_payload_safe` 与 `build_tela_render_args` 默认管线注入 `--spectral` |
| **4. `tela serve` 请求级动态切换 LoRA** | 常驻 `tela serve` 进程内通过 HTTP 请求 `options` 动态挂载 `"lora=Motion_Repair_V2.safetensors:0.55"` | 零进程重启、零 32B 文本编码器驱逐：`s1_default_lora` (`dit=3.08s, total=4.81s, peak_vram=51.85GiB`) vs `s2_per_req_lora_switch` (`enc=0.00s, dit=3.03s, vae=1.08s, total=4.24s, peak_vram=52.83GiB`，首次编译壁钟 `13.166s`，输出特征与默认不同且无 32B TE 重载) | **核心落地**：打通 C++20 `serve` 视频/图像请求级动态 LoRA 注入、默认 LoRA 去重及 UI 分镜 LoRA 选择器 |

---

## 二、工程落地改动清单

### 1. C++20 `tela serve` 请求级动态 LoRA 与安全守卫
- **[`native/studio/src/prompt_compiler.cpp`](../../native/studio/src/prompt_compiler.cpp)**：
  - 新增 `is_default_serve_worker_lora` 与 `append_serve_lora_option`，在 `build_serve_payload_safe` 中同时支持 `ShotMode::Image` 与视频模式的请求级 `"lora=<path>:<strength>"` 注入。
  - 针对常驻 Worker 启动时已加载的默认 LoRA（Image 默认 `ID46dev_NB3_000001400.safetensors`、Video 默认 `minimax_h3_fl2v_turbo_4step_v1.0_768p_comfyui_bf16.safetensors`）做精确去重，避免 `tela serve` 输出 `duplicate LoRA skipped` 告警。
  - 保留 `allow_upscaler_in_serve` 防驱逐报错门禁，并在源码注释与逻辑中固化**禁止注入 `--spectral` / `spectral=`** 守卫。
- **[`native/studio/src/tela_runtime.cpp`](../../native/studio/src/tela_runtime.cpp)**：
  - `try_render_image_via_serve` 放开 `!shot.lora_path.empty()` 限制，使带自定义 LoRA 的 `ideogram_4_6` T2I 分镜同样可走常驻 `ideogram` serve worker。
  - `try_render_video_via_serve` 直接复用 `build_serve_payload_safe(effective, false)` 构造 payload（消除重复逻辑），自动继承请求级 LoRA 切换、默认 LoRA 去重与 `--spectral` / `upscaler` 守卫。

### 2. 前端分镜级动态 LoRA 选择器与类型扩展
- **[`apps/studio/src/shared/studioTypes.ts`](../../apps/studio/src/shared/studioTypes.ts)**：
  - 在 `StudioShot` 接口中补充 `loraPath?: string` 与 `loraStrength?: number` 可选字段。
- **[`apps/studio/src/renderer/src/components/ShotInspector.tsx`](../../apps/studio/src/renderer/src/components/ShotInspector.tsx)**：
  - 在 `Refine 精修档位` 上方新增紧凑的分镜级动态 LoRA 控件组（`data-testid="shot-lora-select"` 与 `data-testid="shot-lora-strength"`），直接枚举 `hwStatus?.discoveredLoras` 并通过 `onPatchShot` 实时写入工程状态（强度范围 `0.10..1.50`）。

### 3. 自测增量与门禁覆盖
- **[`native/studio_cli/src/main.cpp`](../../native/studio_cli/src/main.cpp)**：
  - 新增自测 `#37 perf.v0523_serve_per_request_lora_and_no_spectral`，校验视频/图像自定义 LoRA 注入格式、默认 Worker LoRA 去重、`allow_upscaler_in_serve` 拦截及 `build_tela_render_args` 不包含 `--spectral`。

---

## 三、全量回归验证结果

| 验证项 | 命令 | 结果 | 日志文件 |
| :--- | :--- | :--- | :--- |
| 原生引擎 & N-API 编译 | `pnpm build:native && pnpm build:addon` | 退出码 `0` | `outputs/v0523_landing_build.log` |
| C++ 核心自测套件 | `pnpm selftest` | `STUDIO SELFTEST OK (37/37 passed, 0 failed)` | `outputs/v0523_landing_build.log` |
| TypeScript 类型与构建 | `pnpm typecheck && pnpm build` | 退出码 `0` | `outputs/v0523_landing_build.log` |
| 前端单元测试 | `pnpm test:unit` | `# pass 8 / # fail 0` | `outputs/v0523_landing_build.log` |
| MCP 服务自检 | `pnpm mcp:check` | `DIRECTSTUDIO MCP CHECK PASS (44 tools, 7 resources)` | `outputs/v0523_landing_build.log` |
| Studio UI 全链路 E2E | `pnpm test:ui` | `17 passed, 0 failed (28.81s)` | `outputs/ui_e2e_v0523_landing.log` |
| 合规禁用词扫描 | `rg -in` 全仓源码与文档扫描 | 零违规引用（仅 `studio.test.ts` 断言正则保留检测规则） | 终端实测返回 |
