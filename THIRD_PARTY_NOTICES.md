# Third-Party Notices, Dependencies & AI Model Licenses

**DirectCut** (`GPL-3.0-or-later OR Commercial`) separates its core software license from dynamically linked libraries, build/runtime tools, and user-downloaded local AI model weights.

---

## 1. Upstream Inspiration & `.room` Ecosystem

- **Editroom** (`https://github.com/robbietilton/Editroom`, created by Robbie Tilton) — **MIT License**
  - Inspired the `.room` single-file project interchange paradigm, editing UX philosophy, and AI tool surface. DirectCut's clean-room C++20/WebGPU engine maintains lossless bidirectional `.room` project compatibility.

---

## 2. Dynamically Linked Audio/Video Engine — FFmpeg 9.1 (GNU LGPL v3.0)

- **Component**: FFmpeg shared libraries (`avcodec-63.dll`, `avdevice-63.dll`, `avfilter-12.dll`, `avformat-63.dll`, `avutil-61.dll`, `swresample-7.dll`, `swscale-10.dll`)
- **License**: **GNU Lesser General Public License v3.0 (GNU LGPL v3.0)**
- **Build Profile (`ffmpeg-n9.1-latest-win64-lgpl-shared`)**:
  - Verified build flags include `--enable-shared --enable-version3` and **explicitly exclude** `--enable-gpl`, `libx264`, `libx265`, `libxvid`, `libfdk-aac`, and `--enable-nonfree`.
- **Distribution & User Replacement Rights (LGPL v3 Section 4)**:
  - FFmpeg DLLs are placed **outside** `app.asar` in `resources/native/`, alongside the verbatim LGPL v3 license text at `resources/licenses/ffmpeg-lgpl/LICENSE.txt`. Users may inspect or swap compatible FFmpeg shared libraries freely.
  - **Corresponding FFmpeg Source Code**:
    - Upstream source: https://github.com/FFmpeg/FFmpeg (tag `n9.1`)
    - Reproducible build recipes & exact release archive (`ffmpeg-n9.1-latest-win64-lgpl-shared-9.1.zip`): https://github.com/FFmpeg-Builds/FFmpeg-Builds

---

## 3. Bundled / Linked Native & Frontend Open-Source Libraries

| Component | Purpose | License | Source / Repository |
|---|---|---|---|
| **wgpu-native** | Cross-platform WebGPU (`DX12` / `Vulkan` / `Metal`) C API & WGSL shader execution | **MIT OR Apache-2.0** | https://github.com/gfx-rs/wgpu-native |
| **nlohmann/json** | Header-only C++ JSON serialization (`.room` / `.dcut` / MCP payloads) | **MIT License** | https://github.com/nlohmann/json |
| **miniaudio** | Low-latency audio playback clock & WASAPI/CoreAudio/ALSA I/O | **MIT-0 / Public Domain** | https://github.com/mackron/miniaudio |
| **Electron / React / Vite / TypeScript** | Desktop application shell & UI renderer | **MIT License** | https://www.electronjs.org / https://react.dev |

> **Frontend Rendering Compliance**: DirectCut uses zero proprietary or seat-gated video rendering frameworks (no Remotion or similar commercial-threshold dependencies). All timeline playback, effects, transitions, and pro text animations execute locally on our own C++20 + WGSL + FFmpeg `libavfilter`/`libass` stack.

---

## 4. Optional Local AI Models & Inference Runtime (Code / Weights Separation)

DirectCut **installers and source repositories bundle ZERO AI model weights and zero ONNX Runtime binaries**. When a user triggers on-demand downloads in **Settings → Models** (or via `model_manager`), weights are fetched directly from their upstream HuggingFace / `hf-mirror` repositories into the user's local cache (`%LOCALAPPDATA%\DirectCut\Models` on Windows).

Each third-party model weight and optional runtime library remains **strictly governed by its own upstream license**, independent of DirectCut's software license:

| Model ID | Filename | Category | Upstream Repository | Upstream License |
|---|---|---|---|---|
| `whisper-tiny` | `ggml-tiny.bin` | Speech ASR (`whisper.cpp`) | https://huggingface.co/ggerganov/whisper.cpp | **MIT License** |
| `whisper-base` | `ggml-base.bin` | Speech ASR (`whisper.cpp`) | https://huggingface.co/ggerganov/whisper.cpp | **MIT License** |
| `whisper-small` | `ggml-small.bin` | Speech ASR (`whisper.cpp`) | https://huggingface.co/ggerganov/whisper.cpp | **MIT License** |
| `whisper-large-v3-turbo-q5` | `ggml-large-v3-turbo-q5_0.bin` | Speech ASR (`whisper.cpp`) | https://huggingface.co/ggerganov/whisper.cpp | **MIT License** |
| `onnx-yunet-face` | `face_detection_yunet_2023mar.onnx` | Face Detection (ONNX) | https://huggingface.co/opencv/face_detection_yunet | **MIT License** |
| `onnx-clip-vit-b32-visual` | `clip-vit-b32-visual-int8.onnx` | Visual Semantics (ONNX) | https://huggingface.co/Qdrant/clip-ViT-B-32-vision | **MIT License** |
| `onnx-aesthetic-v2` | `aesthetic_scorer_mlp.onnx` | Aesthetic Scoring (ONNX) | https://huggingface.co/shunk031/aesthetics-predictor-v2-sac-logos-ava1-l14-linearMSE | **MIT (Code) / Upstream Model Card** |
| `silero-vad` | `silero_vad.onnx` | Voice Activity Detection (ONNX) | https://huggingface.co/onnx-community/silero-vad | **MIT License** |
| **ONNX Runtime** *(user-supplied)* | `onnxruntime.dll` / `libonnxruntime` | Neural Network Runtime | https://github.com/microsoft/onnxruntime | **MIT License** |

> Users engaging in commercial production with optional local AI models are responsible for reviewing the upstream model card terms (particularly dataset-derived weights such as `onnx-aesthetic-v2`).
