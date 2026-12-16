// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useState } from 'react'
import { buildMediaUrl, isVideoPath, type LivePreviewState, type ShotTake, type StudioShot, type UpscalerEngineId } from '@shared/studioTypes'

interface MonitorStageProps {
  shot: StudioShot | null
  busy: boolean
  leftTakeId: string
  rightTakeId: string
  livePreview?: LivePreviewState | null
  onSelectTake: (takeId: string) => void
  onSetCompareTakes: (leftId: string, rightId: string) => void
  onUpscaleTake: (engine: UpscalerEngineId) => void
  onContactSheet: () => void
  onVerifyQa: () => void
  onInspectKitty?: () => void
  onOpenFolder: (filePath: string) => void
}

export const MonitorStage: React.FC<MonitorStageProps> = ({
  shot,
  busy,
  leftTakeId,
  rightTakeId,
  livePreview,
  onSelectTake,
  onSetCompareTakes,
  onUpscaleTake,
  onContactSheet,
  onVerifyQa,
  onInspectKitty,
  onOpenFolder
}) => {
  const [compareMode, setCompareMode] = useState(false)
  const [splitPct, setSplitPct] = useState(50)

  const takes = shot?.takes || []
  const activeTake: ShotTake | null =
    takes.find((t) => t.id === shot?.activeTakeId) || (takes.length > 0 ? takes[takes.length - 1] : null)

  const leftTake = takes.find((t) => t.id === leftTakeId) || takes[0] || null
  const rightTake = takes.find((t) => t.id === rightTakeId) || takes[takes.length - 1] || null
  const canCompare = takes.length >= 2 && leftTake && rightTake && leftTake.id !== rightTake.id

  const renderMedia = (path: string) => {
    const url = buildMediaUrl(path)
    if (!url) return null
    if (isVideoPath(path)) {
      return <video key={url} className="monitor-media" src={url} controls loop playsInline />
    }
    return <img key={url} className="monitor-media" src={url} alt={shot?.title || 'Preview'} />
  }

  return (
    <section className="monitor-stage" data-testid="region-monitor">
      <div className="panel-header" style={{ background: 'var(--bg-1)' }}>
        <div style={{ display: 'flex', alignItems: 'center', gap: 8 }}>
          <span className="panel-title">
            {shot ? `${shot.code} · ${shot.title}` : '监视器 (请选中或新建镜头)'}
          </span>
          {activeTake && (
            <span style={{ color: 'var(--text-1)', fontSize: 11 }}>
              {activeTake.width}×{activeTake.height} · {activeTake.wallSec.toFixed(2)}s
              {activeTake.peakVramGib > 0 ? ` · ${activeTake.peakVramGib.toFixed(1)} GiB` : ''}
            </span>
          )}
        </div>
        <div style={{ display: 'flex', gap: 5 }}>
          {takes.length >= 2 && (
            <button
              data-testid="btn-split-compare"
              className={`btn btn-xs ${compareMode ? 'btn-accent' : ''}`}
              onClick={() => {
                if (!compareMode && takes.length >= 2) {
                  onSetCompareTakes(takes[0].id, takes[takes.length - 1].id)
                }
                setCompareMode(!compareMode)
              }}
            >
              {compareMode ? '退出卷帘对比' : 'Draft vs Refine 卷帘'}
            </button>
          )}
          {activeTake && (
            <>
              <button className="btn btn-xs" data-testid="btn-contact-sheet" onClick={onContactSheet} disabled={busy}>3×2 接触表</button>
              <button className="btn btn-xs" onClick={() => onUpscaleTake('relayvsr_x2')} disabled={busy}>RelayVSR 2×超分</button>
              <button className="btn btn-xs" onClick={() => onUpscaleTake('relayvsr_x4')} disabled={busy}>RelayVSR 4×(4K)</button>
              <button className="btn btn-xs" onClick={() => onUpscaleTake('seedvr2_7b')} disabled={busy}>SeedVR2 7B精修</button>
              <button className="btn btn-xs" data-testid="btn-verify-qa" onClick={onVerifyQa} disabled={busy}>QA 体检</button>
              {onInspectKitty && (
                <button className="btn btn-xs" onClick={onInspectKitty} disabled={busy} title="生成 inline Kitty Graphics Protocol 终端预览">🐱 Kitty 预览</button>
              )}
              <button className="btn btn-xs" onClick={() => onOpenFolder(activeTake.outputPath)}>定位文件</button>
            </>
          )}
        </div>
      </div>

      <div className="monitor-viewport">
        {!activeTake ? (
          <div style={{ textAlign: 'center', color: 'var(--text-2)', lineHeight: 1.8 }}>
            <div style={{ fontSize: 14, fontWeight: 600, color: 'var(--text-1)' }}>等待渲染预览</div>
            <div>在右侧导演检查器点击「⚡ 极速 Draft 草稿」或让 AI 通过 MCP 生成镜头</div>
          </div>
        ) : compareMode && canCompare && leftTake && rightTake ? (
          <div className="split-compare" data-testid="split-compare-stage">
            <div className="split-layer">
              {isVideoPath(rightTake.outputPath) ? (
                <video src={buildMediaUrl(rightTake.outputPath)} autoPlay muted loop />
              ) : (
                <img src={buildMediaUrl(rightTake.outputPath)} alt="Right Take" />
              )}
              <div style={{ position: 'absolute', inset: 0, clipPath: `inset(0 ${100 - splitPct}% 0 0)` }}>
                {isVideoPath(leftTake.outputPath) ? (
                  <video src={buildMediaUrl(leftTake.outputPath)} autoPlay muted loop />
                ) : (
                  <img src={buildMediaUrl(leftTake.outputPath)} alt="Left Take" />
                )}
              </div>
              <div className="split-divider" style={{ left: `${splitPct}%` }} />
              <span className="split-tag" style={{ left: 8 }}>左: {leftTake.tier} ({leftTake.width}p)</span>
              <span className="split-tag" style={{ right: 8 }}>右: {rightTake.tier} ({rightTake.width}p)</span>
              <input
                type="range"
                min={5}
                max={95}
                value={splitPct}
                onChange={(e) => setSplitPct(Number(e.target.value))}
                style={{ position: 'absolute', inset: 0, opacity: 0, cursor: 'ew-resize', width: '100%', height: '100%' }}
                aria-label="对比滑块"
              />
            </div>
          </div>
        ) : (
          renderMedia(activeTake.outputPath)
        )}
        {livePreview?.active && (
          <div className="kitty-live-hud" data-testid="monitor-kitty-live-hud">
            {livePreview.frameDataUrl && (
              <img className="kitty-live-thumb" src={livePreview.frameDataUrl} alt="Kitty Live" />
            )}
            <div style={{ minWidth: 0, flex: 1 }}>
              <div><b>🐱 Kitty Live Preview</b> · {livePreview.stage || 'running'} ({livePreview.proto})</div>
              {livePreview.stepText && <div style={{ color: '#9aa3b2', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>{livePreview.stepText}</div>}
              {livePreview.vramText && <div style={{ color: '#9aa3b2' }}>{livePreview.vramText}</div>}
            </div>
          </div>
        )}
      </div>

      <div className="monitor-bar">
        <div className="take-pills">
          <span style={{ color: 'var(--text-2)', fontSize: 11 }}>Take 版本:</span>
          {takes.length === 0 ? (
            <span style={{ color: 'var(--text-2)', fontSize: 11 }}>无已渲染版本</span>
          ) : (
            takes.map((t, idx) => (
              <button
                key={t.id}
                data-testid={`take-pill-${idx}`}
                className={`take-pill ${activeTake?.id === t.id ? 'active' : ''}`}
                onClick={() => onSelectTake(t.id)}
              >
                T{idx + 1} · {t.tier === 'draft' ? 'Draft' : t.tier === 'balanced_latent_up' ? 'LatentUp' : t.tier === 'native_1080p' ? 'Native1080p' : 'SeedVR7B'} ({t.width}×{t.height})
              </button>
            ))
          )}
        </div>
        {activeTake?.engineSummary && (
          <span style={{ color: 'var(--text-2)', fontSize: 10, maxWidth: 420, overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
            {activeTake.engineSummary}
          </span>
        )}
      </div>
    </section>
  )
}
