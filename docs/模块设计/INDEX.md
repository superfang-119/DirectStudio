# 模块设计文档索引

## 已完成
- [09-DirectStudio-C++20制片引擎与Tela隔离调度架构设计.md](09-DirectStudio-C++20制片引擎与Tela隔离调度架构设计.md) — **DirectStudio 系统架构与 C++20 引擎设计**：`studio_types`/`studio_model`（200 步 Undo/Redo + 原子批处理事务）、`prompt_compiler`（17k+5 网格 / 32px 对齐 / CFG=1.0 门禁）、`tela_runtime`（96GB 常驻防 `deload` 分治与 8–24GB 流式降级）、`studio_mcp`（Streamable HTTP + Stdio + `403` DNS Rebinding 防护）与 `studio_addon`（N-API v8 异步桥接）。

## 未完成
- 当前 `v1.0.0` 核心架构文档已全部完成。
