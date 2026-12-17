# 测试文档索引

## 已完成
- [24-DirectStudio-Phase2-38工具MCP真机Tela全链路E2E验收报告.md](24-DirectStudio-Phase2-38工具MCP真机Tela全链路E2E验收报告.md) — **Phase 2 真机全链路 E2E 验收报告**：`studio:selftest` 20/20、`studio:test:mcp` `called=38/38 missing=none`（覆盖生图、RelayVSR x2 超分、RefMod、H3 Draft 544p → LatentUp 1088p、48kHz FFmpeg 粗剪与 `.room` 往返校验）。
- [25-DirectStudio-Phase4-CDP点击级UI与DirectCut联调及独立打包验收报告.md](25-DirectStudio-Phase4-CDP点击级UI与DirectCut联调及独立打包验收报告.md) — **Phase 4 终验报告**：`studio:test:ui` 12/12 CDP 点击级 UI 自动化（含 8 路并发 MCP 与 403 DNS Rebinding 防护）、Windows NSIS/Portable 独立打包（`dist-studio/`）及脱离源码树冷启动视觉验证。
- [26-DirectStudio-原生BYOA短剧导演与44工具MCP全链路验收报告.md](26-DirectStudio-原生BYOA短剧导演与44工具MCP全链路验收报告.md) — **原生 BYOA + 44 工具 MCP + 无限画布终验报告**：`selftest` 36/36、`test:unit` 8/8、`mcp:check` 44 tools / 7 resources、`test:mcp` 44/44 真机覆盖及 `test:ui` 17/17 (28.58s) 全绿通过。

## 未完成
- [27-DirectStudio-Tela-v0.5.23四项新特性真机AB实测与工程落地报告.md](27-DirectStudio-Tela-v0.5.23四项新特性真机AB实测与工程落地报告.md) — **Tela `v0.5.23` 四项新特性实测与工程落地报告**：同 Seed 真机 A/B 实测（`bt709` VUI 标签、`vae-video-dec` 量化核验、封禁 `--spectral`、打通 `tela serve` 请求级动态 LoRA 切换与 UI 分镜选择器）；全量回归 `selftest` 37/37、`test:unit` 8/8、`mcp:check` 44 tools / 7 resources、`test:ui` 17/17 (28.81s) 全绿通过。

- 当前 `v1.0.0` + 原生 BYOA + Tela `v0.5.23` 动态 LoRA 工程落地全链路验收均已通过。
