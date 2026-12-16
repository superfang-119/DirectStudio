# DirectStudio AI 自媒体制片工作台产品需求与 38 工具 MCP 契约

> **版本**：`v1.0.0-phase1`  
> **系列定位**：与 `DirectCut`（后期非线性精剪工作台）组成同源 C++20 本地优先双子星——**DirectStudio 负责前期角色/道具/场景建卡与 AI 生图/生视频/超分制片，DirectCut 负责后期多轨精剪、WGSL 特效与广电母带交付**。  
> **底层引擎**：`Tela v0.5.21+`（支持 MiniMax H3 / Ideogram 4.6 dev / RelayVSR / SeedVR2 7B / LatentUpscaler / RefMod）。

---

## 一、核心产品定位（借鉴 FreeVideo + 发挥 Tela 裸金属与 DirectCut 协同优势）

1. **零月费、100% 本地闭环**：全部工程管理、资产建卡、模型调度、生成预览、质检与导出均运行在用户本地机器，无云端订阅、零素材上传。
2. **FreeVideo 精华继承：两阶段「Draft 草稿 → Refine 精修」工作流**：
   - **Pass 1（Draft）**：默认 `960×544` + `turbo4`（4 步），极速校验构图、动作、镜头调度与口型节奏；
   - **Pass 2（Refine）**：保留已确认的 `Seed` 与参考槽位，一键升档至 `--latent-upscaler`（1088p 默认推荐，仅 ~0.89s 潜空间放大）、原生 `1920×1088`（门面特写）或 `SeedVR2 7B (color-fix=lab)` 精修超分。
3. **三卡参考资产库（角色卡 / 道具卡 / 场景空镜 + `RefMod` 概念包）**：
   - 统一沉淀角色三视图/无头四宫格、道具参考、空镜参考及 `tela refmod` 烘焙概念包，支持直接绑定至分镜的 `<Picture 1..N>` 与首尾帧槽位。
4. **全硬件自适应 + 大显存防驱逐策略**：
   - 96GB 等大显存工作站：强制拆分 `tela serve` 主生成常驻池与 `tela render` 独立超分进程，彻底杜绝链式超分触发 `upscaler deloaded base generator` 踢掉 32B 文本编码器导致重载暴涨 20 秒；
   - 8–24GB 消费级显卡：自动退避串行调度并附加 `--vram-budget 3gb/6gb/8gb`。
5. **一键无损送入 DirectCut 精剪**：
   - 直接链接 `directcut_core_lib` 写出原生 `.room` / `.dcut` 工程（按分镜顺序铺满 V1 视频轨、配对 `link_id` 的 A1 音频轨与镜头序号 Marker），并可通过 MCP 通知运行中的 DirectCut 实时打开。

---

## 二、38 工具 MCP 全软件控制契约

服务端同时暴露 **Streamable HTTP（`http://127.0.0.1:47921/mcp`）** 与 **无头 Stdio（`directstudio-cli.exe --mcp`）**，目标在 Phase 2 建立 `called=38/38 missing=none` 强制自动化门禁：

| 分类 | 工具列表 | 数量 |
| :--- | :--- | :---: |
| **工程与 Tela 运行时** | `get_studio_state`, `new_studio_project`, `open_studio_project`, `save_studio_project`, `get_hardware_and_tela_status`, `manage_tela_workers` | 6 |
| **三卡资产与 RefMod** | `list_assets`, `import_asset`, `generate_asset_image`, `bake_refmod`, `update_asset`, `delete_asset`, `inspect_asset_frame` | 7 |
| **故事板与多 Take 编排** | `list_shots`, `add_shot`, `update_shot`, `reorder_shots`, `delete_shots`, `bind_shot_refs`, `set_shot_prompt`, `manage_takes` | 8 |
| **Tela 渲染与超分队列** | `render_shot_draft`, `refine_shot`, `upscale_media`, `batch_render_shots`, `get_job_queue`, `cancel_job`, `wait_for_jobs`, `lint_h3_prompt` | 8 |
| **视觉质检与 DirectCut 联动** | `get_shot_contact_sheet`, `compare_takes`, `export_rough_cut`, `export_to_directcut`, `open_in_directcut`, `verify_media_qa` | 6 |
| **历史、原子批处理与 UI** | `history`, `batch_studio_ops`, `set_studio_ui` | 3 |
