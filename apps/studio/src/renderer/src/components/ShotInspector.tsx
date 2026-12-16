// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useEffect, useState } from 'react'
import {
  alignDim32,
  alignH3Frames,
  detectPromptWarnings,
  type QualityTier,
  type ShotMode,
  type StudioAsset,
  type StudioShot
} from '@shared/studioTypes'

interface ShotInspectorProps {
  shot: StudioShot | null
  assets: StudioAsset[]
  busy: boolean
  onPatchShot: (shotId: string, patch: Record<string, unknown>) => Promise<void>
  onClearRef: (shotId: string, role: 'first_frame' | 'last_frame' | 'ref_index', index?: number) => Promise<void>
  onRenderDraft: (shotId: string) => void
  onRefineShot: (shotId: string, tier: QualityTier) => void
}

const MODES: Array<{ value: ShotMode; label: string }> = [
  { value: 'fl2va', label: 'FL2VA (首尾帧)' },
  { value: 'i2va', label: 'I2VA (首帧生视频)' },
  { value: 'ref2va', label: 'Ref2VA (多卡全参考)' },
  { value: 't2va', label: 'T2VA (纯文生视频)' },
  { value: 'image', label: 'Ideogram 生图' },
  { value: 'upscale_only', label: '仅超分' }
]

const REFINE_TIERS: Array<{ value: QualityTier; label: string }> = [
  { value: 'balanced_latent_up', label: 'LatentUp 1088p (推荐 · ~25s 零驱逐)' },
  { value: 'native_1080p', label: '原生 1920×1088 直出 (特写最锐)' },
  { value: 'refine_7b', label: 'SeedVR2 7B 精修 (lab 锁色)' }
]

export const ShotInspector: React.FC<ShotInspectorProps> = ({
  shot,
  assets,
  busy,
  onPatchShot,
  onClearRef,
  onRenderDraft,
  onRefineShot
}) => {
  const [title, setTitle] = useState('')
  const [prompt, setPrompt] = useState('')
  const [refineTier, setRefineTier] = useState<QualityTier>('balanced_latent_up')

  useEffect(() => {
    setTitle(shot?.title || '')
    setPrompt(shot?.prompt || '')
    if (shot && shot.preferredTier !== 'draft') {
      setRefineTier(shot.preferredTier)
    } else {
      setRefineTier('balanced_latent_up')
    }
  }, [shot?.id, shot?.title, shot?.prompt, shot?.preferredTier])

  if (!shot) {
    return (
      <aside className="panel" data-testid="region-inspector">
        <div className="panel-header"><span className="panel-title">导演参数检查器</span></div>
        <div className="panel-body" style={{ color: 'var(--text-2)', paddingTop: 40, textAlign: 'center' }}>
          请在下方故事板选择或新增镜头
        </div>
      </aside>
    )
  }

  const assetName = (id?: string) => assets.find((a) => a.id === id)?.name || id || '未绑定'
  const alignedFrames = alignH3Frames(shot.frames)
  const alignedW = alignDim32(shot.width)
  const alignedH = alignDim32(shot.height)
  const warnings = detectPromptWarnings(prompt, shot.mode)

  const commitPromptIfChanged = () => {
    if (prompt !== shot.prompt) {
      void onPatchShot(shot.id, { prompt })
    }
  }

  const commitTitleIfChanged = () => {
    if (title !== shot.title && title.trim()) {
      void onPatchShot(shot.id, { title: title.trim() })
    }
  }

  return (
    <aside className="panel" data-testid="region-inspector">
      <div className="panel-header">
        <span className="panel-title">导演参数 · {shot.code}</span>
        <span style={{ color: 'var(--text-2)', fontSize: 11 }}>{shot.mode.toUpperCase()}</span>
      </div>

      <div className="panel-body">
        <div className="grid-2">
          <div className="field">
            <label className="field-label">镜头标题</label>
            <input
              className="input"
              value={title}
              onChange={(e) => setTitle(e.target.value)}
              onBlur={commitTitleIfChanged}
            />
          </div>
          <div className="field">
            <label className="field-label">生成模态</label>
            <select
              className="select"
              value={shot.mode}
              onChange={(e) => void onPatchShot(shot.id, { mode: e.target.value })}
            >
              {MODES.map((m) => <option key={m.value} value={m.value}>{m.label}</option>)}
            </select>
          </div>
        </div>

        <div className="grid-3">
          <div className="field">
            <label className="field-label"><span>宽</span><span style={{ color: 'var(--text-2)' }}>{alignedW}</span></label>
            <input
              className="input"
              type="number"
              step={32}
              value={shot.width}
              onChange={(e) => void onPatchShot(shot.id, { width: Number(e.target.value) || 960 })}
            />
          </div>
          <div className="field">
            <label className="field-label"><span>高</span><span style={{ color: 'var(--text-2)' }}>{alignedH}</span></label>
            <input
              className="input"
              type="number"
              step={32}
              value={shot.height}
              onChange={(e) => void onPatchShot(shot.id, { height: Number(e.target.value) || 544 })}
            />
          </div>
          <div className="field">
            <label className="field-label"><span>帧数</span><span style={{ color: 'var(--text-2)' }}>对齐 {alignedFrames}f</span></label>
            <input
              className="input"
              type="number"
              min={5}
              max={362}
              value={shot.frames}
              onChange={(e) => void onPatchShot(shot.id, { frames: Number(e.target.value) || 56 })}
            />
          </div>
        </div>

        <div className="grid-2">
          <div className="field">
            <label className="field-label">随机种子 (Seed)</label>
            <input
              className="input"
              type="number"
              value={shot.seed}
              onChange={(e) => void onPatchShot(shot.id, { seed: Number(e.target.value) || 20261215 })}
            />
          </div>
          <div className="field">
            <label className="field-label">原生音频 / Spark</label>
            <div style={{ display: 'flex', gap: 8, paddingTop: 4 }}>
              <label style={{ display: 'flex', alignItems: 'center', gap: 4, cursor: 'pointer' }}>
                <input
                  type="checkbox"
                  checked={shot.generateAudio}
                  onChange={(e) => void onPatchShot(shot.id, { generateAudio: e.target.checked })}
                />
                声音
              </label>
              <label style={{ display: 'flex', alignItems: 'center', gap: 4, cursor: 'pointer' }}>
                <input
                  type="checkbox"
                  checked={shot.spark}
                  onChange={(e) => void onPatchShot(shot.id, { spark: e.target.checked })}
                />
                Spark
              </label>
            </div>
          </div>
        </div>

        <div className="field">
          <label className="field-label">
            <span>导演提示词 (H3 CFG=1.0 正向语法)</span>
            <span style={{ color: 'var(--text-2)' }}>{prompt.length} chars</span>
          </label>
          <textarea
            className="textarea"
            data-testid="inspector-prompt"
            value={prompt}
            onChange={(e) => setPrompt(e.target.value)}
            onBlur={commitPromptIfChanged}
            placeholder="描述主体、动作、光影与现场声学氛围（禁写 no music 等否定词）..."
          />
          {warnings.length > 0 ? (
            <div className="lint-box" data-testid="prompt-lint-warn">
              {warnings.map((w, i) => <div key={i}>• {w}</div>)}
            </div>
          ) : (
            <div className="lint-ok" data-testid="prompt-lint-ok">✓ 通过 H3 正向词静态门禁</div>
          )}
        </div>

        <div className="field">
          <label className="field-label">已绑定三卡 / 首尾帧</label>
          <div style={{ display: 'flex', flexDirection: 'column', gap: 4, fontSize: 11 }}>
            <div style={{ display: 'flex', justifyContent: 'space-between', background: 'var(--bg-2)', padding: '4px 8px', borderRadius: 5 }}>
              <span>首帧: {assetName(shot.firstFrameAssetId)}</span>
              {shot.firstFrameAssetId && (
                <button className="btn btn-xs" onClick={() => void onClearRef(shot.id, 'first_frame')}>清除</button>
              )}
            </div>
            <div style={{ display: 'flex', justifyContent: 'space-between', background: 'var(--bg-2)', padding: '4px 8px', borderRadius: 5 }}>
              <span>尾帧: {assetName(shot.lastFrameAssetId)}</span>
              {shot.lastFrameAssetId && (
                <button className="btn btn-xs" onClick={() => void onClearRef(shot.id, 'last_frame')}>清除</button>
              )}
            </div>
            {shot.refs.map((r, i) => (
              <div key={`${r.assetId}-${i}`} style={{ display: 'flex', justifyContent: 'space-between', background: 'var(--bg-2)', padding: '4px 8px', borderRadius: 5 }}>
                <span>参考 {i + 1}: {assetName(r.assetId)} ({r.sizeMode})</span>
                <button className="btn btn-xs" onClick={() => void onClearRef(shot.id, 'ref_index', i)}>移除</button>
              </div>
            ))}
          </div>
        </div>

        <div className="field">
          <label className="field-label">Refine 精修档位</label>
          <select
            className="select"
            value={refineTier}
            onChange={(e) => {
              const t = e.target.value as QualityTier
              setRefineTier(t)
              void onPatchShot(shot.id, { preferredTier: t })
            }}
          >
            {REFINE_TIERS.map((t) => <option key={t.value} value={t.value}>{t.label}</option>)}
          </select>
        </div>

        <div className="grid-2" style={{ marginTop: 12 }}>
          <button
            className="btn btn-accent"
            style={{ padding: '8px 10px' }}
            disabled={busy || warnings.some((w) => w.includes('禁用') || w.includes('为空'))}
            onClick={() => {
              commitPromptIfChanged()
              onRenderDraft(shot.id)
            }}
          >
            ⚡ 极速 Draft 草稿
          </button>
          <button
            className="btn btn-purple"
            style={{ padding: '8px 10px' }}
            disabled={busy || warnings.some((w) => w.includes('禁用') || w.includes('为空'))}
            onClick={() => {
              commitPromptIfChanged()
              onRefineShot(shot.id, refineTier)
            }}
          >
            ✨ Refine 精修
          </button>
        </div>
      </div>
    </aside>
  )
}
