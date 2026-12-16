// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useMemo, useState } from 'react'
import {
  FALLBACK_IMAGE_MODELS,
  IMAGE_ASPECT_RATIOS,
  IMAGE_RESOLUTION_TIERS,
  alignDim32,
  buildMediaUrl,
  isVideoPath,
  resolveImageDimensions,
  type ImageAspectRatio,
  type ImageModelDescriptor,
  type ImageModelId,
  type ImageResolutionTier,
  type StudioAsset,
  type TelaHardwareStatus
} from '@shared/studioTypes'

interface ImageStudioViewProps {
  assets: StudioAsset[]
  selectedAssetId: string
  hasSelectedShot: boolean
  busy: boolean
  hwStatus: TelaHardwareStatus | null
  onSelectAsset: (assetId: string) => void
  onGenerateImage: (params: {
    kind: 'character' | 'prop' | 'scene'
    name: string
    prompt: string
    model: ImageModelId
    customCheckpoint?: string
    resolution?: Exclude<ImageResolutionTier, 'custom'>
    aspectRatio?: ImageAspectRatio
    width: number
    height: number
    steps: number
    seed: number
    sampler?: string
    cfg?: number
    useSkinLora: boolean
    loraPath?: string
    loraStrength?: number
    upscaler: 'none' | 'relayvsr_x2' | 'seedvr2_7b'
    refAssetIds: string[]
  }) => Promise<{ assetId: string; wallSec?: number; peakVram?: string; model?: string } | null>
  onUpscaleAsset: (asset: StudioAsset, engine: 'relayvsr_x2' | 'seedvr2_7b') => Promise<void>
  onBakeRefMod: (asset: StudioAsset) => Promise<void>
  onBindAsFirstFrame: (asset: StudioAsset) => Promise<void>
  onCreateShotFromImage: (asset: StudioAsset) => Promise<void>
  onOpenFolder: (filePath: string) => void
  onDeleteAsset: (assetId: string) => void
}

const PROMPT_PRESETS: Array<{ label: string; kind: 'character' | 'prop' | 'scene'; prompt: string }> = [
  {
    label: '☀ 自然日光人像',
    kind: 'character',
    prompt: 'Bright natural morning sunlight portrait of a smiling young creator, crisp eyes, 85mm lens, clean warm background, Kodak Portra 400., skntxtr'
  },
  {
    label: '🏙 晨光街景空镜',
    kind: 'scene',
    prompt: 'Sunlit modern cafe street corner in clear golden morning light, warm wood storefront, crisp architectural details, natural daylight 35mm film color.'
  },
  {
    label: '📦 极简产品棚拍',
    kind: 'prop',
    prompt: 'Clean bright softbox studio photography of sleek aluminum mechanical object on light warm stone table, crisp surface texture, 50mm macro.'
  },
  {
    label: '🌿 国风清透景致',
    kind: 'scene',
    prompt: 'Bright clear daylight Chinese courtyard with white walls, bamboo shadows, warm sunlit stone steps, natural film color.'
  }
]

export const ImageStudioView: React.FC<ImageStudioViewProps> = ({
  assets,
  selectedAssetId,
  hasSelectedShot,
  busy,
  hwStatus,
  onSelectAsset,
  onGenerateImage,
  onUpscaleAsset,
  onBakeRefMod,
  onBindAsFirstFrame,
  onCreateShotFromImage,
  onOpenFolder,
  onDeleteAsset
}) => {
  const models: ImageModelDescriptor[] = useMemo(() => {
    const base = hwStatus?.imageModels && hwStatus.imageModels.length > 0 ? hwStatus.imageModels : FALLBACK_IMAGE_MODELS
    return [
      ...base,
      {
        id: 'custom',
        label: '自定义本地 Checkpoint',
        family: 'custom',
        defaultSteps: 8,
        supportsSkinLora: false,
        supportsRefs: true,
        description: '从已扫描模型列表或本地磁盘选择任意 .safetensors 权重',
        checkpointPath: '',
        available: true
      }
    ]
  }, [hwStatus])

  const imageAssets = useMemo(
    () =>
      [...assets]
        .filter((a) => a.kind !== 'audio' && a.kind !== 'refmod' && !isVideoPath(a.filePath))
        .reverse(),
    [assets]
  )

  const [modelId, setModelId] = useState<ImageModelId>('ideogram_4_6')
  const [customCheckpoint, setCustomCheckpoint] = useState('')
  const [resolutionTier, setResolutionTier] = useState<ImageResolutionTier>('1k')
  const [aspectRatio, setAspectRatio] = useState<ImageAspectRatio>('1:1')
  const [width, setWidth] = useState(1024)
  const [height, setHeight] = useState(1024)

  const [kind, setKind] = useState<'character' | 'prop' | 'scene'>('character')
  const [name, setName] = useState('Sunlit_Hero')
  const [prompt, setPrompt] = useState(PROMPT_PRESETS[0].prompt)

  const [steps, setSteps] = useState(8)
  const [seed, setSeed] = useState(20261216)
  const [sampler, setSampler] = useState('euler')
  const [cfg, setCfg] = useState(1.0)
  const [useSkinLora, setUseSkinLora] = useState(true)
  const [loraPath, setLoraPath] = useState('')
  const [loraStrength, setLoraStrength] = useState(0.75)
  const [upscaler, setUpscaler] = useState<'none' | 'relayvsr_x2' | 'seedvr2_7b'>('none')
  const [refAssetIds, setRefAssetIds] = useState<string[]>([])

  const [showExtraModels, setShowExtraModels] = useState(false)
  const [generating, setGenerating] = useState(false)
  const [zoomActual, setZoomActual] = useState(false)
  const [lastMeta, setLastMeta] = useState<{ model: string; wallSec: number; peakVram: string } | null>(null)

  const activeModel = models.find((m) => m.id === modelId) || models[0]
  const previewAsset = imageAssets.find((a) => a.id === selectedAssetId) || imageAssets[0] || null

  const applyModelSelection = (id: ImageModelId) => {
    setModelId(id)
    const found = models.find((m) => m.id === id)
    if (found) setSteps(found.defaultSteps)
    if (id === 'custom' && !customCheckpoint && hwStatus?.discoveredCheckpoints && hwStatus.discoveredCheckpoints.length > 0) {
      setCustomCheckpoint(hwStatus.discoveredCheckpoints[0].path || hwStatus.discoveredCheckpoints[0].name)
    }
  }

  const applyTierAndRatio = (nextTier: ImageResolutionTier, nextRatio: ImageAspectRatio) => {
    setResolutionTier(nextTier)
    setAspectRatio(nextRatio)
    if (nextTier !== 'custom') {
      const dims = resolveImageDimensions(nextTier, nextRatio)
      setWidth(dims.width)
      setHeight(dims.height)
    }
  }

  const swapDimensions = () => {
    setResolutionTier('custom')
    setWidth(height)
    setHeight(width)
  }

  const toggleRefAsset = (assetId: string) => {
    setRefAssetIds((prev) => {
      if (prev.includes(assetId)) return prev.filter((id) => id !== assetId)
      if (prev.length >= 4) return prev
      return [...prev, assetId]
    })
  }

  const handlePickCustomCheckpoint = async () => {
    const p = await window.directStudio.pickFile({
      title: '选择本地 Checkpoint 权重 (.safetensors)',
      filters: [{ name: 'Safetensors Model', extensions: ['safetensors'] }]
    })
    if (p) setCustomCheckpoint(p)
  }

  const handlePickLora = async () => {
    const p = await window.directStudio.pickFile({
      title: '选择本地 LoRA 权重 (.safetensors)',
      filters: [{ name: 'Safetensors LoRA', extensions: ['safetensors'] }]
    })
    if (p) setLoraPath(p)
  }

  const handleGenerate = async () => {
    if (!prompt.trim()) return
    setGenerating(true)
    try {
      const w = alignDim32(width)
      const h = alignDim32(height)
      setWidth(w)
      setHeight(h)
      const res = await onGenerateImage({
        kind,
        name: name.trim() || `${modelId}_img`,
        prompt,
        model: modelId,
        customCheckpoint: modelId === 'custom' ? customCheckpoint : undefined,
        resolution: resolutionTier !== 'custom' ? resolutionTier : undefined,
        aspectRatio,
        width: w,
        height: h,
        steps,
        seed,
        sampler,
        cfg,
        useSkinLora,
        loraPath: loraPath.trim() || undefined,
        loraStrength,
        upscaler,
        refAssetIds
      })
      if (res?.assetId) {
        onSelectAsset(res.assetId)
        setLastMeta({
          model: res.model || modelId,
          wallSec: res.wallSec || 0,
          peakVram: res.peakVram || ''
        })
      }
    } finally {
      setGenerating(false)
    }
  }

  const reuseFromAsset = (a: StudioAsset) => {
    if (a.prompt) setPrompt(a.prompt)
    if (a.kind === 'character' || a.kind === 'prop' || a.kind === 'scene') setKind(a.kind)
    setName(`${a.name}_v2`)
    if (a.width > 0 && a.height > 0) {
      setWidth(alignDim32(a.width))
      setHeight(alignDim32(a.height))
      setResolutionTier('custom')
    }
    const modelTag = a.tags.find((t) => t.startsWith('model:'))
    if (modelTag) {
      const m = modelTag.slice('model:'.length) as ImageModelId
      if (models.some((item) => item.id === m)) setModelId(m)
    }
  }

  const mpText = ((alignDim32(width) * alignDim32(height)) / 1_000_000).toFixed(2)
  const modelTagOnPreview = previewAsset?.tags.find((t) => t.startsWith('model:'))?.slice(6) || ''

  return (
    <main className="image-studio-main" data-testid="region-image-studio">
      {/* Left Column: Model Selector, Resolution, Aspect Ratio & Controls */}
      <aside className="panel" data-testid="image-studio-controls">
        <div className="panel-header">
          <span className="panel-title">AI 绘图参数台</span>
          <span style={{ fontSize: 11, color: 'var(--text-1)' }}>
            {activeModel.label}
          </span>
        </div>

        <div className="panel-body">
          {/* 1. Model Selector (Dual Official Image Models + Expandable Extra) */}
          <div className="field">
            <div className="field-label">
              <span>主力生图模型 (官方开源)</span>
              <span style={{ color: activeModel.available ? 'var(--green)' : 'var(--amber)' }}>
                {activeModel.available ? '● 本地就绪' : '○ 缺少文件'}
              </span>
            </div>
            <div className="primary-model-grid" data-testid="image-model-selector">
              {models
                .filter((m) => m.id === 'ideogram_4_6' || m.id === 'h3_image')
                .map((m) => (
                  <button
                    key={m.id}
                    type="button"
                    data-testid={`image-model-card-${m.id}`}
                    className={`primary-model-card ${modelId === m.id ? 'active' : ''}`}
                    onClick={() => applyModelSelection(m.id)}
                    title={m.description}
                  >
                    <div className="model-card-top">
                      <span className="model-card-title">{m.label}</span>
                      <span className={`model-dot ${m.available ? 'ok' : 'warn'}`} />
                    </div>
                    <div className="model-card-sub">
                      <span className="quant-pill">{m.detectedQuant || 'INT8'}</span>
                      <span>{m.defaultSteps}步</span>
                    </div>
                  </button>
                ))}
            </div>

            <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginTop: 6 }}>
              <button
                type="button"
                className="btn btn-xs"
                data-testid="btn-toggle-extra-models"
                onClick={() => setShowExtraModels(!showExtraModels)}
              >
                {showExtraModels ? '▾ 收起扩展模型' : '▸ 扩展模型与自定义权重'}
              </button>
              {activeModel.repoUrl && (
                <button
                  type="button"
                  className="btn btn-xs"
                  onClick={() => window.directStudio.openPath(activeModel.repoUrl!)}
                  title={activeModel.repoUrl}
                >
                  HuggingFace 仓库 ↗
                </button>
              )}
            </div>

            {showExtraModels && (
              <div className="model-grid" style={{ marginTop: 6 }}>
                {models
                  .filter((m) => m.id !== 'ideogram_4_6' && m.id !== 'h3_image')
                  .map((m) => (
                    <button
                      key={m.id}
                      type="button"
                      data-testid={`image-model-card-${m.id}`}
                      className={`model-card ${modelId === m.id ? 'active' : ''}`}
                      onClick={() => applyModelSelection(m.id)}
                      title={m.description}
                    >
                      <div className="model-card-top">
                        <span className="model-card-title">{m.label}</span>
                        <span className={`model-dot ${m.available ? 'ok' : 'warn'}`} />
                      </div>
                      <div className="model-card-sub">
                        <span>{m.family.toUpperCase()}</span>
                        <span>{m.defaultSteps}步</span>
                      </div>
                    </button>
                  ))}
              </div>
            )}

            <div style={{ fontSize: 11, color: 'var(--text-1)', lineHeight: 1.45, marginTop: 5 }}>
              {activeModel.description}
            </div>
            {activeModel.missingFiles && activeModel.missingFiles.length > 0 && (
              <div className="missing-box" data-testid="model-missing-box">
                <div><b>缺少模型组件（请放入 TELA_MODELS / COMFYUI_MODELS）：</b></div>
                {activeModel.missingFiles.map((mf) => (
                  <div key={mf}>• {mf}</div>
                ))}
              </div>
            )}
          </div>

          {modelId === 'custom' && (
            <div className="field" style={{ padding: 8, background: 'var(--bg-2)', borderRadius: 8, border: '1px solid var(--border)' }}>
              <label className="field-label">自定义 Checkpoint 路径</label>
              {hwStatus?.discoveredCheckpoints && hwStatus.discoveredCheckpoints.length > 0 && (
                <select
                  className="select"
                  value={customCheckpoint}
                  onChange={(e) => setCustomCheckpoint(e.target.value)}
                  style={{ marginBottom: 6 }}
                >
                  <option value="">-- 从 Tela 扫描列表选取 --</option>
                  {hwStatus.discoveredCheckpoints.map((ck) => (
                    <option key={ck.path || ck.name} value={ck.path || ck.name}>
                      {ck.name} ({ck.family || 'ckpt'})
                    </option>
                  ))}
                </select>
              )}
              <div style={{ display: 'flex', gap: 6 }}>
                <input
                  className="input"
                  placeholder="输入或选择 .safetensors 权重路径"
                  value={customCheckpoint}
                  onChange={(e) => setCustomCheckpoint(e.target.value)}
                />
                <button type="button" className="btn btn-xs" onClick={() => void handlePickCustomCheckpoint()}>浏览</button>
              </div>
            </div>
          )}

          {/* 2. Resolution Tier & Aspect Ratio */}
          <div className="field">
            <div className="field-label">
              <span>分辨率档位</span>
              <span style={{ color: 'var(--text-2)' }}>{alignDim32(width)}×{alignDim32(height)} · {mpText} MP</span>
            </div>
            <div className="tier-segment" data-testid="image-resolution-tier">
              {IMAGE_RESOLUTION_TIERS.map((t) => (
                <button
                  key={t.id}
                  type="button"
                  data-testid={`res-tier-${t.id}`}
                  className={`tier-btn ${resolutionTier === t.id ? 'active' : ''}`}
                  onClick={() => applyTierAndRatio(t.id, aspectRatio)}
                  title={t.hint}
                >
                  <span>{t.label}</span>
                </button>
              ))}
              <button
                type="button"
                data-testid="res-tier-custom"
                className={`tier-btn ${resolutionTier === 'custom' ? 'active' : ''}`}
                onClick={() => setResolutionTier('custom')}
              >
                自定义
              </button>
            </div>
          </div>

          <div className="field">
            <label className="field-label">宽高比</label>
            <div className="ratio-grid" data-testid="image-aspect-ratio">
              {IMAGE_ASPECT_RATIOS.map((r) => {
                const maxSide = 14
                const scale = r.rw >= r.rh ? maxSide / r.rw : maxSide / r.rh
                const boxW = Math.max(5, Math.round(r.rw * scale))
                const boxH = Math.max(5, Math.round(r.rh * scale))
                return (
                  <button
                    key={r.id}
                    type="button"
                    data-testid={`ratio-${r.id.replace(':', '-')}`}
                    className={`ratio-btn ${aspectRatio === r.id && resolutionTier !== 'custom' ? 'active' : aspectRatio === r.id ? 'soft' : ''}`}
                    onClick={() => applyTierAndRatio(resolutionTier === 'custom' ? '1k' : resolutionTier, r.id)}
                  >
                    <span className="ratio-glyph" style={{ width: boxW, height: boxH }} />
                    <span>{r.label}</span>
                  </button>
                )
              })}
            </div>
          </div>

          <div className="dim-row">
            <div className="dim-input-wrap">
              <span style={{ color: 'var(--text-2)', fontSize: 11 }}>W</span>
              <input
                type="number"
                className="input"
                data-testid="image-width-input"
                step={32}
                min={64}
                max={4096}
                value={width}
                onChange={(e) => {
                  setResolutionTier('custom')
                  setWidth(Number(e.target.value) || 1024)
                }}
                onBlur={() => setWidth(alignDim32(width))}
              />
            </div>
            <button
              type="button"
              className="btn btn-xs"
              data-testid="btn-swap-dims"
              onClick={swapDimensions}
              title="互换宽高（横竖屏快速翻转）"
            >
              ⇄
            </button>
            <div className="dim-input-wrap">
              <span style={{ color: 'var(--text-2)', fontSize: 11 }}>H</span>
              <input
                type="number"
                className="input"
                data-testid="image-height-input"
                step={32}
                min={64}
                max={4096}
                value={height}
                onChange={(e) => {
                  setResolutionTier('custom')
                  setHeight(Number(e.target.value) || 1024)
                }}
                onBlur={() => setHeight(alignDim32(height))}
              />
            </div>
          </div>

          {resolutionTier === '2k' && (modelId === 'fasth3_omniref_still' || modelId === 'h3_fl2va_still' || modelId === 'h3_ref2va_still') && (
            <div style={{ fontSize: 11, color: 'var(--amber)', marginBottom: 8, lineHeight: 1.4 }}>
              💡 提示：视频同源静帧推荐先 1K 出图再配链式超分，结构更稳且速度更快。
            </div>
          )}

          {/* 3. Asset Metadata */}
          <div className="grid-2">
            <div className="field">
              <label className="field-label">三卡归类</label>
              <select className="select" value={kind} onChange={(e) => setKind(e.target.value as 'character' | 'prop' | 'scene')}>
                <option value="character">角色卡</option>
                <option value="prop">道具卡</option>
                <option value="scene">场景空镜</option>
              </select>
            </div>
            <div className="field">
              <label className="field-label">资产名称</label>
              <input className="input" value={name} onChange={(e) => setName(e.target.value)} />
            </div>
          </div>

          {/* 4. Prompt & Sunlit Quick Chips */}
          <div className="field">
            <div className="field-label">
              <span>生图提示词</span>
              <span style={{ color: 'var(--text-2)' }}>阳光开朗基准</span>
            </div>
            <textarea
              className="textarea"
              data-testid="image-studio-prompt"
              value={prompt}
              onChange={(e) => setPrompt(e.target.value)}
              placeholder="描述主体、动作、自然光线与镜头质感..."
            />
            <div style={{ display: 'flex', flexWrap: 'wrap', gap: 4, marginTop: 4 }}>
              {PROMPT_PRESETS.map((p) => (
                <button
                  key={p.label}
                  type="button"
                  className="btn btn-xs"
                  onClick={() => {
                    setKind(p.kind)
                    setPrompt(p.prompt)
                  }}
                >
                  {p.label}
                </button>
              ))}
            </div>
          </div>

          {/* 5. Sampling & LoRA */}
          <div className="grid-3">
            <div className="field">
              <label className="field-label">步数 Steps</label>
              <input type="number" className="input" min={1} max={50} value={steps} onChange={(e) => setSteps(Math.max(1, Math.min(50, Number(e.target.value) || 8)))} />
            </div>
            <div className="field">
              <label className="field-label">采样器</label>
              <select className="select" value={sampler} onChange={(e) => setSampler(e.target.value)}>
                <option value="euler">euler</option>
                <option value="dpmpp_2m">dpmpp_2m</option>
                <option value="heun">heun</option>
                <option value="lcm">lcm</option>
              </select>
            </div>
            <div className="field">
              <label className="field-label">CFG</label>
              <input type="number" className="input" step={0.5} min={1} max={10} value={cfg} onChange={(e) => setCfg(Math.max(1, Number(e.target.value) || 1))} />
            </div>
          </div>

          <div className="grid-2">
            <div className="field">
              <label className="field-label">
                <span>Seed</span>
                <button type="button" className="btn btn-xs" onClick={() => setSeed(Math.floor(Math.random() * 90000000) + 10000000)}>🎲 随机</button>
              </label>
              <input type="number" className="input" value={seed} onChange={(e) => setSeed(Number(e.target.value) || 20261216)} />
            </div>
            <div className="field">
              <label className="field-label">后置链式超分</label>
              <select className="select" value={upscaler} onChange={(e) => setUpscaler(e.target.value as 'none' | 'relayvsr_x2' | 'seedvr2_7b')}>
                <option value="none">不超分（直出）</option>
                <option value="relayvsr_x2">RelayVSR 2× 极速</option>
                <option value="seedvr2_7b">SeedVR2 7B 精修</option>
              </select>
            </div>
          </div>

          <div className="field">
            <div className="field-label">
              <span>LoRA 挂载与权重 ({loraStrength.toFixed(2)})</span>
              {modelId === 'ideogram_4_6' && !loraPath && (
                <label style={{ display: 'inline-flex', alignItems: 'center', gap: 4, cursor: 'pointer' }}>
                  <input type="checkbox" checked={useSkinLora} onChange={(e) => setUseSkinLora(e.target.checked)} />
                  <span>Skin LoRA (:fold)</span>
                </label>
              )}
            </div>
            <div style={{ display: 'flex', gap: 6, marginBottom: 4 }}>
              <select className="select" value={loraPath} onChange={(e) => setLoraPath(e.target.value)}>
                <option value="">-- 默认 / 不外挂额外 LoRA --</option>
                {(hwStatus?.discoveredLoras || []).map((lr) => (
                  <option key={lr.path} value={lr.path}>{lr.name}</option>
                ))}
              </select>
              <button type="button" className="btn btn-xs" onClick={() => void handlePickLora()}>文件</button>
            </div>
            <input
              type="range"
              min={0.1}
              max={1.5}
              step={0.05}
              value={loraStrength}
              onChange={(e) => setLoraStrength(Number(e.target.value))}
              style={{ width: '100%' }}
            />
          </div>

          {/* 6. Reference Assets (Optional up to 4) */}
          {imageAssets.length > 0 && (
            <div className="field">
              <div className="field-label">
                <span>参考图融合 (--ref, 最多4张)</span>
                <span style={{ color: 'var(--text-2)' }}>已选 {refAssetIds.length}/4</span>
              </div>
              <div style={{ display: 'flex', flexWrap: 'wrap', gap: 4 }}>
                {imageAssets.slice(0, 8).map((a) => {
                  const selected = refAssetIds.includes(a.id)
                  return (
                    <button
                      key={a.id}
                      type="button"
                      className={`btn btn-xs ${selected ? 'btn-accent' : ''}`}
                      onClick={() => toggleRefAsset(a.id)}
                      title={a.name}
                    >
                      {selected ? '✓ ' : '+ '}{a.name.slice(0, 12)}
                    </button>
                  )
                })}
              </div>
            </div>
          )}
        </div>

        <div style={{ padding: '10px 12px', borderTop: '1px solid var(--border)', background: 'var(--bg-1)' }}>
          <button
            type="button"
            className="btn btn-accent"
            data-testid="btn-image-studio-generate"
            style={{ width: '100%', padding: '8px 12px', fontSize: 13 }}
            disabled={busy || generating || !prompt.trim() || (modelId === 'custom' && !customCheckpoint.trim())}
            onClick={() => void handleGenerate()}
          >
            {generating ? '⏳ Tela 渲染出图中，请稍候...' : `✨ 立即生成图片 (${alignDim32(width)}×${alignDim32(height)})`}
          </button>
        </div>
      </aside>

      {/* Center Column: High-Res Darkroom Canvas & Production Handoff */}
      <section className="monitor-stage" data-testid="image-studio-canvas">
        <div className="panel-header" style={{ background: 'var(--bg-1)' }}>
          <div style={{ display: 'flex', alignItems: 'center', gap: 8, minWidth: 0 }}>
            <span className="panel-title">
              {previewAsset ? previewAsset.name : 'AI 绘图高清预览台'}
            </span>
            {previewAsset && (
              <span style={{ color: 'var(--text-1)', fontSize: 11 }}>
                {previewAsset.width}×{previewAsset.height}
                {modelTagOnPreview ? ` · ${modelTagOnPreview}` : ''}
                {lastMeta && lastMeta.wallSec > 0 ? ` · ${lastMeta.wallSec.toFixed(2)}s` : ''}
                {lastMeta?.peakVram ? ` · ${lastMeta.peakVram}` : ''}
              </span>
            )}
          </div>
          <div style={{ display: 'flex', gap: 5 }}>
            {previewAsset && (
              <>
                <button className="btn btn-xs" onClick={() => setZoomActual(!zoomActual)}>
                  {zoomActual ? '适应画布' : '1:1 像素'}
                </button>
                <button className="btn btn-xs" onClick={() => void onUpscaleAsset(previewAsset, 'relayvsr_x2')} disabled={busy || generating}>
                  🔍 RelayVSR 2×
                </button>
                <button className="btn btn-xs" onClick={() => void onUpscaleAsset(previewAsset, 'seedvr2_7b')} disabled={busy || generating}>
                  💎 SeedVR2 7B
                </button>
                <button className="btn btn-xs" onClick={() => void onBakeRefMod(previewAsset)} disabled={busy || generating}>
                  🧬 烘焙 RefMod
                </button>
                <button className="btn btn-xs" onClick={() => onOpenFolder(previewAsset.filePath)}>
                  📂 定位文件
                </button>
              </>
            )}
          </div>
        </div>

        <div className="monitor-viewport" style={{ overflow: zoomActual ? 'auto' : 'hidden' }}>
          {!previewAsset ? (
            <div style={{ textAlign: 'center', color: 'var(--text-2)', lineHeight: 1.9 }}>
              <div style={{ fontSize: 15, fontWeight: 700, color: 'var(--text-1)' }}>选择模型、分辨率与宽高比即可一键生成</div>
              <div>支持 Ideogram 4.6 dev、MiniMax H3 Image、FastH3 OmniRef 8-Step 与自定义本地权重</div>
            </div>
          ) : (
            <img
              key={previewAsset.filePath}
              src={buildMediaUrl(previewAsset.filePath)}
              alt={previewAsset.name}
              className="monitor-media"
              style={zoomActual ? { maxWidth: 'none', maxHeight: 'none' } : undefined}
            />
          )}
        </div>

        <div className="monitor-bar">
          <div style={{ display: 'flex', gap: 6, alignItems: 'center', flexWrap: 'wrap' }}>
            {previewAsset && (
              <>
                <button
                  className="btn btn-xs"
                  disabled={busy || generating || !hasSelectedShot}
                  onClick={() => void onBindAsFirstFrame(previewAsset)}
                >
                  📌 设为当前镜头首帧
                </button>
                <button
                  className="btn btn-xs btn-purple"
                  disabled={busy || generating}
                  onClick={() => void onCreateShotFromImage(previewAsset)}
                >
                  🎬 新建 I2VA 视频镜头并切回制片 →
                </button>
              </>
            )}
          </div>
          <span style={{ color: 'var(--text-2)', fontSize: 11, maxWidth: 420, overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
            {previewAsset?.prompt || '生成后自动注册进三卡资产库，可无缝衔接视频镜头'}
          </span>
        </div>
      </section>

      {/* Right Column: Generated Image Gallery */}
      <aside className="panel" data-testid="image-studio-gallery">
        <div className="panel-header">
          <span className="panel-title">图片画廊 ({imageAssets.length})</span>
        </div>
        <div className="panel-body">
          {imageAssets.length === 0 ? (
            <div style={{ color: 'var(--text-2)', textAlign: 'center', marginTop: 32, lineHeight: 1.7 }}>
              暂无图片资产<br />点击左下角生成首张图片
            </div>
          ) : (
            <div style={{ display: 'flex', flexDirection: 'column', gap: 8 }}>
              {imageAssets.map((a) => {
                const mTag = a.tags.find((t) => t.startsWith('model:'))?.slice(6)
                return (
                  <div
                    key={a.id}
                    className={`asset-card ${previewAsset?.id === a.id ? 'active' : ''}`}
                    onClick={() => onSelectAsset(a.id)}
                  >
                    <div className="asset-thumb">
                      <img src={buildMediaUrl(a.filePath)} alt={a.name} loading="lazy" />
                      <span className="asset-badge">{a.width}×{a.height}</span>
                    </div>
                    <div className="asset-meta">
                      <div className="asset-name" title={a.name}>{a.name}</div>
                      {mTag && <div style={{ fontSize: 10, color: 'var(--text-1)' }}>{mTag}</div>}
                      <div className="asset-actions" onClick={(e) => e.stopPropagation()}>
                        <button className="btn btn-xs" onClick={() => reuseFromAsset(a)}>复用参数</button>
                        <button className="btn btn-xs" onClick={() => onDeleteAsset(a.id)} disabled={busy}>删</button>
                      </div>
                    </div>
                  </div>
                )
              })}
            </div>
          )}
        </div>
      </aside>
    </main>
  )
}
