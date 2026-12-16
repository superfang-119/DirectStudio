// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useState } from 'react'
import { buildMediaUrl, isVideoPath, type RenderJob, type StudioShot } from '@shared/studioTypes'

interface StoryboardDockProps {
  shots: StudioShot[]
  selectedShotId: string
  viewMode: 'storyboard' | 'timeline'
  jobs: RenderJob[]
  busy: boolean
  onChangeView: (mode: 'storyboard' | 'timeline') => void
  onSelectShot: (id: string) => void
  onAddShot: () => void
  onDeleteShot: (id: string) => void
  onMoveShot: (id: string, delta: -1 | 1) => void
  onOpenAuditModal: () => void
  onBatchDraft: () => void
  onExportRoughCut: () => void
  onCancelJob: (jobId: string) => void
}

export const StoryboardDock: React.FC<StoryboardDockProps> = ({
  shots,
  selectedShotId,
  viewMode,
  jobs,
  busy,
  onChangeView,
  onSelectShot,
  onAddShot,
  onDeleteShot,
  onMoveShot,
  onOpenAuditModal,
  onBatchDraft,
  onExportRoughCut,
  onCancelJob
}) => {
  const [showQueue, setShowQueue] = useState(false)
  const activeCount = jobs.filter((j) => j.status === 'running' || j.status === 'queued').length

  return (
    <section className={`dock ${showQueue ? 'expanded' : ''}`} data-testid="region-storyboard">
      <div className="dock-header">
        <div style={{ display: 'flex', alignItems: 'center', gap: 8 }}>
          <span className="panel-title">分镜故事板 ({shots.length})</span>
          <button
            data-testid="btn-view-storyboard"
            className={`tab-chip ${viewMode === 'storyboard' ? 'active' : ''}`}
            onClick={() => onChangeView('storyboard')}
          >
            卡片视图
          </button>
          <button
            data-testid="btn-view-timeline"
            className={`tab-chip ${viewMode === 'timeline' ? 'active' : ''}`}
            onClick={() => onChangeView('timeline')}
          >
            时间线视图
          </button>
          <button className="btn btn-xs btn-accent" data-testid="btn-add-shot" onClick={onAddShot} disabled={busy}>+ 新增镜头</button>
        </div>

        <div style={{ display: 'flex', alignItems: 'center', gap: 6 }}>
          <button className="btn btn-xs" data-testid="btn-preflight-audit" onClick={onOpenAuditModal} disabled={busy || shots.length === 0} title="发射前 5 维巡检与 SHA-256 增量复用规划">
            🛡 发射前巡检
          </button>
          <button className="btn btn-xs" onClick={onBatchDraft} disabled={busy || shots.length === 0}>
            批量 Draft 入队
          </button>
          <button className="btn btn-xs" onClick={onExportRoughCut} disabled={busy || shots.length === 0}>
            合成 48kHz 粗剪预览
          </button>
          <button
            data-testid="btn-toggle-queue"
            className={`btn btn-xs ${activeCount > 0 ? 'btn-accent' : ''}`}
            onClick={() => setShowQueue(!showQueue)}
          >
            渲染队列 ({activeCount > 0 ? `进行中 ${activeCount}` : jobs.length})
          </button>
        </div>
      </div>

      {viewMode === 'storyboard' ? (
        <div className="shot-strip">
          {shots.map((s, idx) => {
            const tk = s.takes.find((t) => t.id === s.activeTakeId) || s.takes[s.takes.length - 1]
            const url = tk ? buildMediaUrl(tk.outputPath) : ''
            return (
              <div
                key={s.id}
                className={`shot-card ${selectedShotId === s.id ? 'active' : ''}`}
                onClick={() => onSelectShot(s.id)}
              >
                <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
                  <span style={{ fontWeight: 700 }}>{s.code} · {s.title}</span>
                  <span style={{ fontSize: 10, color: 'var(--text-2)' }}>{s.mode}</span>
                </div>
                <div className="shot-preview">
                  {tk && url ? (
                    isVideoPath(tk.outputPath) ? (
                      <video src={url} muted preload="metadata" />
                    ) : (
                      <img src={url} alt={s.title} />
                    )
                  ) : (
                    <span>待渲染 ({s.frames}f)</span>
                  )}
                  {tk && (
                    <span className="asset-badge" style={{ background: tk.tier === 'draft' ? 'rgba(255,74,28,0.85)' : 'rgba(139,92,246,0.88)' }}>
                      {tk.tier === 'draft' ? 'Draft' : 'Refine'} · {tk.width}p
                    </span>
                  )}
                </div>
                <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center' }} onClick={(e) => e.stopPropagation()}>
                  <span style={{ fontSize: 10, color: 'var(--text-2)' }}>Takes: {s.takes.length}</span>
                  <div style={{ display: 'flex', gap: 3 }}>
                    <button className="btn btn-xs" disabled={idx === 0 || busy} onClick={() => onMoveShot(s.id, -1)}>←</button>
                    <button className="btn btn-xs" disabled={idx === shots.length - 1 || busy} onClick={() => onMoveShot(s.id, 1)}>→</button>
                    <button className="btn btn-xs" disabled={busy} onClick={() => onDeleteShot(s.id)}>删</button>
                  </div>
                </div>
              </div>
            )
          })}
        </div>
      ) : (
        <div className="timeline-track" data-testid="timeline-track">
          <div className="tl-lane">
            <span style={{ width: 30, color: 'var(--text-2)', fontWeight: 700 }}>V1</span>
            {shots.map((s) => {
              const tk = s.takes.find((t) => t.id === s.activeTakeId) || s.takes[s.takes.length - 1]
              const dur = tk?.durationSec && tk.durationSec > 0 ? tk.durationSec : Math.max(1, s.frames / Math.max(1, s.fps))
              const px = Math.max(96, Math.round(dur * 64))
              return (
                <div
                  key={s.id}
                  className={`tl-clip ${selectedShotId === s.id ? 'active' : ''}`}
                  style={{ width: px }}
                  onClick={() => onSelectShot(s.id)}
                >
                  <div style={{ fontWeight: 700, fontSize: 11 }}>{s.code} {s.title}</div>
                  <div style={{ fontSize: 10, color: 'var(--text-1)' }}>{dur.toFixed(2)}s · {tk ? `${tk.width}×${tk.height}` : '待渲染'}</div>
                </div>
              )
            })}
          </div>
          <div className="tl-lane">
            <span style={{ width: 30, color: 'var(--green)', fontWeight: 700 }}>A1</span>
            {shots.map((s) => {
              const tk = s.takes.find((t) => t.id === s.activeTakeId) || s.takes[s.takes.length - 1]
              const dur = tk?.durationSec && tk.durationSec > 0 ? tk.durationSec : Math.max(1, s.frames / Math.max(1, s.fps))
              const px = Math.max(96, Math.round(dur * 64))
              if (!tk?.hasAudio) {
                return (
                  <div key={s.id} style={{ width: px, height: 40, borderRadius: 5, border: '1px dashed var(--border)', display: 'flex', alignItems: 'center', justifyContent: 'center', color: 'var(--text-2)', fontSize: 10 }}>
                    {s.generateAudio ? '待生成音轨' : '静音'}
                  </div>
                )
              }
              return (
                <div key={s.id} className="tl-clip audio" style={{ width: px }} onClick={() => onSelectShot(s.id)}>
                  <div style={{ fontSize: 10, color: 'var(--green)', fontWeight: 700 }}>♪ {s.code} 原生声轨</div>
                  <div style={{ fontSize: 10, color: 'var(--text-1)' }}>{dur.toFixed(2)}s</div>
                </div>
              )
            })}
          </div>
        </div>
      )}

      {showQueue && (
        <div className="queue-drawer" data-testid="queue-drawer">
          {jobs.length === 0 ? (
            <div style={{ color: 'var(--text-2)', padding: 6 }}>渲染队列为空</div>
          ) : (
            jobs.slice().reverse().map((j) => (
              <div key={j.jobId} className="queue-row">
                <span>
                  <b>{j.label}</b> · <span style={{ color: j.status === 'completed' ? 'var(--green)' : j.status === 'failed' ? 'var(--red)' : 'var(--amber)' }}>{j.status}</span>
                  {j.wallSec > 0 ? ` · ${j.wallSec.toFixed(2)}s` : ''}
                  {j.error ? ` · ${j.error}` : ''}
                </span>
                {(j.status === 'queued' || j.status === 'running') && (
                  <button className="btn btn-xs" onClick={() => onCancelJob(j.jobId)}>取消</button>
                )}
              </div>
            ))
          )}
        </div>
      )}
    </section>
  )
}
