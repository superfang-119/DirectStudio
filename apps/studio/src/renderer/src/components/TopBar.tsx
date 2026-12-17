// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React from 'react'
import type { McpStatus, TelaHardwareStatus, WorkspaceMode } from '@shared/studioTypes'

interface TopBarProps {
  projectName: string
  projectPath: string
  workspaceMode: WorkspaceMode
  theme: 'dark' | 'light'
  canUndo: boolean
  canRedo: boolean
  busy: boolean
  hwStatus: TelaHardwareStatus | null
  mcpStatus: McpStatus
  byoaReadyCount: number
  byoaDrawerOpen: boolean
  onChangeWorkspaceMode: (mode: WorkspaceMode) => void
  onToggleByoaDrawer: () => void
  onNewProject: () => void
  onOpenTemplatesModal: () => void
  onOpenProject: () => void
  onSaveProject: () => void
  onExportBundle: () => void
  onUndo: () => void
  onRedo: () => void
  onToggleTheme: () => void
  onOpenMcpModal: () => void
  onOpenTelaModal: () => void
  onOpenAboutModal: () => void
  onSendToDirectCut: () => void
}

export const TopBar: React.FC<TopBarProps> = ({
  projectName,
  projectPath,
  workspaceMode,
  theme,
  canUndo,
  canRedo,
  busy,
  hwStatus,
  mcpStatus,
  byoaReadyCount,
  byoaDrawerOpen,
  onChangeWorkspaceMode,
  onToggleByoaDrawer,
  onNewProject,
  onOpenTemplatesModal,
  onOpenProject,
  onSaveProject,
  onExportBundle,
  onUndo,
  onRedo,
  onToggleTheme,
  onOpenMcpModal,
  onOpenTelaModal,
  onOpenAboutModal,
  onSendToDirectCut
}) => {
  const gpuLabel = hwStatus?.gpu?.ok
    ? `${hwStatus.gpu.name.replace('NVIDIA ', '').replace(' Workstation Edition', '')} · ${Math.round(hwStatus.gpu.totalVramMiB / 1024)}G`
    : 'Tela GPU 检测中'
  const planBadge = hwStatus?.executionPlan?.mode === 'high_vram_split_workers'
    ? '防驱逐分治'
    : hwStatus?.executionPlan?.recommendedVramBudget || 'auto'
  const readyWorkers = (hwStatus?.workers || []).filter((w) => w.running && w.ready).length

  return (
    <header className="topbar" data-testid="region-topbar">
      <div className="topbar-group">
        <div
          className="brand-badge"
          data-testid="btn-about-studio"
          role="button"
          tabIndex={0}
          onClick={onOpenAboutModal}
          onKeyDown={(e) => {
            if (e.key === 'Enter' || e.key === ' ') {
              e.preventDefault()
              onOpenAboutModal()
            }
          }}
          style={{ cursor: 'pointer' }}
          title="关于 DirectStudio 与开源许可 (v1.0.0)"
        >
          <span className="brand-dot">S</span>
          <span>DirectStudio</span>
        </div>
        <div className="proj-pill" title={projectPath || '未保存工程'}>
          {projectName || 'Untitled DirectStudio'}
        </div>
        <div className="mode-switch" role="tablist" aria-label="工作模式切换">
          <button
            className={`mode-switch-btn ${workspaceMode === 'video' ? 'active' : ''}`}
            data-testid="mode-video"
            onClick={() => onChangeWorkspaceMode('video')}
            title="视频分镜与时间线制片台"
          >
            🎬 视频制片
          </button>
          <button
            className={`mode-switch-btn ${workspaceMode === 'canvas' ? 'active' : ''}`}
            data-testid="mode-canvas"
            onClick={() => onChangeWorkspaceMode('canvas')}
            title="无限画布 DAG 与配音口型字幕编排视图"
          >
            🕸 无限画布
          </button>
          <button
            className={`mode-switch-btn ${workspaceMode === 'image' ? 'active' : ''}`}
            data-testid="mode-image"
            onClick={() => onChangeWorkspaceMode('image')}
            title="多模型 AI 图片生成与三卡精绘工作台"
          >
            🎨 AI 绘图
          </button>
          <button
            className={`mode-switch-btn ${workspaceMode === 'upscale' ? 'active' : ''}`}
            data-testid="mode-upscale"
            onClick={() => onChangeWorkspaceMode('upscale')}
            title="RelayVSR (2×/4×) 与 SeedVR2 (3B/7B/Sharp) 2D/3D 独立超分放大工作台"
          >
            🔍 超分放大
          </button>
        </div>
        <button className="btn btn-xs" onClick={onNewProject} disabled={busy}>新建</button>
        <button className="btn btn-xs" data-testid="btn-templates" onClick={onOpenTemplatesModal} disabled={busy} title="从 6 套内置剧种/工作流模板一键创建">📚 模板</button>
        <button className="btn btn-xs" onClick={onOpenProject} disabled={busy}>打开</button>
        <button className="btn btn-xs" onClick={onSaveProject} disabled={busy}>保存</button>
        <button className="btn btn-xs" data-testid="btn-export-bundle" onClick={onExportBundle} disabled={busy} title="导出包含全部资产的自包含便携 .dstudio.zip 包">📦 导出包</button>
        <button className="btn btn-xs" data-testid="btn-undo" onClick={onUndo} disabled={!canUndo || busy} title="Ctrl+Z">撤销</button>
        <button className="btn btn-xs" data-testid="btn-redo" onClick={onRedo} disabled={!canRedo || busy} title="Ctrl+Y">重做</button>
      </div>

      <div className="topbar-group">
        <button className="status-pill" data-testid="btn-tela-status" onClick={onOpenTelaModal} title={hwStatus?.executionPlan?.rationale || 'Tela 硬件体检与常驻管理'}>
          <span className={`dot ${hwStatus?.gpu?.ok ? '' : 'warn'}`} />
          <span>{gpuLabel}</span>
          <span style={{ color: 'var(--text-2)' }}>· {planBadge}</span>
          {readyWorkers > 0 && (
            <span style={{ color: 'var(--green)', fontWeight: 700 }}> · ⚡ 热机×{readyWorkers}</span>
          )}
        </button>

        <button className="btn btn-xs" data-testid="btn-theme-toggle" onClick={onToggleTheme}>
          {theme === 'dark' ? '☀ 亮色' : '🌙 暗黑'}
        </button>

        <button
          className={`status-pill ${byoaDrawerOpen ? 'active-pill' : ''}`}
          data-testid="btn-byoa-director"
          onClick={onToggleByoaDrawer}
          title="打开原生 BYOA 编程 Agent 导演台（GPT-6.3 Astra / Codex / Claude Code / DeepSeek DSH / Antigravity / WorkBuddy）"
        >
          <span className={`dot ${byoaReadyCount > 0 ? '' : 'warn'}`} />
          <span>🤖 BYOA ({byoaReadyCount})</span>
        </button>

        <button className="status-pill" data-testid="btn-mcp-status" onClick={onOpenMcpModal} title="一键接入 12 大编程 Agent (44/44 MCP)">
          <span className={`dot ${mcpStatus.running ? '' : 'warn'}`} />
          <span>MCP {mcpStatus.toolCount} ({mcpStatus.running ? `:${mcpStatus.port}` : '离线'})</span>
        </button>

        <button className="btn btn-white" data-testid="btn-send-directcut" onClick={onSendToDirectCut} disabled={busy}>
          送入 DirectCut →
        </button>
      </div>
    </header>
  )
}
