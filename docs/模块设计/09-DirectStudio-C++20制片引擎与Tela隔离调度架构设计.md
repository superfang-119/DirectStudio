# DirectStudio C++20 制片引擎与 Tela 隔离调度架构设计

> **对应库**：`native/studio`（`directstudio_core_lib`）+ `native/studio_cli`（`directstudio-cli.exe`）  
> **复用底层**：链接 `directcut_core_lib`（`.room` 序列化与 UTF-8 路径原语）与 `nlohmann/json`。

---

## 一、分层模块架构

```text
apps/studio (Phase 3 Electron + React 19)
       │ Node-API v8 (directstudio_core.node)
       ▼
native/studio_mcp (Phase 2: 38 工具 Streamable HTTP :47921 + Stdio)
       │
       ▼
native/studio (Phase 1 C++20 Core)
  ├── studio_types      (.dstudio 数据结构、JSON 双向序列化与原子读写)
  ├── studio_model      (200 步 Undo/Redo、事务回滚、资产/分镜/Take 状态机)
  ├── prompt_compiler   (17k+5 网格、32px 对齐、H3 负词 Lint、防 deload 载荷构建)
  ├── tela_runtime      (Windows CreateProcessW + JobObject、WinHTTP、显存自适应规划、RenderJobQueue)
  └── directcut_bridge  (直连 directcut_core_lib 导出 .room 与 HTTP 唤醒 DirectCut)
```

---

## 二、Tela 隔离调度与显存规划器（96GB 零驱逐 vs 8–24GB 流式）

经 RTX PRO 6000 (96GB) 与 `Tela v0.5.21` 实证：在 `tela serve` 单次生成请求内串联 pixel `--upscaler`（如 RelayVSR / SeedVR2），哪怕剩余显存高于 90GB，引擎仍会硬执行 `upscaler deloaded base generator` 卸载主模型与 `Qwen3-VL-32B` 文本编码器，导致二次请求暴涨 ~20 秒重载延迟。

### `ExecutionPlan` 决策矩阵

| 显卡可用显存 | 策略模式 (`ExecutionMode`) | `tela serve` 策略 | 超分 / 精修策略 |
| :--- | :--- | :--- | :--- |
| **`>= 48 GiB`**（如 96GB） | `high_vram_split_workers` | 主模型（Ideogram / H3）独立常驻，**禁止在 `serve` 请求里夹带 pixel `upscaler`** | 1088p 日常精修走同一 H3 管线 `--latent-upscaler`（零驱逐）；像素级超分 (`RelayVSR`/`SeedVR2 7B`) 交独立 `tela render` 进程 |
| **`24–48 GiB`** | `balanced_split` | 主模型单常驻，请求前后按需释放冗余缓冲 | 串行执行 `tela render` 超分 |
| **`< 24 GiB`**（如 8–16GB） | `low_vram_serial_budget` | 不长期多卡常驻，按任务启停并加 `--vram-budget` | 自动追加 `--vram-budget 3gb/6gb/8gb` 开启 Tela 流式卸载 |

---

## 三、Prompt & CLI 防坑编译器（固化实证规则）

1. **网格与尺寸**：`align_h3_frames()` 将视频帧数吸附至 `[5, 362]` 区间内的 `17k + 5`；`align_dim_32()` 确保长宽为 32 的整数倍（满足 `--latent-upscaler` 要求）。
2. **Ideogram 打包 Bug 规避**：严禁生成 `--preset ideogram4.6`，必须显式拼装 `--checkpoint`、`--text-encoder`、`--vae`；LoRA 自动规范化为 `<abs_path>:<strength>:fold`。
3. **H3 `CFG=1.0` 负向词静态门禁**：扫描 `no music` / `no background music` / `no crying` / `no text` / `no subtitle` / `without ...` 等反向诱导词并报出精确错误/修改建议。
4. **SeedVR2 锁色护栏**：`Refine7B` 档强制附加 `:color-fix=lab` 防止暖色过冲；默认不选用已证实易爆白噪点的 `SeedVR2 3B`。

---

## 四、Windows 进程托管与 DirectCut 工程桥接

- **防僵尸进程**：`TelaRuntime` 使用 Windows `CreateProcessW` 配合 `CreateJobObjectW`（`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`），宿主异常退出时系统内核自动清理全部子进程（包含后台 `tela serve`）。
- **零损失 `.room` 导出**：`DirectCutBridge::export_to_directcut_room` 直接构建 `directcut::SavedDocument`，为每个有效镜头注册 `MediaAsset`，顺序生成 V1 视频 `Clip` 与配对 `link_id` 的 A1 音频 `Clip`，并写入镜头场次 `Marker` 与相对路径，最后调用 `directcut::save_room_file` 原子写出，再用 `directcut::load_room_file` 双向验证完整性。
