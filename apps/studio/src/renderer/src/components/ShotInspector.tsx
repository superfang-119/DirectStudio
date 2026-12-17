// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useEffect, useMemo, useState } from 'react'
import { appendPresetSnippet } from '@shared/directorPresets'
import {
  VIDEO_ASPECT_RATIOS,
  VIDEO_DURATION_PRESETS,
  VIDEO_RESOLUTION_TIERS,
  alignDim32,
  alignH3Frames,
  buildMediaUrl,
  detectPromptWarnings,
  framesFromDurationSec,
  isVideoPath,
  resolveVideoDimensions,
  type QualityTier,
  type ShotMode,
  type StudioAsset,
  type StudioShot,
  type TelaHardwareStatus,
  type VideoAspectRatio,
  type VideoResolutionTier
} from '@shared/studioTypes'
import { DirectorPresetDrawer } from './DirectorPresetDrawer'

interface ShotInspectorProps {
  shot: StudioShot | null
  shots?: StudioShot[]
  assets: StudioAsset[]
  hwStatus?: TelaHardwareStatus | null
  busy: boolean
  onPatchShot: (shotId: string, patch: Record<string, unknown>) => Promise<void>
  onBindRefs: (shotId: string, refs: Array<{ assetId: string; role: string; sizeMode: string; strength: number }>) => Promise<void>
  onClearRef: (shotId: string, role: 'first_frame' | 'last_frame' | 'motion' | 'ref_index', index?: number) => Promise<void>
  onPickAndBindImage?: (shotId: string, role: 'first_frame' | 'last_frame' | 'ref') => Promise<void>
  onPickMotionVideo?: (shotId: string) => Promise<void>
  onRenderDraft: (shotId: string) => void
  onRefineShot: (shotId: string, tier: QualityTier) => void
}

const VIDEO_MODES: Array<{ id: 't2va' | 'i2va' | 'ref2va' | 'motion2va'; icon: string; label: string }> = [
  { id: 't2va', icon: '📝', label: '文生视频' },
  { id: 'i2va', icon: '🖼️', label: '图生视频' },
  { id: 'ref2va', icon: '🧩', label: '参考图' },
  { id: 'motion2va', icon: '🕺', label: '参考动作' }
]

const T2VA_TEMPLATES = [
  { label: '☀ 日光街景', prompt: 'Golden morning sunlight gliding down a warm stone cafe street, gentle breeze swaying tree leaves, smooth dolly forward camera movement, crisp outdoor ambient birdsong.' },
  { label: '🌊 海风特写', prompt: 'Sunlit coastal breeze gently lifting hair of a smiling young traveler looking toward the shimmering ocean horizon, natural 35mm film color, gentle ocean surf ambient sound.' },
  { label: '🎬 室内交谈', prompt: 'Warm sunlit studio loft with soft window light, smooth lateral tracking shot past wooden desk and ceramic mug, clean room tone ambience.' }
]

const REFINE_TIERS: Array<{ value: QualityTier; label: string }> = [
  { value: 'balanced_latent_up', label: 'LatentUp 1088p (推荐 · ~25s 零驱逐)' },
  { value: 'native_1080p', label: '原生 1920×1088 直出 (特写最锐)' },
  { value: 'refine_7b', label: 'SeedVR2 7B 精修 (lab 锁色)' }
]

export const ShotInspector: React.FC<ShotInspectorProps> = ({
  shot,
  shots = [],
  assets,
  hwStatus,
  busy,
  onPatchShot,
  onBindRefs,
  onClearRef,
  onPickAndBindImage,
  onPickMotionVideo,
  onRenderDraft,
  onRefineShot
}) => {
  const [title, setTitle] = useState('')
  const [prompt, setPrompt] = useState('')
  const [refineTier, setRefineTier] = useState<QualityTier>('balanced_latent_up')
  const [addRefId, setAddRefId] = useState('')
  const [showContinuity, setShowContinuity] = useState(false)
  const [sceneTag, setSceneTag] = useState('')
  const [cutKind, setCutKind] = useState<'' | 'action' | 'reaction'>('')
  const [leadOut, setLeadOut] = useState('')
  const [nextFrame, setNextFrame] = useState('')
  const [cutMatch, setCutMatch] = useState('')
  const [loraPath, setLoraPath] = useState('')
  const [loraStrength, setLoraStrength] = useState(0.75)

  useEffect(() => {
    setTitle(shot?.title || '')
    setPrompt(shot?.prompt || '')
    setSceneTag(shot?.sceneTag || '')
    setCutKind(shot?.cutToNext?.kind || '')
    setLeadOut(shot?.cutToNext?.leadOut || '')
    setNextFrame(shot?.cutToNext?.nextFrame || '')
    setCutMatch(shot?.cutToNext?.match || '')
    setLoraPath(shot?.loraPath || '')
    setLoraStrength(typeof shot?.loraStrength === 'number' && shot.loraStrength > 0 ? shot.loraStrength : 0.75)
    if (shot && shot.preferredTier !== 'draft') {
      setRefineTier(shot.preferredTier)
    } else {
      setRefineTier('balanced_latent_up')
    }
  }, [shot?.id, shot?.title, shot?.prompt, shot?.preferredTier, shot?.sceneTag, shot?.cutToNext, shot?.loraPath, shot?.loraStrength])

  const imageAssets = useMemo(
    () => assets.filter((a) => a.kind !== 'audio' && a.kind !== 'refmod' && !isVideoPath(a.filePath)),
    [assets]
  )
  const refCapableAssets = useMemo(
    () => assets.filter((a) => a.kind !== 'audio' && !isVideoPath(a.filePath)),
    [assets]
  )
  const videoAssets = useMemo(
    () => assets.filter((a) => isVideoPath(a.filePath)),
    [assets]
  )
  const takeVideos = useMemo(() => {
    const out: Array<{ key: string; label: string; path: string }> = []
    for (const s of shots) {
      const t = s.takes.find((x) => x.id === s.activeTakeId) || s.takes[s.takes.length - 1]
      if (t?.outputPath && isVideoPath(t.outputPath)) {
        out.push({ key: `${s.id}:${t.id}`, label: `${s.code} · ${s.title} (${t.width}×${t.height})`, path: t.outputPath })
      }
    }
    return out
  }, [shots])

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

  const insertPromptToken = (tok: string) => {
    const sep = prompt.trim().length > 0 && !prompt.endsWith(' ') ? ' ' : ''
    const next = `${prompt}${sep}${tok} `
    setPrompt(next)
    void onPatchShot(shot.id, { prompt: next })
  }

  const resolvedMotionPath = shot.motionVideoPath || assets.find((a) => a.id === shot.motionVideoAssetId)?.filePath || ''
  const motionEngine = shot.motionEngine || 'omniref_motion'
  const motionStrength = shot.motionStrength ?? 0.9
  const motionEndPct = shot.motionEndPct ?? 0.65
  const motionAudioMode = shot.motionAudioMode || 'forced'

  const isModeTabActive = (tab: 't2va' | 'i2va' | 'ref2va' | 'motion2va') => {
    if (tab === 'i2va') return shot.mode === 'i2va' || shot.mode === 'fl2va'
    return shot.mode === tab
  }

  const selectModeTab = (tab: 't2va' | 'i2va' | 'ref2va' | 'motion2va') => {
    if (tab === 'i2va') {
      const next: ShotMode = shot.lastFrameAssetId ? 'fl2va' : 'i2va'
      void onPatchShot(shot.id, { mode: next })
    } else {
      void onPatchShot(shot.id, { mode: tab })
    }
  }

  const addRefBinding = async (assetId: string) => {
    if (!assetId) return
    const exists = shot.refs.some((r) => r.assetId === assetId)
    if (exists) return
    const asset = assets.find((a) => a.id === assetId)
    const nextRefs = [
      ...shot.refs,
      {
        assetId,
        role: asset?.kind === 'refmod' ? 'refmod' : 'ref',
        sizeMode: 'match',
        strength: asset?.kind === 'refmod' ? 0.85 : 1.0
      }
    ]
    await onBindRefs(shot.id, nextRefs)
    setAddRefId('')
  }

  return (
    <aside className="panel" data-testid="region-inspector">
      <div className="panel-header">
        <span className="panel-title">导演参数 · {shot.code}</span>
        <span style={{ color: 'var(--text-2)', fontSize: 11 }}>{shot.mode.toUpperCase()}</span>
      </div>

      <div className="panel-body">
        {/* 1. 4-Mode Video Workflow Switcher */}
        <div className="field">
          <label className="field-label">
            <span>视频生成模态</span>
            <span style={{ color: 'var(--text-2)', fontSize: 10 }}>
              {shot.mode === 'fl2va' ? '首尾帧双锚定' : shot.mode === 'motion2va' ? '动作迁移' : shot.mode.toUpperCase()}
            </span>
          </label>
          <div className="video-mode-tabs" data-testid="video-mode-tabs">
            {VIDEO_MODES.map((m) => (
              <button
                key={m.id}
                type="button"
                data-testid={`video-mode-${m.id}`}
                className={`video-mode-tab ${isModeTabActive(m.id) ? 'active' : ''}`}
                onClick={() => selectModeTab(m.id)}
              >
                <span>{m.icon}</span>
                <span>{m.label}</span>
              </button>
            ))}
          </div>
        </div>

        {/* 2. Title & Secondary Mode */}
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
            <label className="field-label">精细模态</label>
            <select
              className="select"
              data-testid="select-shot-mode"
              value={shot.mode}
              onChange={(e) => void onPatchShot(shot.id, { mode: e.target.value })}
            >
              <option value="t2va">T2VA (纯文生视频)</option>
              <option value="i2va">I2VA (单首帧生视频)</option>
              <option value="fl2va">FL2VA (首尾帧过渡)</option>
              <option value="ref2va">Ref2VA (多卡全参考)</option>
              <option value="motion2va">Motion2VA (参考动作)</option>
              <option value="image">Image (静态底图)</option>
              <option value="upscale_only">Upscale (仅超分)</option>
            </select>
          </div>
        </div>

        {/* 3. Mode-Specific Reference / Keyframe / Motion Panel */}
        {shot.mode === 't2va' && (
          <div className="edit-box" data-testid="t2va-controls">
            <div className="field-label" style={{ marginBottom: 4 }}>
              <span>文生视频模板（零参考图纯描述驱动）</span>
            </div>
            <div style={{ display: 'flex', flexWrap: 'wrap', gap: 4 }}>
              {T2VA_TEMPLATES.map((tpl) => (
                <button
                  key={tpl.label}
                  type="button"
                  className="btn btn-xs"
                  onClick={() => {
                    setPrompt(tpl.prompt)
                    void onPatchShot(shot.id, { prompt: tpl.prompt })
                  }}
                >
                  {tpl.label}
                </button>
              ))}
            </div>
          </div>
        )}

        {(shot.mode === 'i2va' || shot.mode === 'fl2va') && (
          <div className="edit-box" data-testid="i2va-controls">
            <div className="field-label" style={{ marginBottom: 6 }}>
              <span>首帧 / 尾帧锚定 ({shot.mode === 'fl2va' ? 'FL2VA 首尾双锚' : 'I2VA 单首帧驱动'})</span>
              {onPickAndBindImage && (
                <button
                  type="button"
                  className="btn btn-xs btn-accent"
                  onClick={() => void onPickAndBindImage(shot.id, 'first_frame')}
                >
                  📂 本地首帧
                </button>
              )}
            </div>
            <div className="field" style={{ marginBottom: 6 }}>
              <select
                className="select"
                data-testid="select-first-frame"
                value={shot.firstFrameAssetId || ''}
                onChange={(e) => void onPatchShot(shot.id, { firstFrameAssetId: e.target.value })}
              >
                <option value="">-- 选择首帧图片 --</option>
                {imageAssets.map((a) => (
                  <option key={a.id} value={a.id}>{a.name} ({a.width}×{a.height})</option>
                ))}
              </select>
            </div>
            <div className="field-label" style={{ marginBottom: 4 }}>
              <span>可选尾帧（绑定后自动切 FL2VA）</span>
              {shot.lastFrameAssetId && (
                <button className="btn btn-xs" onClick={() => {
                  void onClearRef(shot.id, 'last_frame')
                  void onPatchShot(shot.id, { mode: 'i2va' })
                }}>清除尾帧</button>
              )}
            </div>
            <select
              className="select"
              data-testid="select-last-frame"
              value={shot.lastFrameAssetId || ''}
              onChange={(e) => {
                const v = e.target.value
                void onPatchShot(shot.id, { lastFrameAssetId: v, mode: v ? 'fl2va' : 'i2va' })
              }}
            >
              <option value="">-- 无尾帧 (I2VA 模式) --</option>
              {imageAssets.map((a) => (
                <option key={a.id} value={a.id}>{a.name} ({a.width}×{a.height})</option>
              ))}
            </select>
          </div>
        )}

        {shot.mode === 'ref2va' && (
          <div className="edit-box" data-testid="ref2va-controls">
            <div className="field-label" style={{ marginBottom: 6 }}>
              <span>多参考图与 RefMod (`&lt;Picture N&gt;`)</span>
              {onPickAndBindImage && (
                <button
                  type="button"
                  className="btn btn-xs btn-accent"
                  onClick={() => void onPickAndBindImage(shot.id, 'ref')}
                >
                  📂 导入参考图
                </button>
              )}
            </div>
            <div style={{ display: 'flex', gap: 4, marginBottom: 6 }}>
              <select
                className="select"
                data-testid="select-add-ref-asset"
                value={addRefId}
                onChange={(e) => void addRefBinding(e.target.value)}
              >
                <option value="">+ 添加角色/道具/场景/RefMod...</option>
                {refCapableAssets.map((a) => (
                  <option key={a.id} value={a.id}>
                    [{a.kind === 'refmod' ? 'RefMod' : a.kind}] {a.name}
                  </option>
                ))}
              </select>
            </div>
            <div style={{ display: 'flex', flexDirection: 'column', gap: 4, marginBottom: 6 }}>
              {shot.refs.length === 0 ? (
                <div style={{ fontSize: 10, color: 'var(--text-2)' }}>暂未添加参考图，请从上方下拉或左侧三卡点击「+参考」</div>
              ) : (
                shot.refs.map((r, idx) => (
                  <div key={`${r.assetId}-${idx}`} style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', gap: 4, fontSize: 11, background: 'var(--bg-1)', padding: '3px 6px', borderRadius: 4 }}>
                    <button
                      type="button"
                      className="btn btn-xs"
                      title="点击将标签插入提示词"
                      onClick={() => insertPromptToken(`<Picture ${idx + 1}>`)}
                    >
                      &lt;Picture {idx + 1}&gt;
                    </button>
                    <span style={{ flex: 1, overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                      {assetName(r.assetId)}
                    </span>
                    <button className="btn btn-xs" onClick={() => void onClearRef(shot.id, 'ref_index', idx)}>删</button>
                  </div>
                ))
              )}
            </div>
            <label style={{ display: 'inline-flex', alignItems: 'center', gap: 5, fontSize: 11, cursor: 'pointer' }}>
              <input
                type="checkbox"
                data-testid="toggle-ref-cache-dna"
                checked={Boolean(shot.refCacheDna)}
                onChange={(e) => void onPatchShot(shot.id, { refCacheDna: e.target.checked })}
              />
              <span>启用 `--ref-cache dna` 参考编码缓存提速</span>
            </label>
          </div>
        )}

        {shot.mode === 'motion2va' && (
          <div className="edit-box" data-testid="motion2va-controls">
            <div className="field-label" style={{ marginBottom: 6 }}>
              <span>🕺 参考动作视频 (`&lt;Video 1&gt;`)</span>
              {onPickMotionVideo && (
                <button
                  type="button"
                  className="btn btn-xs btn-accent"
                  data-testid="btn-pick-motion-video"
                  onClick={() => void onPickMotionVideo(shot.id)}
                >
                  📂 本地视频
                </button>
              )}
            </div>

            {resolvedMotionPath && (
              <div className="edit-source-row" style={{ marginBottom: 6 }}>
                <video
                  className="edit-source-thumb"
                  src={buildMediaUrl(resolvedMotionPath)}
                  muted
                  loop
                  playsInline
                />
                <div style={{ minWidth: 0, flex: 1 }}>
                  <div style={{ fontSize: 11, fontWeight: 700, overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                    {resolvedMotionPath.split(/[\\/]/).pop()}
                  </div>
                  <div style={{ fontSize: 10, color: 'var(--text-2)', marginTop: 2 }}>
                    {motionEngine === 'controlnet_canny' ? '自动提取 Canny 边缘控制' : '0.25MP 视频动作特征驱动'}
                  </div>
                </div>
                <button className="btn btn-xs" onClick={() => void onClearRef(shot.id, 'motion')}>清除</button>
              </div>
            )}

            <div className="field" style={{ marginBottom: 6 }}>
              <select
                className="select"
                data-testid="select-motion-source"
                value={shot.motionVideoAssetId || shot.motionVideoPath || ''}
                onChange={(e) => {
                  const v = e.target.value
                  if (!v) return
                  const va = videoAssets.find((x) => x.id === v)
                  if (va) {
                    void onPatchShot(shot.id, { motionVideoAssetId: va.id, motionVideoPath: va.filePath })
                  } else {
                    void onPatchShot(shot.id, { motionVideoAssetId: '', motionVideoPath: v })
                  }
                }}
              >
                <option value="">-- 选择资产库视频或已有镜头 Take --</option>
                {videoAssets.map((v) => (
                  <option key={v.id} value={v.id}>[资产] {v.name} ({v.width}×{v.height})</option>
                ))}
                {takeVideos.map((tv) => (
                  <option key={tv.key} value={tv.path}>[Take] {tv.label}</option>
                ))}
              </select>
            </div>

            <div className="field" style={{ marginBottom: 6 }}>
              <label className="field-label">
                <span>主体/角色参考图 (`&lt;Picture 1&gt;`)</span>
                <div style={{ display: 'flex', gap: 4 }}>
                  <button type="button" className="btn btn-xs" onClick={() => insertPromptToken('<Picture 1>')}>+&lt;Picture 1&gt;</button>
                  <button type="button" className="btn btn-xs" onClick={() => insertPromptToken('<Video 1>')}>+&lt;Video 1&gt;</button>
                </div>
              </label>
              <select
                className="select"
                data-testid="select-motion-char-ref"
                value={shot.refs[0]?.assetId || shot.firstFrameAssetId || ''}
                onChange={(e) => {
                  const id = e.target.value
                  if (!id) {
                    void onBindRefs(shot.id, [])
                  } else {
                    void onBindRefs(shot.id, [{ assetId: id, role: 'ref', sizeMode: 'match', strength: 1.0 }])
                  }
                }}
              >
                <option value="">-- 可选：选择主角或场景参考图 --</option>
                {refCapableAssets.map((a) => (
                  <option key={a.id} value={a.id}>{a.name} ({a.width}×{a.height})</option>
                ))}
              </select>
            </div>

            <div className="field" style={{ marginBottom: 6 }}>
              <label className="field-label">
                <span>动作驱动引擎</span>
                <span style={{ fontSize: 10, color: motionEngine === 'controlnet_canny' ? (hwStatus?.videoCapabilities?.motion2vaControlnet ? 'var(--green)' : 'var(--amber)') : 'var(--green)' }}>
                  {motionEngine === 'controlnet_canny'
                    ? (hwStatus?.videoCapabilities?.motion2vaControlnet ? '● ControlNet 就绪' : '● 未检出 Union 权重')
                    : '● OmniRef 就绪'}
                </span>
              </label>
              <select
                className="select"
                data-testid="select-motion-engine"
                value={motionEngine}
                onChange={(e) => void onPatchShot(shot.id, { motionEngine: e.target.value })}
              >
                <option value="omniref_motion">OmniRef 视频动作驱动 (0.25mp · 推荐)</option>
                <option value="controlnet_canny">Fun ControlNet Union (自动提取 Canny 轮廓)</option>
              </select>
            </div>

            {motionEngine === 'omniref_motion' ? (
              <div className="field" style={{ marginBottom: 0 }}>
                <label className="field-label">参考动作音轨路由</label>
                <select
                  className="select"
                  data-testid="select-motion-audio"
                  value={motionAudioMode}
                  onChange={(e) => void onPatchShot(shot.id, { motionAudioMode: e.target.value })}
                >
                  <option value="forced">跟随参考动作视频节奏/原声 (forced)</option>
                  <option value="generate">由提示词全新生成现场声 (generate)</option>
                  <option value="none">静音输出 (none)</option>
                </select>
              </div>
            ) : (
              <div className="grid-2">
                <div className="field" style={{ marginBottom: 0 }}>
                  <label className="field-label">控制强度 ({motionStrength.toFixed(2)})</label>
                  <input
                    type="range"
                    data-testid="input-motion-strength"
                    min={0.3}
                    max={1.3}
                    step={0.05}
                    value={motionStrength}
                    onChange={(e) => void onPatchShot(shot.id, { motionStrength: Number(e.target.value) })}
                  />
                </div>
                <div className="field" style={{ marginBottom: 0 }}>
                  <label className="field-label">截止步占比 ({motionEndPct.toFixed(2)})</label>
                  <input
                    type="range"
                    data-testid="input-motion-end-pct"
                    min={0.3}
                    max={1.0}
                    step={0.05}
                    value={motionEndPct}
                    onChange={(e) => void onPatchShot(shot.id, { motionEndPct: Number(e.target.value) })}
                  />
                </div>
              </div>
            )}
          </div>
        )}

        {/* 4. Video Resolution Tiers, Aspect Ratio Grid & Duration Controls */}
        {(() => {
          const curRes: VideoResolutionTier = shot.videoResolution || '544p'
          const curRatio: VideoAspectRatio = shot.videoAspectRatio || '16:9'
          const effFps = shot.fps > 0 ? shot.fps : 24
          const durSec = Number((alignedFrames / effFps).toFixed(2))
          const mp = ((alignedW * alignedH) / 1e6).toFixed(2)

          const applyResAndRatio = (nextRes: VideoResolutionTier, nextRatio: VideoAspectRatio) => {
            if (nextRes === 'custom') {
              void onPatchShot(shot.id, { videoResolution: 'custom', videoAspectRatio: nextRatio })
              return
            }
            const d = resolveVideoDimensions(nextRes, nextRatio)
            void onPatchShot(shot.id, {
              videoResolution: nextRes,
              videoAspectRatio: nextRatio,
              width: d.width,
              height: d.height
            })
          }

          return (
            <>
              <div className="field">
                <div className="field-label">
                  <span>视频分辨率</span>
                  <span style={{ color: 'var(--text-2)' }}>{alignedW}×{alignedH} · {mp} MP</span>
                </div>
                <div className="tier-segment" data-testid="video-res-tiers">
                  {VIDEO_RESOLUTION_TIERS.map((t) => (
                    <button
                      key={t.id}
                      type="button"
                      data-testid={`video-res-${t.id}`}
                      className={`tier-btn ${curRes === t.id ? 'active' : ''}`}
                      onClick={() => applyResAndRatio(t.id, curRatio)}
                      title={t.hint}
                    >
                      {t.label}
                    </button>
                  ))}
                  <button
                    type="button"
                    data-testid="video-res-custom"
                    className={`tier-btn ${curRes === 'custom' ? 'active' : ''}`}
                    onClick={() => void onPatchShot(shot.id, { videoResolution: 'custom' })}
                  >
                    自定义
                  </button>
                </div>
              </div>

              <div className="field">
                <div className="field-label">
                  <span>画面比例</span>
                  <span style={{ color: 'var(--text-2)' }}>{curRatio}</span>
                </div>
                <div className="ratio-grid" style={{ gridTemplateColumns: 'repeat(3, 1fr)' }} data-testid="video-ratio-grid">
                  {VIDEO_ASPECT_RATIOS.map((r) => {
                    const maxDim = 12
                    const gw = r.rw >= r.rh ? maxDim : Math.max(5, Math.round((maxDim * r.rw) / r.rh))
                    const gh = r.rh >= r.rw ? maxDim : Math.max(5, Math.round((maxDim * r.rh) / r.rw))
                    const tid = `video-ratio-${r.id.replace(':', '-')}`
                    return (
                      <button
                        key={r.id}
                        type="button"
                        data-testid={tid}
                        className={`ratio-btn ${curRatio === r.id ? (curRes === 'custom' ? 'soft' : 'active') : ''}`}
                        onClick={() => applyResAndRatio(curRes === 'custom' ? '544p' : curRes, r.id)}
                      >
                        <span className="ratio-glyph" style={{ width: gw, height: gh }} />
                        <span>{r.label}</span>
                      </button>
                    )
                  })}
                </div>
              </div>

              <div className="dim-row" style={{ marginBottom: 8 }}>
                <div className="dim-input-wrap">
                  <span style={{ fontSize: 10, color: 'var(--text-2)' }}>W</span>
                  <input
                    className="input"
                    data-testid="video-width-input"
                    type="number"
                    step={32}
                    min={256}
                    max={2560}
                    value={shot.width}
                    onChange={(e) => void onPatchShot(shot.id, { width: Number(e.target.value) || 960, videoResolution: 'custom' })}
                  />
                </div>
                <button
                  type="button"
                  className="btn btn-xs"
                  data-testid="btn-video-swap-dims"
                  title="互换宽高（横竖切换）"
                  onClick={() => void onPatchShot(shot.id, { width: shot.height, height: shot.width, videoResolution: 'custom' })}
                >
                  ⇄
                </button>
                <div className="dim-input-wrap">
                  <span style={{ fontSize: 10, color: 'var(--text-2)' }}>H</span>
                  <input
                    className="input"
                    data-testid="video-height-input"
                    type="number"
                    step={32}
                    min={256}
                    max={2560}
                    value={shot.height}
                    onChange={(e) => void onPatchShot(shot.id, { height: Number(e.target.value) || 544, videoResolution: 'custom' })}
                  />
                </div>
              </div>

              <div className="field" data-testid="video-duration-controls">
                <div className="field-label">
                  <span>视频时长</span>
                  <span style={{ color: 'var(--text-2)' }}>{alignedFrames}f · {durSec.toFixed(2)}s @ {effFps}fps</span>
                </div>
                <div className="tier-segment" style={{ gridTemplateColumns: 'repeat(6, 1fr)', marginBottom: 6 }}>
                  {VIDEO_DURATION_PRESETS.map((d) => {
                    const targetFrames = framesFromDurationSec(d.sec, effFps)
                    return (
                      <button
                        key={d.sec}
                        type="button"
                        data-testid={`video-dur-${d.sec}s`}
                        className={`tier-btn ${alignedFrames === targetFrames ? 'active' : ''}`}
                        onClick={() => void onPatchShot(shot.id, { frames: targetFrames })}
                      >
                        {d.label}
                      </button>
                    )
                  })}
                </div>
                <div style={{ display: 'flex', alignItems: 'center', gap: 6 }}>
                  <input
                    type="range"
                    min={0.5}
                    max={15}
                    step={0.5}
                    value={Math.min(15, Math.max(0.5, durSec))}
                    onChange={(e) => void onPatchShot(shot.id, { frames: framesFromDurationSec(Number(e.target.value) || 2.3, effFps) })}
                    style={{ flex: 1 }}
                    aria-label="视频时长滑块"
                  />
                  <input
                    className="input"
                    data-testid="video-duration-input"
                    type="number"
                    step={0.5}
                    min={0.5}
                    max={15}
                    style={{ width: 58, padding: '4px 6px' }}
                    value={durSec}
                    onChange={(e) => void onPatchShot(shot.id, { frames: framesFromDurationSec(Number(e.target.value) || 2.3, effFps) })}
                    title="秒数 (自动对齐 17k+5 帧)"
                  />
                  <span style={{ fontSize: 10, color: 'var(--text-2)' }}>s</span>
                  <input
                    className="input"
                    data-testid="video-frames-input"
                    type="number"
                    min={5}
                    max={362}
                    style={{ width: 58, padding: '4px 6px' }}
                    value={shot.frames}
                    onChange={(e) => void onPatchShot(shot.id, { frames: Number(e.target.value) || 56 })}
                    title="H3 帧数 (17k+5)"
                  />
                  <span style={{ fontSize: 10, color: 'var(--text-2)' }}>f</span>
                </div>
              </div>
            </>
          )
        })()}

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

        <DirectorPresetDrawer
          testIdPrefix="director-presets"
          onApplySnippet={(snip) => {
            const merged = appendPresetSnippet(prompt, snip)
            setPrompt(merged)
            void onPatchShot(shot.id, { prompt: merged })
          }}
        />

        <div
          className="field"
          data-testid="shot-continuity-panel"
          style={{
            border: '1px solid var(--border)',
            borderRadius: 6,
            padding: '6px 8px',
            background: 'rgba(255,255,255,0.02)'
          }}
        >
          <div
            style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', cursor: 'pointer' }}
            data-testid="shot-continuity-toggle"
            role="button"
            tabIndex={0}
            onClick={() => setShowContinuity((v) => !v)}
            onKeyDown={(e) => {
              if (e.key === 'Enter' || e.key === ' ') {
                e.preventDefault()
                setShowContinuity((v) => !v)
              }
            }}
          >
            <span style={{ fontSize: 11, fontWeight: 700 }}>
              🔗 跨镜连戏 (cutToNext){cutKind ? ` · ${cutKind}` : ''}{sceneTag ? ` · ${sceneTag}` : ''}
            </span>
            <span style={{ fontSize: 10, color: 'var(--text-2)' }}>{showContinuity ? '收起 ▲' : '展开 ▼'}</span>
          </div>

          {showContinuity && (() => {
            const curIdx = shots.findIndex((s) => s.id === shot.id)
            const prevShot = curIdx > 0 ? shots[curIdx - 1] : null
            const nextShot = curIdx >= 0 && curIdx + 1 < shots.length ? shots[curIdx + 1] : null
            const commitContinuity = (nextKind = cutKind, nextTag = sceneTag, nextLead = leadOut, nextNf = nextFrame, nextM = cutMatch) => {
              void onPatchShot(shot.id, {
                sceneTag: nextTag,
                cutToNext: nextKind ? { kind: nextKind, leadOut: nextLead, nextFrame: nextNf, match: nextM } : null
              })
            }
            return (
              <div style={{ marginTop: 8 }}>
                {prevShot?.cutToNext?.kind && (
                  <div style={{ fontSize: 10, color: 'var(--green)', marginBottom: 6 }}>
                    ↙ 将自动承接前镜 ({prevShot.code}) 的「{prevShot.cutToNext.kind}」连戏起幅描述
                  </div>
                )}
                <div className="grid-2">
                  <div className="field">
                    <label className="field-label">同场分组 (sceneTag)</label>
                    <input
                      className="input"
                      data-testid="shot-scene-tag"
                      value={sceneTag}
                      placeholder="如 SC01"
                      onChange={(e) => setSceneTag(e.target.value)}
                      onBlur={() => commitContinuity()}
                    />
                  </div>
                  <div className="field">
                    <label className="field-label">衔接下一镜 ({nextShot ? nextShot.code : '无后续'})</label>
                    <select
                      className="select"
                      data-testid="shot-cut-kind"
                      value={cutKind}
                      onChange={(e) => {
                        const k = e.target.value as '' | 'action' | 'reaction'
                        setCutKind(k)
                        commitContinuity(k)
                      }}
                    >
                      <option value="">关闭连戏</option>
                      <option value="action">action · 同一动作延续</option>
                      <option value="reaction">reaction · 反应镜反打</option>
                    </select>
                  </div>
                </div>
                {cutKind && (
                  <>
                    <div className="field">
                      <label className="field-label">切镜前收尾动作 (leadOut, 英文)</label>
                      <input
                        className="input"
                        data-testid="shot-cut-leadout"
                        value={leadOut}
                        placeholder="如 Hand brings phone to right ear while eyes glance left"
                        onChange={(e) => setLeadOut(e.target.value)}
                        onBlur={() => commitContinuity()}
                      />
                    </div>
                    <div className="field">
                      <label className="field-label">下镜开头构图姿态 (nextFrame, 英文)</label>
                      <input
                        className="input"
                        data-testid="shot-cut-nextframe"
                        value={nextFrame}
                        placeholder="如 Close-up over shoulder on stairwell door opening"
                        onChange={(e) => setNextFrame(e.target.value)}
                        onBlur={() => commitContinuity()}
                      />
                    </div>
                    <div className="field" style={{ marginBottom: 2 }}>
                      <label className="field-label">切点共享视觉锚点 (match, 英文)</label>
                      <input
                        className="input"
                        data-testid="shot-cut-match"
                        value={cutMatch}
                        placeholder="如 charcoal coat collar and sunlit parapet"
                        onChange={(e) => setCutMatch(e.target.value)}
                        onBlur={() => commitContinuity()}
                      />
                    </div>
                  </>
                )}
              </div>
            )
          })()}
        </div>

        <div className="field">
          <label className="field-label">分镜动态 LoRA（tela serve 请求级切换，零重启）</label>
          <div style={{ display: 'flex', gap: 6 }}>
            <select
              className="select"
              data-testid="shot-lora-select"
              style={{ flex: 1 }}
              value={loraPath}
              onChange={(e) => {
                const v = e.target.value
                setLoraPath(v)
                void onPatchShot(shot.id, { loraPath: v, loraStrength })
              }}
            >
              <option value="">-- 默认 / 跟随 Worker --</option>
              {(hwStatus?.discoveredLoras || []).map((lr) => (
                <option key={lr.path} value={lr.path}>{lr.name}</option>
              ))}
            </select>
            <input
              className="input"
              data-testid="shot-lora-strength"
              type="number"
              min={0.1}
              max={1.5}
              step={0.05}
              style={{ width: 68 }}
              title="LoRA 权重 (0.10..1.50)"
              value={loraStrength}
              onChange={(e) => {
                const raw = Number(e.target.value)
                const clamped = Number.isFinite(raw) ? Math.min(1.5, Math.max(0.1, raw)) : 0.75
                setLoraStrength(clamped)
                if (loraPath) {
                  void onPatchShot(shot.id, { loraPath, loraStrength: clamped })
                }
              }}
            />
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
