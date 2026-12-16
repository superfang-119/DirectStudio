<div align="center">

<img src="apps/studio/build/icon.png" alt="DirectStudio Logo" width="108" />

# DirectStudio

**Open-source, local-first AI video production studio in native C++20 — 38-tool MCP control, 3-card asset library, Draft-to-1088p Tela orchestration, and lossless `.room` handoff to [DirectCut](https://github.com/superfang-119/DirectCut).**

[![Release v1.0.0](https://img.shields.io/badge/Release-v1.0.0-ff4a1c?style=for-the-badge&logo=github)](https://github.com/superfang-119/DirectStudio/releases/tag/v1.0.0)
[![Windows x64](https://img.shields.io/badge/Download-Windows%20x64-0078d6?style=for-the-badge&logo=windows)](https://github.com/superfang-119/DirectStudio/releases/tag/v1.0.0)
[![MCP Tools 38/38](https://img.shields.io/badge/MCP%20Tools-38%2F38%20(100%25)-10b981?style=for-the-badge)](https://github.com/superfang-119/DirectStudio/releases/tag/v1.0.0)
[![License GPLv3 OR Commercial](https://img.shields.io/badge/License-GPLv3%20%2F%20Commercial-3b82f6?style=for-the-badge)](LICENSE)

[Download v1.0.0](https://github.com/superfang-119/DirectStudio/releases/tag/v1.0.0) ·
[Features](#-why-directstudio) ·
[30s AI Agent Setup](#-30s-connect-your-ai-agent-3838-mcp) ·
[Build from Source](#-build-from-source-windows-x64) ·
[DirectCut Companion](https://github.com/superfang-119/DirectCut) ·
[简体中文](README.zh-CN.md)

<br />

<img src="docs/assets/studio-workspace.jpg" alt="DirectStudio Desktop Studio — 3-Card Assets, Monitor, Director Inspector with CFG=1.0 Lint, and 11-Genre Storyboard" width="100%" />

<sub><em>DirectStudio Desktop (`#090a0c` / `#ff4a1c` darkroom UI): 3-Card Assets, Monitor &amp; Take Switcher, Director Inspector, and Storyboard/Timeline running 100% locally.</em></sub>

</div>

---

## ✨ Why DirectStudio?

AI video workflows break when asset cards, prompt pitfall checks, VRAM scheduling, multi-take comparison, and NLE handoff live in scattered Python scripts. **DirectStudio** is the AI pre-production & generation companion to **[DirectCut](https://github.com/superfang-119/DirectCut)**, engineered in **C++20 + Node-API v8 + Electron 35 + React 19** so both creators and AI agents share the exact same live workspace.

- 🤖 **38 / 38 Full-Software MCP (`Streamable HTTP :47921/mcp` + `--mcp` Stdio)**: Create projects, generate multi-model 3-card assets, bake RefMod weights, compile pitfall-safe prompts, render Draft/Refine takes, run FFmpeg QA, and hand off directly to DirectCut—all protected by atomic batch rollback and HTTP `403` DNS Rebinding defense.
- 🎞️ **Four Complete AI Video Modes (T2VA · I2VA/FL2VA · Ref2VA · Motion2VA × Duration · Resolution · 6 Aspect Ratios)**: Switch seamlessly inside the Director Inspector between pure **Text-to-Video (`t2va`)**, **Image-to-Video (`i2va` / `fl2va` first/last-frame lock)**, **Reference-to-Video (`ref2va` multi-card `<Picture N>` + `<RefMod>` + `--ref-cache dna`)**, and **Motion-Reference-to-Video (`motion2va`)** with dual motion drivers (**OmniRef `0.25mp` video rhythm + audio sync** and **Fun ControlNet Union** with automatic FFmpeg Canny edge extraction), complete with **Duration presets (`2s / 3s / 5s / 8s / 10s / 15s` auto-snapped to H3 `17k+5` frames)**, **Resolution tiers (`480p / 544p / 768p / 1080p / Custom`)**, and **6 Aspect Ratios (`16:9 / 9:16 / 1:1 / 4:3 / 3:4 / 21:9`)**.
- 🎨 **Dedicated AI Image Studio (Text-to-Image & Image Editing × Resolution Tiers × 8 Aspect Ratios)**: Switch between Video Production and a 3-column AI Image Darkroom natively supporting **[MiniMax-H3-Image](https://huggingface.co/Comfy-Org/MiniMax-H3-Image)** and **[Ideogram 4.6 dev](https://huggingface.co/ideogram-ai/Ideogram-4.6-dev-Comfy)** across `INT8` / `BF16` / `W4A8` / `NVFP4` weights, supporting both **Text-to-Image (`t2i`)** and **Instruction Editing (`--ref` / Ideogram `--snapback on`) + Brush Mask Inpainting (`--canvas` + `--mask` + `--denoise`)** with before/after split-wipe comparison, **720p / 1K / 1.5K / 2K / Custom** resolution tiers, **8 aspect ratios** (`1:1`, `16:9`, `9:16`, `3:4`, `4:3`, `2:3`, `3:2`, `21:9`), one-click upscaling, RefMod baking, and direct `I2VA` shot handoff.

### Supported Open-Weight Image Models (`TELA_MODELS` / `COMFYUI_MODELS`)

DirectStudio automatically discovers standard Comfy-Org / Tela model files and infers quantization flags (`--quant dit=bf16|int8|w4a8|nvfp4`) from filenames:

| Model | Official Hugging Face Repo | Diffusion Model (`diffusion_models/`) | Text Encoder (`text_encoders/`) | VAE (`vae/`) |
|---|---|---|---|---|
| **MiniMax-H3-Image** | [Comfy-Org/MiniMax-H3-Image](https://huggingface.co/Comfy-Org/MiniMax-H3-Image) | `minimax_h3_image_pruned_(int8_convrot\|bf16\|w4a8\|nvfp4).safetensors` | `qwen3vl_32b_minimax_h3_(nvfp4_awq\|int8_convrot\|bf16).safetensors` | `minimax_h3_image_vae_fp16.safetensors` |
| **Ideogram 4.6 dev** | [ideogram-ai/Ideogram-4.6-dev-Comfy](https://huggingface.co/ideogram-ai/Ideogram-4.6-dev-Comfy) | `ideogram_4.6_(int8_convrot\|bf16).safetensors` | `qwen3vl_8b_(int8_convrot\|bf16).safetensors` | `flux2-vae.safetensors` |
- ⚡ **Adaptive Tela Orchestration (Preventing `deload` Thrashing)**: Automatically detects GPU capabilities via `tela.exe --doctor` (`high_vram_split_workers` on 48GB+ GPUs to isolate pixel upscalers from resident generators, or adaptive `--vram-budget` streaming on 8–24GB GPUs).
- 🛡️ **Built-in Prompt & Alignment Guardrails**: Automatically snaps frame counts to the `17k + 5` (`[5, 362]`) grid, aligns dimensions to multiples of 32, strips buggy image presets, and flags negative phrases prohibited under `CFG=1.0` in real time.
- 🔍 **Dedicated 2D / 3D Upscale Studio (RelayVSR 2×/4× & SeedVR2 3B/7B/7B Sharp)**: Dedicated 3-column upscaling workbench (`directstudio-cli --upscale`, MCP `upscale_media`, and desktop **🔍 超分放大** tab) supporting both still images and videos, auto-discovering RelayVSR (`x2` / `x4` Flash VAE) and SeedVR2 (`3B` / `7B` / `7B Sharp` + EMA FP16 VAE) weights (ignoring incomplete `.download` fragments), custom scaling (`1.25×–4×`), `INT8` / `BF16`, `color-fix=lab|wavelet|adain|off`, RelayVSR `:interval=15|49`, spatial `tile` / `batch`, `3gb` low-VRAM streaming, split-wipe before/after comparison, and isolated execution preventing `deloaded base generator`.
- 🐱 **Draft 544p → Refine 1088p + Inline Kitty Preview**: Iterate fast at 544p, upgrade winning shots via `LatentUp 1088p`, `Native 1088p`, or `SeedVR2 7B`, stream Tela `--preview on` (`TELA_PREVIEW_PROTO=kitty`) live HUD/frames directly into the darkroom canvas or emit standard `\x1b_G...;\x1b\\` inline Kitty graphics via `directstudio-cli --kitty-preview` & `inspect_asset_frame(kittyPreview=true)`.
- 🔄 **One-Click Lossless Handoff to DirectCut**: Export `.room` projects verified by `directcut_core_lib` roundtrip checks and push them directly into a running [DirectCut](https://github.com/superfang-119/DirectCut) instance for timeline editing, transitions, captions, and `-14.0 LUFS` mastering.

---

## 🎬 Visual Showcase

<table>
  <tr>
    <td width="50%">
      <img src="docs/assets/split-compare.jpg" alt="Draft 544p vs Refine 1088p Split-Wipe Comparison" width="100%" />
      <p align="center"><sub><b>Instant Draft vs Refine Split-Wipe</b> — Compare 544p draft takes against 1088p refined takes directly on the monitor stage.</sub></p>
    </td>
    <td width="50%">
      <img src="docs/assets/genre-11-showreel.jpg" alt="11-Genre AI Benchmark Matrix edited in DirectCut" width="100%" />
      <p align="center"><sub><b>11-Genre Local Benchmark</b> — MV, Dance, Martial Arts, Digital Human, Commercial, Short Drama, Stage Play, Promo, Tutorial, 3D Animation &amp; Arthouse rendered locally and mastered in DirectCut.</sub></p>
    </td>
  </tr>
</table>

---

## 🚀 Quick Start (Windows x64)

### Option A: Download Standalone Binary
1. Grab **`DirectStudio-1.0.0-win-x64-setup.exe`** (or the zero-install `-portable.exe`) from **[Releases v1.0.0](https://github.com/superfang-119/DirectStudio/releases/tag/v1.0.0)**.
2. Ensure local **[Tela](https://github.com/sfumato-ai/tela)** (`v0.5.21+`) is available on `PATH` or set `DIRECTSTUDIO_TELA_EXE`.
3. Launch **DirectStudio**—built-in FFmpeg 9.1 (GNU LGPL v3.0) and the `:47921/mcp` agent bridge start automatically.

### Option B: 30s Connect Your AI Agent (`38/38` MCP)

Connect **Claude Code**, **Codex**, **Cursor**, or **Antigravity** directly to your open desktop window via Streamable HTTP:

```json
{
  "mcpServers": {
    "directstudio": {
      "url": "http://127.0.0.1:47921/mcp"
    }
  }
}
```

Or run headlessly over Stdio (`directstudio-cli.exe --mcp`):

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

## 🛠️ Build from Source (Windows x64)

**Prerequisites**: Windows 10/11 x64, Node.js 22+, `pnpm` 9+, CMake 3.24+, Visual Studio 2022/2026 C++20 Build Tools.

```powershell
# 1. Install JS dependencies & fetch pinned native dependencies (nlohmann/json + FFmpeg 9.1 LGPL)
pnpm install
pnpm deps:native

# 2. Build C++20 CLI + Node-API v8 native addon + Electron React frontend
pnpm build:native
pnpm build:addon
pnpm build

# 3. Verify core, unit, and hardware doctor gates
pnpm selftest
pnpm test:unit
pnpm doctor

# 4. Launch desktop studio (or double-click start-directstudio.bat)
pnpm dev

# 5. Package standalone NSIS & Portable installers into ./dist-studio
pnpm dist:win
```

---

## 🧪 Verified Gates & Project Structure

| Gate | Command | Scope |
|---|---|---|
| C++20 Core & MCP Self-Test | `pnpm selftest` | `27/27` (`.dstudio` UTF-8 roundtrip, 4 video modes & Motion2VA ControlNet/OmniRef compiler, video duration/resolution/aspect matrix, multi-model & edit routing, RelayVSR/SeedVR2 bundle & specs, Kitty Graphics Protocol roundtrip, H3 lint/grid, `403` DNS guard, atomic rollback, live Tela doctor) |
| Frontend Unit Tests | `pnpm test:unit` | `6/6` (frame/32px alignment, video & image resolution×ratio matrices, duration-to-frame sync, CFG=1.0 negative detector, media URL & MCP config builder) |
| Full MCP + Tela E2E | `pnpm test:mcp` | `38/38` tool coverage (`100%`, zero missing) + Stdio parity |
| CDP Click-Level UI E2E | `pnpm test:ui` | `15/15` real clicks, 4 video modes + Motion2VA UI, Image Studio + Upscale Studio (RelayVSR & SeedVR2), Kitty preview modal, pixel variance, 8x concurrent MCP stress, DirectCut `.room` roundtrip, 0 JS errors |

- `native/core/` — Shared lossless `.room` / `.dcut` serialization & verification (`directcut_core_lib`)
- `native/studio/` — C++20 project state machine, H3/Tela prompt compiler, `TelaRuntime` (`WinHTTP` + `JobObject`), DirectCut bridge
- `native/studio_mcp/` — 38-tool MCP schema, execution, FFmpeg QA & HTTP/Stdio servers
- `native/studio_cli/` & `native/studio_addon/` — Headless CLI (`directstudio-cli.exe`) & Node-API v8 Electron addon (`directstudio_core.node`)
- `apps/studio/` — Electron 35 + React 19 + Vite 6 desktop workbench
- `docs/` — Classified specs, architecture design, roadmaps, and empirical test reports (see [docs/INDEX.md](docs/INDEX.md))

---

## 📄 Author, Licensing & Compliance

- **Author & Copyright Holder**: **方知微 (Fang Zhiwei)** / [@superfang119](https://github.com/superfang-119)
- **Dual License**: **`GPL-3.0-or-later OR Commercial`** (identical to [DirectCut](https://github.com/superfang-119/DirectCut)) — see [LICENSE](LICENSE), [COMMERCIAL_LICENSE.md](COMMERCIAL_LICENSE.md), [TRADEMARKS.md](TRADEMARKS.md), and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- Exported videos, images, audio, and `.dstudio` / `.room` project files created with DirectStudio belong **100% to their creators**.
- Bundled FFmpeg 9.1 shared binaries are strictly **GNU LGPL v3.0** (`--enable-shared --enable-version3`, zero GPL/nonfree components). Local AI inference binaries/weights run as separate external processes under their respective upstream licenses.
