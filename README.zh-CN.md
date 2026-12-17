<div align="center">

<img src="apps/studio/build/icon.png" alt="DirectStudio Logo" width="108" />

# DirectStudio

**开源本地优先 C++20 AI 自媒体制片工作台 —— 44 工具原生 BYOA Headless MCP、无限画布 DAG、本地配音口型同步、Draft→1088p 分级调度，以及与 [DirectCut](https://github.com/superfang-119/DirectCut) 的无损 `.room` 一键联动。**

[![Release v1.0.0](https://img.shields.io/badge/Release-v1.0.0-ff4a1c?style=for-the-badge&logo=github)](https://github.com/superfang-119/DirectStudio/releases/tag/v1.0.0)
[![Windows x64](https://img.shields.io/badge/Download-Windows%20x64-0078d6?style=for-the-badge&logo=windows)](https://github.com/superfang-119/DirectStudio/releases/tag/v1.0.0)
[![MCP Tools 44/44](https://img.shields.io/badge/MCP%20Tools-44%2F44%20(100%25)-10b981?style=for-the-badge)](https://github.com/superfang-119/DirectStudio/releases/tag/v1.0.0)
[![License GPLv3 OR Commercial](https://img.shields.io/badge/License-GPLv3%20%2F%20Commercial-3b82f6?style=for-the-badge)](LICENSE)

[下载 v1.0.0 安装包](https://github.com/superfang-119/DirectStudio/releases/tag/v1.0.0) ·
[核心特性](#-为什么选择-directstudio) ·
[30 秒接入 AI 智能体](#-30-秒接入-ai-智能体4444-mcp-12-宿主原生-byoa) ·
[从源码构建](#-从源码构建windows-x64) ·
[兄弟剪辑器 DirectCut](https://github.com/superfang-119/DirectCut) ·
[English](README.md)

<br />

<img src="docs/assets/studio-workspace.jpg" alt="DirectStudio 桌面工作台 — 三卡资产库、监视器、导演参数检查器与 11 体裁故事板" width="100%" />

<sub><em>DirectStudio 暗房风工作台（<code>#090a0c</code> / <code>#ff4a1c</code>）：三卡参考库、多 Take 监视器、实时 CFG=1.0 正向词门禁检查器与故事板/时间线双视图 100% 本地运行。</em></sub>

</div>

---

## ✨ 为什么选择 DirectStudio？

传统 AI 视频工作流往往分散在零碎的脚本、网页端抽卡与手动文件搬运中。**DirectStudio** 作为 **[DirectCut](https://github.com/superfang-119/DirectCut)** 的官方同系列 AI 前期制片工作台，基于 **C++20 + Node-API v8 + Electron 35 + React 19** 构建，让人类导演与外部 AI 智能体在同一块实时画布上协同制片：

- 🤖 **原生 BYOA，用编程 Agent 执导整部短剧（44 / 44 Headless MCP + 7 Resources）**：支持 **GPT-6.3 Astra / Codex**、**Claude Code**、**DeepSeek（DSH）**、**Antigravity**、**WorkBuddy**、**OpenCode**、**Cursor**、**Gemini CLI** 与 **Kimi Code**，既可外部通过 `:47921/mcp` / `--mcp` 接入，也能在桌面端 **「🤖 BYOA 导演」** 抽屉直接驱动本机 CLI 流式执导！涵盖整部短剧原子搭架（`build_drama_workflow`）、乐观锁无限画布 DAG（`get_canvas_graph` / `mutate_canvas_graph`）、多模态 Base64 读帧（`includeImage: true`）、48kHz 本地配音（`synthesize_voiceover`，自动路由 IndexTTS 2.5 / VoxCPM2 / Windows SAPI）、Tela `--audio` 口型同步（`apply_lip_sync`）、SRT 字幕编排（`manage_subtitles`）与 `-14 LUFS` BGM 混音 + libass 字幕烧录/封装成片（`export_rough_cut`），内置批量原子回滚与 HTTP `403` DNS Rebinding 防护。
- 🕸️ **交互式无限画布（`🕸 无限画布`）与 12 宿主便携导演技能包**：提供拖拽平移缩放的 SVG 无限画布视图，统一编排角色/道具/场景卡、48kHz 配音 WAV、分镜节点、字幕轨与成片交付；附带 `skills/directstudio-director` 与 `skills/directstudio-short-drama` 便携技能，可通过 `pnpm setup:mcp -- --host <id> --install-skills` 一键部署至 12 类编程宿主。
- 🎞️ **四大 AI 视频生成模态全打通（文生 · 图生/首尾帧 · 参考图 · 参考动作 × 时长 · 分辨率 · 6 比例）**：在导演参数检查器内一键切换 **文生视频（`t2va`）**、**图生视频（`i2va` / `fl2va` 首尾双帧锚定）**、**参考图生视频（`ref2va` 多卡 `<Picture N>` + `<RefMod>` + `--ref-cache dna` 缓存）** 与 **参考动作生视频（`motion2va`）**；动作迁移双引擎原生支持 **OmniRef 视频动作特征驱动（`0.25mp` + 跟随参考声轨/节奏）** 与 **Fun ControlNet Union（自动 FFmpeg 提取 Canny 轮廓引导视频 + 强度/截止步可调）**；全模式支持 **时长（`2s/3s/5s/8s/10s/15s` 自动对齐 `17k+5` 帧）**、**分辨率档位（`480p / 544p / 768p / 1080p / 自定义`）** 与 **6 种比例（`16:9 / 9:16 / 1:1 / 4:3 / 3:4 / 21:9`）**。
- 🎨 **独立 AI 绘图工作台（文生图 & 图片编辑 × 分辨率档位 × 8 种宽高比）**：顶栏一键切换「🎬 视频制片 / 🎨 AI 绘图 / 🔍 超分放大」三栏暗房界面，主力原生支持 **[MiniMax-H3-Image](https://huggingface.co/Comfy-Org/MiniMax-H3-Image)** 与 **[Ideogram 4.6 dev](https://huggingface.co/ideogram-ai/Ideogram-4.6-dev-Comfy)**（自动识别 `INT8` / `BF16` / `W4A8` / `NVFP4` 多精度并匹配对应 Text Encoder 与 VAE）；完整覆盖 **文生图（`t2i`）**、**指令式图片编辑（`--ref` / Ideogram `--snapback on` 背景像素锁定）**、**画笔局部蒙版重绘（`--canvas` + `--mask` + `--denoise`）** 及 **原图 vs 编辑前后卷帘对比**；提供 `720p / 1K / 1.5K / 2K / 自定义` 分辨率档位与 `1:1 / 16:9 / 9:16 / 3:4 / 4:3 / 2:3 / 3:2 / 21:9` 宽高比联动、一键超分与直转 `I2VA` 视频镜头。

### 支持的两大开源图片模型与目录规范（`TELA_MODELS` / `COMFYUI_MODELS`）

DirectStudio 会自动扫描本地模型目录并根据权重文件名动态匹配 `--quant dit=...` 精度参数：

| 模型 | 官方 Hugging Face 仓库 | 扩散主模型（`diffusion_models/`） | 文本编码器（`text_encoders/`） | VAE（`vae/`） |
|---|---|---|---|---|
| **MiniMax-H3-Image** | [Comfy-Org/MiniMax-H3-Image](https://huggingface.co/Comfy-Org/MiniMax-H3-Image) | `minimax_h3_image_pruned_(int8_convrot\|bf16\|w4a8\|nvfp4).safetensors` | `qwen3vl_32b_minimax_h3_(nvfp4_awq\|int8_convrot\|bf16).safetensors` | `minimax_h3_image_vae_fp16.safetensors` |
| **Ideogram 4.6 dev** | [ideogram-ai/Ideogram-4.6-dev-Comfy](https://huggingface.co/ideogram-ai/Ideogram-4.6-dev-Comfy) | `ideogram_4.6_(int8_convrot\|bf16).safetensors` | `qwen3vl_8b_(int8_convrot\|bf16).safetensors` | `flux2-vae.safetensors` |
- ⚡ **自适应 Tela 显存隔离调度与双池热机加速（防 `deload` 驱逐，生图/视频最高提速 `5.6×–5.9×`）**：通过 `tela.exe --doctor` 自动体检硬件（30s TTL 缓存）；48GB+ 大显存支持一键启动 `Ideogram + H3` 双池常驻热机（`1.29s` 出 1024p 图、`4.89s` 出 544p 有声视频），同时严格隔离像素超分与生成池杜绝 `deload` 重载惩罚，并开启 `--cuda-graph auto`、`--spark-reblock-reuse on`、`--preload-codecs on` 与 SHA-256/`ffprobe` 缓存。
- 🛡️ **全工程 5 维发射前巡检、跨镜连戏编译与指纹增量复用**：自动对齐 `17k + 5` 帧网格与 32px 分辨率、拦截 `CFG=1.0` 禁用负向词；内置 **`lint_h3_prompt(scope='project')` 发射前巡检**、相邻同场 **`cutToNext` (`action` / `reaction`) 跨镜连戏双向编译**、**连戏对比条导出**，以及基于 **SHA-256 输入指纹** 的未改动镜头自动复用，避免修改单镜重跑全片。
- 🎛 **6 维导演预设卡、6 套剧种模板与 `.dstudio.zip` 便携归档**：内置「角色 / 风格 / 配色 / 构图 / 节奏 / 相机」6 维 H3 正向词卡、6 套开箱本地 Tela 模板（竖屏短剧 / 国风漫剧 / MV / 广告 / `Motion2VA` / A/B 对比）、自包含 `.dstudio.zip` 便携打包导入、**5 项标准 MCP Resources**（`directstudio://skills/*` 与实时工程状态）及一键多 Agent 配置（`pnpm setup:mcp` / `pnpm mcp:check`）。
- 🔍 **独立 2D / 3D 超分放大工作台（RelayVSR 2×/4× 与 SeedVR2 3B/7B/7B Sharp）**：顶栏新增「🔍 超分放大」三栏暗房（同步提供 `directstudio-cli --upscale` 与 MCP `upscale_media`），同时支持 2D 图片与 3D 视频放大；自动探测本地 `RelayVSR 2×/4×` 与 `SeedVR2 3B/7B/7B Sharp` 权重及专用 VAE（自动忽略未完成的 `.download` 残片），支持 `1.25×–4×` 倍率、`INT8/BF16`、`color-fix=lab|wavelet|adain|off`、RelayVSR `interval=15/49`、`tile/batch`、`--vram-budget 3gb` 极限流式省显存、前后卷帘对比及防驱逐隔离执行。
- 🐱 **Draft 544p → Refine 1088p + Inline Kitty Preview**：支持 544p 抽卡与 1088p / SeedVR2 7B 卷帘对比、原生集成 Tela `--preview on` / `TELA_PREVIEW_PROTO=kitty` 实时进度 HUD 预览流，并提供 CLI（`directstudio-cli --kitty-preview`）与 MCP（`inspect_asset_frame(kittyPreview=true)`）标准 Kitty Graphics Protocol（`\x1b_G...;\x1b\\`）终端内联预览。
- 🔄 **无损一键送入 DirectCut 精剪**：内嵌 `directcut_core_lib` 双向校验 `.room` 导出，支持一键通知运行中的 [DirectCut](https://github.com/superfang-119/DirectCut) 自动加载时间轴进行转场、12 种文字动效、调色与 `-14.0 LUFS` 母带交付。

---

## 🎬 实机效果展示

<table>
  <tr>
    <td width="50%">
      <img src="docs/assets/split-compare.jpg" alt="Draft 544p 与 Refine 1088p 卷帘对比" width="100%" />
      <p align="center"><sub><b>监视器实时卷帘对比</b> — 同镜头下直接拖动对比 544p Draft 与 1088p Refine 细节差异。</sub></p>
    </td>
    <td width="50%">
      <img src="docs/assets/genre-11-showreel.jpg" alt="11 大自媒体体裁本地 AI 素材库与 DirectCut 混剪" width="100%" />
      <p align="center"><sub><b>11 大自媒体体裁本地实测</b> — MV、舞蹈、武术、数字人、广告、短剧、舞台剧、宣传片、教学视频、3D 动画与文艺片全本地生成并送入 DirectCut 精剪交付。</sub></p>
    </td>
  </tr>
</table>

---

## 🚀 快速开始（Windows x64）

### 方式一：直接下载安装包
1. 前往 **[Releases v1.0.0](https://github.com/superfang-119/DirectStudio/releases/tag/v1.0.0)** 下载 **`DirectStudio-1.0.0-win-x64-setup.exe`** 或免安装便携版 **`-portable.exe`**。
2. 本地配置好 **[Tela](https://github.com/sfumato-ai/tela)**（`v0.5.23+`，已落地 `tela serve` 请求级动态 LoRA 切换与禁用 `--spectral` 守卫，位于 `PATH` 或通过环境变量 `DIRECTSTUDIO_TELA_EXE` 指定）。
3. 启动 **DirectStudio**——内置 FFmpeg 9.1（GNU LGPL v3.0）与 `:47921/mcp` 通道自动就绪。

### 方式二：30 秒接入 AI 智能体（44/44 MCP · 12 宿主原生 BYOA）

在 **Codex (GPT-6.3 Astra)**、**Claude Code**、**DeepSeek（DSH）**、**Antigravity**、**WorkBuddy**、**Cursor**、**OpenCode**、**Gemini CLI** 或 **Kimi Code** 中填入 HTTP 地址即可直连桌面实时工作台（也可在顶栏点击「🤖 BYOA」直接调度本机已安装的编程 Agent）：

```json
{
  "mcpServers": {
    "directstudio": {
      "url": "http://127.0.0.1:47921/mcp"
    }
  }
}
```

也可直接执行一键配置命令 `pnpm setup:mcp -- --host agy --install-skills`（支持 12 宿主：`agy` / `codex` / `claude` / `claude-desktop` / `dsh` / `workbuddy` / `cursor` / `opencode` / `gemini` / `kimi` / `hermes` / `qwen`，自动写入 MCP 并安装 `skills/directstudio-*` 导演技能）并使用 `pnpm mcp:check` 校验 44 工具与 7 项 MCP Resources，或手动以无头 Stdio 模式接入：

```json
{
  "mcpServers": {
    "directstudio": {
      "command": "E:\\path\\to\\DirectStudio\\native\\build-studio\\studio_cli\\Release\\directstudio-cli.exe",
      "args": ["--mcp"]
    }
  }
}
```

---

## 🛠️ 从源码构建（Windows x64）

**环境要求**：Windows 10/11 x64、Node.js 22+、`pnpm` 9+、CMake 3.24+、Visual Studio 2022/2026 C++20 编译工具链。

```powershell
# 1. 安装依赖并拉取原生三方库（nlohmann/json + FFmpeg 9.1 LGPL）
pnpm install
pnpm deps:native

# 2. 编译 C++20 CLI、Node-API v8 原生插件与 Electron React 前端
pnpm build:native
pnpm build:addon
pnpm build

# 3. 运行核心自测、前端单测与硬件体检
pnpm selftest
pnpm test:unit
pnpm doctor

# 4. 启动桌面工作台（或直接双击 start-directstudio.bat）
pnpm dev

# 5. 打包 Windows NSIS 安装包与 Portable 便携版至 ./dist-studio
pnpm dist:win
```

---

## 📄 作者、版权与开源协议

- **作者与版权持有人**：**方知微 (Fang Zhiwei)** / [@superfang119](https://github.com/superfang-119)
- **双许可协议**：与 [DirectCut](https://github.com/superfang-119/DirectCut) 一致，遵循 **`GPL-3.0-or-later OR Commercial`**（详见 [LICENSE](LICENSE)、[COMMERCIAL_LICENSE.md](COMMERCIAL_LICENSE.md)、[TRADEMARKS.md](TRADEMARKS.md) 与 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)）。
- 创作者使用 DirectStudio 创作导出的音视频成片、静帧图像及 `.dstudio` / `.room` 工程文件 **100% 归创作者所有**，不受 GPL 传染。
- 随包 FFmpeg 9.1 动态库严格采用 **GNU LGPL v3.0**（无 GPL/nonfree 编码器）；外部本地 AI 推理程序与用户自备权重独立受其上游开源/模型协议约束。
