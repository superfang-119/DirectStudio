// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useEffect, useMemo, useRef, useState } from 'react'
import { appendPresetSnippet } from '@shared/directorPresets'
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
  type ImageTaskMode,
  type LivePreviewState,
  type PreviewConfig,
  type StudioAsset,
  type TelaHardwareStatus,
  type UpscalerEngineId
} from '@shared/studioTypes'
import { DirectorPresetDrawer } from './DirectorPresetDrawer'

interface ImageStudioViewProps {
  assets: StudioAsset[]
  selectedAssetId: string
  hasSelectedShot: boolean
  busy: boolean
  hwStatus: TelaHardwareStatus | null
  previewConfig?: PreviewConfig | null
  livePreview?: LivePreviewState | null
  onUpdatePreviewConfig: (patch: { previewMode?: 'off' | 'auto' | 'on'; previewProto?: 'kitty' | 'auto' | 'off'; previewScale?: number }) => Promise<void>
  onInspectKittyPreview: (asset: StudioAsset) => Promise<void>
  onSelectAsset: (assetId: string) => void
  onImportLocalImage: (kind: 'character' | 'prop' | 'scene') => Promise<StudioAsset | null>
  onGenerateImage: (params: {
    kind: 'character' | 'prop' | 'scene'
    name: string
    prompt: string
    task?: ImageTaskMode
    sourceAssetId?: string
    maskImagePath?: string
    denoise?: number
    snapback?: boolean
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
    upscaler: 'none' | UpscalerEngineId
    refAssetIds: string[]
  }) => Promise<{ assetId: string; wallSec?: number; peakVram?: string; model?: string; task?: string } | null>
  onUpscaleAsset: (asset: StudioAsset, engine: UpscalerEngineId) => Promise<void>
  onOpenUpscaleWithAsset?: (asset: StudioAsset) => void
  onBakeRefMod: (asset: StudioAsset) => Promise<void>
  onBindAsFirstFrame: (asset: StudioAsset) => Promise<void>
  onCreateShotFromImage: (asset: StudioAsset) => Promise<void>
  onOpenFolder: (filePath: string) => void
  onDeleteAsset: (assetId: string) => void
}

const T2I_PRESETS: Array<{ label: string; kind: 'character' | 'prop' | 'scene'; prompt: string }> = [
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

const EDIT_PRESETS: Array<{ label: string; prompt: string }> = [
  {
    label: '🕶 加琥珀太阳镜',
    prompt: 'Add stylish warm amber round sunglasses, keep her exact face, smile, hair, clothing and bright sunlit background unchanged.'
  },
  {
    label: '👕 换浅蓝牛仔夹克',
    prompt: 'Change the shirt to a light sky-blue washed denim jacket, keep the subject identity, pose and sunlit background unchanged.'
  },
  {
    label: '🌅 换暖金日落光影',
    prompt: 'Transform the lighting into golden hour warm sunset rim light while preserving the subject face, structure and composition.'
  },
  {
    label: '🧹 净化杂乱背景',
    prompt: 'Replace the cluttered background with a clean bright sunlit minimalist architectural terrace, keeping the main subject sharp and identical.'
  },
  {
    label: '🎨 转细腻水彩插画',
    prompt: 'Restyle the entire scene into bright delicate watercolor illustration with crisp ink linework while keeping original composition.'
  }
]

export const ImageStudioView: React.FC<ImageStudioViewProps> = ({
  assets,
  selectedAssetId,
  hasSelectedShot,
  busy,
  hwStatus,
  previewConfig,
  livePreview,
  onUpdatePreviewConfig,
  onInspectKittyPreview,
  onSelectAsset,
  onImportLocalImage,
  onGenerateImage,
  onUpscaleAsset,
  onOpenUpscaleWithAsset,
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

  const [taskTab, setTaskTab] = useState<'t2i' | 'edit'>('t2i')
  const [editSubMode, setEditSubMode] = useState<'edit' | 'inpaint'>('edit')
  const [editSourceId, setEditSourceId] = useState('')
  const [snapback, setSnapback] = useState(true)
  const [denoise, setDenoise] = useState(0.85)
  const [brushSize, setBrushSize] = useState(36)
  const [hasMaskStrokes, setHasMaskStrokes] = useState(false)
  const [lastEditSourcePath, setLastEditSourcePath] = useState('')
  const [compareOriginal, setCompareOriginal] = useState(false)
  const [comparePct, setComparePct] = useState(50)

  const [modelId, setModelId] = useState<ImageModelId>('ideogram_4_6')
  const [customCheckpoint, setCustomCheckpoint] = useState('')
  const [showExtraModels, setShowExtraModels] = useState(false)
  const [resolutionTier, setResolutionTier] = useState<ImageResolutionTier>('1k')
  const [aspectRatio, setAspectRatio] = useState<ImageAspectRatio>('1:1')
  const [width, setWidth] = useState(1024)
  const [height, setHeight] = useState(1024)

  const [kind, setKind] = useState<'character' | 'prop' | 'scene'>('character')
  const [name, setName] = useState('Sunlit_Hero')
  const [prompt, setPrompt] = useState(T2I_PRESETS[0].prompt)

  const [steps, setSteps] = useState(8)
  const [seed, setSeed] = useState(20261216)
  const [sampler, setSampler] = useState('euler')
  const [cfg, setCfg] = useState(1.0)
  const [useSkinLora, setUseSkinLora] = useState(true)
  const [loraPath, setLoraPath] = useState('')
  const [loraStrength, setLoraStrength] = useState(0.75)
  const [upscaler, setUpscaler] = useState<'none' | UpscalerEngineId>('none')
  const [refAssetIds, setRefAssetIds] = useState<string[]>([])

  const [generating, setGenerating] = useState(false)
  const [zoomActual, setZoomActual] = useState(false)
  const [lastMeta, setLastMeta] = useState<{ model: string; wallSec: number; peakVram: string; task?: string } | null>(null)

  const maskCanvasRef = useRef<HTMLCanvasElement | null>(null)
  const drawingRef = useRef(false)
  const maskHistoryRef = useRef<ImageData[]>([])

  const activeModel = models.find((m) => m.id === modelId) || models[0]
  const previewAsset = imageAssets.find((a) => a.id === selectedAssetId) || imageAssets[0] || null
  const editSourceAsset = imageAssets.find((a) => a.id === editSourceId) || previewAsset

  const clearMaskCanvas = () => {
    const cv = maskCanvasRef.current
    if (cv) {
      const ctx = cv.getContext('2d')
      ctx?.clearRect(0, 0, cv.width, cv.height)
    }
    maskHistoryRef.current = []
    setHasMaskStrokes(false)
  }

  const undoMaskStroke = () => {
    const cv = maskCanvasRef.current
    if (!cv) return
    const ctx = cv.getContext('2d')
    if (!ctx) return
    maskHistoryRef.current.pop()
    if (maskHistoryRef.current.length === 0) {
      ctx.clearRect(0, 0, cv.width, cv.height)
      setHasMaskStrokes(false)
    } else {
      ctx.putImageData(maskHistoryRef.current[maskHistoryRef.current.length - 1], 0, 0)
      setHasMaskStrokes(true)
    }
  }

  useEffect(() => {
    clearMaskCanvas()
  }, [editSourceAsset?.id, editSubMode, taskTab])

  const switchTaskTab = (next: 't2i' | 'edit') => {
    setTaskTab(next)
    setCompareOriginal(false)
    if (next === 'edit') {
      if (!editSourceId && previewAsset) {
        setEditSourceId(previewAsset.id)
      }
      if (editSourceAsset && editSourceAsset.width > 0 && editSourceAsset.height > 0) {
        setWidth(alignDim32(editSourceAsset.width))
        setHeight(alignDim32(editSourceAsset.height))
        setResolutionTier('custom')
      }
      if (prompt === T2I_PRESETS[0].prompt) {
        setPrompt(EDIT_PRESETS[0].prompt)
      }
      setName(`${(editSourceAsset?.name || 'Image').replace(/_edit$/i, '')}_edit`)
    } else if (prompt === EDIT_PRESETS[0].prompt) {
      setPrompt(T2I_PRESETS[0].prompt)
      setName('Sunlit_Hero')
    }
  }

  const startEditWithAsset = (a: StudioAsset) => {
    setEditSourceId(a.id)
    onSelectAsset(a.id)
    setTaskTab('edit')
    setCompareOriginal(false)
    if (a.width > 0 && a.height > 0) {
      setWidth(alignDim32(a.width))
      setHeight(alignDim32(a.height))
      setResolutionTier('custom')
    }
    setName(`${a.name}_edit`)
    if (T2I_PRESETS.some((p) => p.prompt === prompt)) {
      setPrompt(EDIT_PRESETS[0].prompt)
    }
  }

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

  const exportMaskDataUrl = (): string | null => {
    const srcCv = maskCanvasRef.current
    if (!srcCv || !hasMaskStrokes) return null
    const srcCtx = srcCv.getContext('2d')
    if (!srcCtx) return null
    const srcImg = srcCtx.getImageData(0, 0, srcCv.width, srcCv.height)
    const outCv = document.createElement('canvas')
    outCv.width = srcCv.width
    outCv.height = srcCv.height
    const outCtx = outCv.getContext('2d')
    if (!outCtx) return null
    const binImg = outCtx.createImageData(outCv.width, outCv.height)
    const s = srcImg.data
    const d = binImg.data
    for (let i = 0; i < s.length; i += 4) {
      const val = s[i + 3] > 10 ? 255 : 0
      d[i] = val
      d[i + 1] = val
      d[i + 2] = val
      d[i + 3] = 255
    }
    outCtx.putImageData(binImg, 0, 0)
    return outCv.toDataURL('image/png')
  }

  const drawBrushAt = (e: React.PointerEvent<HTMLCanvasElement>, isStart = false) => {
    const cv = maskCanvasRef.current
    if (!cv) return
    const ctx = cv.getContext('2d')
    if (!ctx) return
    const rect = cv.getBoundingClientRect()
    if (rect.width <= 0 || rect.height <= 0) return
    const x = ((e.clientX - rect.left) / rect.width) * cv.width
    const y = ((e.clientY - rect.top) / rect.height) * cv.height
    const radius = Math.max(4, (brushSize * cv.width) / rect.width / 2)

    ctx.fillStyle = 'rgba(255, 74, 28, 0.58)'
    ctx.strokeStyle = 'rgba(255, 74, 28, 0.58)'
    ctx.lineWidth = radius * 2
    ctx.lineCap = 'round'
    ctx.lineJoin = 'round'
    if (isStart) {
      ctx.beginPath()
      ctx.arc(x, y, radius, 0, Math.PI * 2)
      ctx.fill()
      ctx.beginPath()
      ctx.moveTo(x, y)
    } else {
      ctx.lineTo(x, y)
      ctx.stroke()
      ctx.beginPath()
      ctx.moveTo(x, y)
    }
    setHasMaskStrokes(true)
  }

  const handleGenerate = async () => {
    if (!prompt.trim()) return
    if (taskTab === 'edit' && !editSourceAsset) return
    setGenerating(true)
    try {
      const w = alignDim32(width)
      const h = alignDim32(height)
      setWidth(w)
      setHeight(h)

      let maskPath: string | undefined
      const effectiveTask: ImageTaskMode = taskTab === 't2i' ? 't2i' : editSubMode
      if (effectiveTask === 'inpaint' && hasMaskStrokes) {
        const dataUrl = exportMaskDataUrl()
        if (dataUrl) {
          const saved = await window.directStudio.saveTempMask(dataUrl)
          if (saved) maskPath = saved
        }
      }

      const res = await onGenerateImage({
        kind,
        name: name.trim() || `${modelId}_${effectiveTask}`,
        prompt,
        task: effectiveTask,
        sourceAssetId: taskTab === 'edit' ? editSourceAsset?.id : undefined,
        maskImagePath: maskPath,
        denoise: effectiveTask === 'inpaint' ? denoise : undefined,
        snapback: taskTab === 'edit' ? snapback : undefined,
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
        if (taskTab === 'edit' && editSourceAsset?.filePath) {
          setLastEditSourcePath(editSourceAsset.filePath)
          setCompareOriginal(true)
        } else {
          setLastEditSourcePath('')
          setCompareOriginal(false)
        }
        onSelectAsset(res.assetId)
        setLastMeta({
          model: res.model || modelId,
          wallSec: res.wallSec || 0,
          peakVram: res.peakVram || '',
          task: res.task || effectiveTask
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
  const taskTagOnPreview = previewAsset?.tags.find((t) => t.startsWith('task:'))?.slice(5) || ''
  const isInpaintPainting = taskTab === 'edit' && editSubMode === 'inpaint' && Boolean(editSourceAsset)
  const isIdeogramSelected = modelId === 'ideogram_4_6' || (modelId === 'custom' && customCheckpoint.toLowerCase().includes('ideogram'))

  return (
    <main className="image-studio-main" data-testid="region-image-studio">
      {/* Left Column: Task Mode (T2I vs Image Edit), Model Selector, Resolution, Aspect Ratio & Controls */}
      <aside className="panel" data-testid="image-studio-controls">
        <div className="panel-header">
          <span className="panel-title">AI 绘图参数台</span>
          <span style={{ fontSize: 11, color: 'var(--text-1)' }}>
            {activeModel.label}
          </span>
        </div>

        <div className="panel-body">
          {/* 0. Task Mode Switch: Text-to-Image vs Image Editing */}
          <div className="task-switch" data-testid="image-task-switch">
            <button
              type="button"
              data-testid="image-task-t2i"
              className={`task-switch-btn ${taskTab === 't2i' ? 'active' : ''}`}
              onClick={() => switchTaskTab('t2i')}
            >
              ✨ 文生图
            </button>
            <button
              type="button"
              data-testid="image-task-edit"
              className={`task-switch-btn ${taskTab === 'edit' ? 'active' : ''}`}
              onClick={() => switchTaskTab('edit')}
            >
              🖌 图片编辑
            </button>
          </div>

          {/* 0b. Image Edit Source & Submode Controls */}
          {taskTab === 'edit' && (
            <div className="edit-box" data-testid="edit-controls-panel">
              <div className="field-label" style={{ marginBottom: 6 }}>
                <span>待编辑原图</span>
                <div style={{ display: 'flex', gap: 4 }}>
                  <button
                    type="button"
                    className="btn btn-xs"
                    onClick={async () => {
                      const imp = await onImportLocalImage(kind)
                      if (imp) startEditWithAsset(imp)
                    }}
                  >
                    📂 导入本地图
                  </button>
                  {editSourceAsset && editSourceAsset.width > 0 && (
                    <button
                      type="button"
                      className="btn btn-xs"
                      onClick={() => {
                        setWidth(alignDim32(editSourceAsset.width))
                        setHeight(alignDim32(editSourceAsset.height))
                        setResolutionTier('custom')
                      }}
                    >
                      📐 同原图尺寸
                    </button>
                  )}
                </div>
              </div>

              {editSourceAsset ? (
                <div className="edit-source-row">
                  <img
                    className="edit-source-thumb"
                    src={buildMediaUrl(editSourceAsset.filePath)}
                    alt={editSourceAsset.name}
                  />
                  <div style={{ minWidth: 0, flex: 1 }}>
                    <select
                      className="select"
                      data-testid="edit-source-select"
                      value={editSourceAsset.id}
                      onChange={(e) => {
                        const found = imageAssets.find((x) => x.id === e.target.value)
                        if (found) startEditWithAsset(found)
                      }}
                      style={{ marginBottom: 4 }}
                    >
                      {imageAssets.map((a) => (
                        <option key={a.id} value={a.id}>
                          {a.name} ({a.width}×{a.height})
                        </option>
                      ))}
                    </select>
                    <div style={{ fontSize: 10, color: 'var(--text-1)' }}>
                      尺寸：{editSourceAsset.width}×{editSourceAsset.height}
                    </div>
                  </div>
                </div>
              ) : (
                <div style={{ fontSize: 11, color: 'var(--amber)', marginBottom: 6 }}>
                  当前无图片资产，请先点右上「导入本地图」或先在文生图生成一张底图。
                </div>
              )}

              <div className="grid-2" style={{ marginBottom: 6 }}>
                <button
                  type="button"
                  data-testid="edit-submode-instruction"
                  className={`tier-btn ${editSubMode === 'edit' ? 'active' : ''}`}
                  onClick={() => setEditSubMode('edit')}
                >
                  指令编辑 (推荐)
                </button>
                <button
                  type="button"
                  data-testid="edit-submode-inpaint"
                  className={`tier-btn ${editSubMode === 'inpaint' ? 'active' : ''}`}
                  onClick={() => setEditSubMode('inpaint')}
                >
                  局部蒙版 / 重绘
                </button>
              </div>

              {editSubMode === 'edit' && isIdeogramSelected && (
                <label style={{ display: 'flex', alignItems: 'center', gap: 6, fontSize: 11, color: 'var(--text-1)', cursor: 'pointer' }}>
                  <input
                    type="checkbox"
                    data-testid="toggle-snapback"
                    checked={snapback}
                    onChange={(e) => setSnapback(e.target.checked)}
                  />
                  <span>开启 Ideogram Snapback（锁定未编辑像素零漂移）</span>
                </label>
              )}

              {editSubMode === 'inpaint' && (
                <div style={{ display: 'flex', flexDirection: 'column', gap: 6 }}>
                  {isIdeogramSelected && (
                    <div style={{ fontSize: 11, color: 'var(--amber)', lineHeight: 1.4 }}>
                      ⚠ Ideogram 4.6 dev 仅支持指令式编辑（不支持蒙版重绘）；如需涂抹重绘请切换为 MiniMax-H3-Image：
                      <button
                        type="button"
                        className="btn btn-xs btn-accent"
                        style={{ marginLeft: 6 }}
                        onClick={() => applyModelSelection('h3_image')}
                      >
                        切至 MiniMax-H3-Image
                      </button>
                    </div>
                  )}
                  <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', fontSize: 11 }}>
                    <span>重绘强度 Denoise: <b>{denoise.toFixed(2)}</b></span>
                    <input
                      type="range"
                      data-testid="input-denoise"
                      min={0.2}
                      max={1.0}
                      step={0.05}
                      value={denoise}
                      onChange={(e) => setDenoise(Number(e.target.value))}
                      style={{ width: 130 }}
                    />
                  </div>
                  <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 6, fontSize: 11 }}>
                    <span>画笔 {brushSize}px</span>
                    <input
                      type="range"
                      min={10}
                      max={96}
                      step={2}
                      value={brushSize}
                      onChange={(e) => setBrushSize(Number(e.target.value))}
                      style={{ width: 95 }}
                    />
                    <button type="button" className="btn btn-xs" onClick={undoMaskStroke} disabled={!hasMaskStrokes}>撤销笔画</button>
                    <button type="button" className="btn btn-xs" onClick={clearMaskCanvas} disabled={!hasMaskStrokes}>清空</button>
                  </div>
                  <div style={{ fontSize: 10, color: 'var(--text-1)' }}>
                    {hasMaskStrokes ? '✓ 已绘制局部蒙版（将在中间原图红色区域内局部重绘）' : '在中间原图拖动鼠标涂抹局部蒙版；不涂抹则进行全图风格重绘'}
                  </div>
                </div>
              )}
            </div>
          )}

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

          {/* 4. Prompt & Quick Presets */}
          <div className="field">
            <div className="field-label">
              <span>{taskTab === 'edit' ? '图片编辑指令 (Prompt)' : '文生图提示词 (Prompt)'}</span>
              <span style={{ color: 'var(--text-2)' }}>{taskTab === 'edit' ? '描述要修改与保留的细节' : '阳光开朗基准'}</span>
            </div>
            <textarea
              className="textarea"
              data-testid="image-studio-prompt"
              value={prompt}
              onChange={(e) => setPrompt(e.target.value)}
              placeholder={taskTab === 'edit' ? '例如：将衬衫换成浅蓝牛仔夹克，保持面部笑容与阳光背景不变...' : '描述主体、动作、自然光线与镜头质感...'}
            />
            <div style={{ display: 'flex', flexWrap: 'wrap', gap: 4, marginTop: 4 }}>
              {taskTab === 'edit'
                ? EDIT_PRESETS.map((p) => (
                    <button key={p.label} type="button" className="btn btn-xs" onClick={() => setPrompt(p.prompt)}>
                      {p.label}
                    </button>
                  ))
                : T2I_PRESETS.map((p) => (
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
            <div style={{ marginTop: 6 }}>
              <DirectorPresetDrawer
                testIdPrefix="img-director-presets"
                onApplySnippet={(snip) => setPrompt((prev) => appendPresetSnippet(prev, snip))}
              />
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
              <select className="select" value={upscaler} onChange={(e) => setUpscaler(e.target.value as 'none' | UpscalerEngineId)}>
                <option value="none">不超分（直出）</option>
                <option value="relayvsr_x2">RelayVSR 2× 极速</option>
                <option value="relayvsr_x4">RelayVSR 4× (4K)</option>
                <option value="seedvr2_3b">SeedVR2 3B</option>
                <option value="seedvr2_7b">SeedVR2 7B 精修</option>
                <option value="seedvr2_7b_sharp">SeedVR2 7B Sharp</option>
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

          {/* 5b. Inline Kitty Preview Control */}
          <div className="kitty-bar" data-testid="kitty-preview-bar">
            <label style={{ display: 'inline-flex', alignItems: 'center', gap: 5, cursor: 'pointer' }}>
              <input
                type="checkbox"
                data-testid="toggle-kitty-preview"
                checked={(previewConfig?.previewMode || 'on') !== 'off'}
                onChange={(e) =>
                  void onUpdatePreviewConfig({
                    previewMode: e.target.checked ? 'on' : 'off',
                    previewProto: 'kitty'
                  })
                }
              />
              <span>🐱 Inline Kitty Preview</span>
            </label>
            <select
              className="select"
              data-testid="select-kitty-scale"
              style={{ width: 82, padding: '2px 6px' }}
              value={String(previewConfig?.previewScale ?? 1)}
              onChange={(e) => void onUpdatePreviewConfig({ previewScale: Number(e.target.value) || 1 })}
              disabled={(previewConfig?.previewMode || 'on') === 'off'}
              title="Tela --preview-scale 实时预览缩放"
            >
              <option value="0.5">0.5×</option>
              <option value="1">1.0×</option>
              <option value="1.5">1.5×</option>
              <option value="2">2.0×</option>
            </select>
          </div>

          {/* 6. Reference Assets (Optional up to 4) */}
          {imageAssets.length > 0 && (
            <div className="field">
              <div className="field-label">
                <span>{taskTab === 'edit' ? '附加风格/道具参考 (--ref)' : '参考图融合 (--ref, 最多4张)'}</span>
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
            disabled={
              busy ||
              generating ||
              !prompt.trim() ||
              (taskTab === 'edit' && !editSourceAsset) ||
              (modelId === 'custom' && !customCheckpoint.trim())
            }
            onClick={() => void handleGenerate()}
          >
            {generating
              ? '⏳ Tela 渲染处理中，请稍候...'
              : taskTab === 'edit'
                ? `🖌 应用图片编辑 (${alignDim32(width)}×${alignDim32(height)})`
                : `✨ 立即生成图片 (${alignDim32(width)}×${alignDim32(height)})`}
          </button>
        </div>
      </aside>

      {/* Center Column: High-Res Darkroom Canvas, Mask Painting & Original Compare */}
      <section className="monitor-stage" data-testid="image-studio-canvas">
        <div className="panel-header" style={{ background: 'var(--bg-1)' }}>
          <div style={{ display: 'flex', alignItems: 'center', gap: 8, minWidth: 0 }}>
            <span className="panel-title">
              {isInpaintPainting
                ? `涂抹局部蒙版 · ${editSourceAsset?.name}`
                : previewAsset
                  ? previewAsset.name
                  : 'AI 绘图高清预览台'}
            </span>
            {previewAsset && !isInpaintPainting && (
              <span style={{ color: 'var(--text-1)', fontSize: 11 }}>
                {previewAsset.width}×{previewAsset.height}
                {modelTagOnPreview ? ` · ${modelTagOnPreview}` : ''}
                {taskTagOnPreview && taskTagOnPreview !== 't2i' ? ` · ${taskTagOnPreview}` : ''}
                {lastMeta && lastMeta.wallSec > 0 ? ` · ${lastMeta.wallSec.toFixed(2)}s` : ''}
                {lastMeta?.peakVram ? ` · ${lastMeta.peakVram}` : ''}
              </span>
            )}
          </div>
          <div style={{ display: 'flex', gap: 5 }}>
            {previewAsset && lastEditSourcePath && previewAsset.filePath !== lastEditSourcePath && !isInpaintPainting && (
              <button
                className={`btn btn-xs ${compareOriginal ? 'btn-accent' : ''}`}
                data-testid="btn-image-compare"
                onClick={() => setCompareOriginal(!compareOriginal)}
              >
                {compareOriginal ? '退出原图对比' : '⚖ 原图对比'}
              </button>
            )}
            {previewAsset && !isInpaintPainting && (
              <>
                <button className="btn btn-xs" onClick={() => setZoomActual(!zoomActual)}>
                  {zoomActual ? '适应画布' : '1:1 像素'}
                </button>
                <button className="btn btn-xs" onClick={() => void onUpscaleAsset(previewAsset, 'relayvsr_x2')} disabled={busy || generating}>
                  🔍 RelayVSR 2×
                </button>
                <button className="btn btn-xs" onClick={() => void onUpscaleAsset(previewAsset, 'relayvsr_x4')} disabled={busy || generating}>
                  4K RelayVSR 4×
                </button>
                <button className="btn btn-xs" onClick={() => void onUpscaleAsset(previewAsset, 'seedvr2_7b')} disabled={busy || generating}>
                  💎 SeedVR2 7B
                </button>
                {onOpenUpscaleWithAsset && (
                  <button className="btn btn-xs" onClick={() => onOpenUpscaleWithAsset(previewAsset)} disabled={busy || generating} title="送入独立超分放大工作台细调倍率与参数">
                    🔍 放大台
                  </button>
                )}
                <button className="btn btn-xs" onClick={() => void onBakeRefMod(previewAsset)} disabled={busy || generating}>
                  🧬 烘焙 RefMod
                </button>
                <button className="btn btn-xs" data-testid="btn-kitty-preview" onClick={() => void onInspectKittyPreview(previewAsset)} disabled={busy || generating} title="生成标准 inline Kitty Graphics Protocol (ESC_G...) 终端预览">
                  🐱 Kitty 预览
                </button>
                <button className="btn btn-xs" onClick={() => onOpenFolder(previewAsset.filePath)}>
                  📂 定位文件
                </button>
              </>
            )}
          </div>
        </div>

        <div className="monitor-viewport" style={{ overflow: zoomActual && !isInpaintPainting ? 'auto' : 'hidden' }}>
          {isInpaintPainting && editSourceAsset ? (
            <div className="canvas-edit-stage">
              <img
                src={buildMediaUrl(editSourceAsset.filePath)}
                alt={editSourceAsset.name}
                className="monitor-media"
                draggable={false}
              />
              <canvas
                ref={maskCanvasRef}
                data-testid="inpaint-mask-canvas"
                className="inpaint-mask-canvas"
                width={editSourceAsset.width > 0 ? editSourceAsset.width : 1024}
                height={editSourceAsset.height > 0 ? editSourceAsset.height : 1024}
                onPointerDown={(e) => {
                  drawingRef.current = true
                  e.currentTarget.setPointerCapture(e.pointerId)
                  drawBrushAt(e, true)
                }}
                onPointerMove={(e) => {
                  if (!drawingRef.current) return
                  drawBrushAt(e, false)
                }}
                onPointerUp={() => {
                  if (!drawingRef.current) return
                  drawingRef.current = false
                  const cv = maskCanvasRef.current
                  const ctx = cv?.getContext('2d')
                  if (cv && ctx) {
                    maskHistoryRef.current.push(ctx.getImageData(0, 0, cv.width, cv.height))
                  }
                }}
                onPointerLeave={() => {
                  drawingRef.current = false
                }}
              />
            </div>
          ) : !previewAsset ? (
            <div style={{ textAlign: 'center', color: 'var(--text-2)', lineHeight: 1.9 }}>
              <div style={{ fontSize: 15, fontWeight: 700, color: 'var(--text-1)' }}>支持文生图与指令/蒙版图片编辑</div>
              <div>主力搭载 Ideogram 4.6 dev 与 MiniMax-H3-Image · 支持 720p–2K 与 8 种宽高比</div>
            </div>
          ) : compareOriginal && lastEditSourcePath ? (
            <div className="split-compare" data-testid="image-split-compare">
              <div className="split-layer" style={{ aspectRatio: `${previewAsset.width || 1}/${previewAsset.height || 1}` }}>
                <img src={buildMediaUrl(previewAsset.filePath)} alt="Edited" />
                <div style={{ position: 'absolute', inset: 0, clipPath: `inset(0 ${100 - comparePct}% 0 0)` }}>
                  <img src={buildMediaUrl(lastEditSourcePath)} alt="Original" />
                </div>
                <div className="split-divider" style={{ left: `${comparePct}%` }} />
                <span className="split-tag" style={{ left: 8 }}>原图</span>
                <span className="split-tag" style={{ right: 8 }}>编辑后</span>
                <input
                  type="range"
                  min={5}
                  max={95}
                  value={comparePct}
                  onChange={(e) => setComparePct(Number(e.target.value))}
                  style={{ position: 'absolute', inset: 0, opacity: 0, cursor: 'ew-resize', width: '100%', height: '100%' }}
                  aria-label="原图与编辑对比滑块"
                />
              </div>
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
          {(generating || livePreview?.active) && (
            <div className="kitty-live-hud" data-testid="image-kitty-live-hud">
              {livePreview?.frameDataUrl && (
                <img className="kitty-live-thumb" src={livePreview.frameDataUrl} alt="Kitty Live" />
              )}
              <div style={{ minWidth: 0, flex: 1 }}>
                <div>
                  <b>🐱 Kitty Live Preview</b> · {livePreview?.stage || 'initializing'} ({livePreview?.proto || 'kitty'})
                  {livePreview?.kittyFrameCount ? ` · #${livePreview.kittyFrameCount} 帧` : ''}
                </div>
                {livePreview?.stepText && (
                  <div style={{ color: '#9aa3b2', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                    {livePreview.stepText}
                  </div>
                )}
                {livePreview?.vramText && (
                  <div style={{ color: '#9aa3b2' }}>{livePreview.vramText}</div>
                )}
              </div>
            </div>
          )}
        </div>

        <div className="monitor-bar">
          <div style={{ display: 'flex', gap: 6, alignItems: 'center', flexWrap: 'wrap' }}>
            {previewAsset && (
              <>
                <button
                  className="btn btn-xs"
                  disabled={busy || generating}
                  onClick={() => startEditWithAsset(previewAsset)}
                >
                  🖌 以此图为原图编辑
                </button>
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
          <span style={{ color: 'var(--text-2)', fontSize: 11, maxWidth: 380, overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
            {previewAsset?.prompt || '支持文生图与图片编辑，产物直接进入三卡资产库'}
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
                const tTag = a.tags.find((t) => t.startsWith('task:'))?.slice(5)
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
                      {(mTag || tTag) && (
                        <div style={{ fontSize: 10, color: 'var(--text-1)' }}>
                          {mTag}{tTag && tTag !== 't2i' ? ` · ${tTag}` : ''}
                        </div>
                      )}
                      <div className="asset-actions" onClick={(e) => e.stopPropagation()}>
                        <button className="btn btn-xs" onClick={() => startEditWithAsset(a)}>编辑</button>
                        <button className="btn btn-xs" onClick={() => reuseFromAsset(a)}>复用</button>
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
