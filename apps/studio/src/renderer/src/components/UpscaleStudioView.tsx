// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useEffect, useMemo, useState } from 'react'
import {
  buildMediaUrl,
  FALLBACK_UPSCALER_MODELS,
  isVideoPath,
  type LivePreviewState,
  type PreviewConfig,
  type StudioAsset,
  type StudioShot,
  type TelaHardwareStatus,
  type UpscalerColorFix,
  type UpscalerEngineId,
  type UpscalerModelDescriptor,
  type UpscalerQuant
} from '@shared/studioTypes'

export interface UpscaleRunRequest {
  inputPath: string
  assetId?: string
  engine: UpscalerEngineId
  scale?: number
  quant: UpscalerQuant
  colorFix?: UpscalerColorFix
  interval?: number
  detail?: number
  batch?: number
  overlap?: number
  tile?: number
  tileOverlap?: number
  noise?: number
  seed?: number
  vramBudget: string
  autoImport: boolean
}

export interface UpscaleRunResult {
  ok: boolean
  inputPath: string
  outputPath: string
  inputWidth?: number
  inputHeight?: number
  width: number
  height: number
  wallSec: number
  peakVram?: string
  engine: UpscalerEngineId
  scale: number
  isVideo: boolean
  importedAssetId?: string
  perf?: { peakVram?: string }
}

interface UpscaleStudioViewProps {
  assets: StudioAsset[]
  shots: StudioShot[]
  preselectedAssetId?: string
  busy: boolean
  hwStatus: TelaHardwareStatus | null
  previewConfig: PreviewConfig | null
  livePreview: LivePreviewState | null
  onUpdatePreviewConfig: (patch: { previewMode?: 'off' | 'auto' | 'on'; previewProto?: 'kitty' | 'auto' | 'off'; previewScale?: number }) => Promise<void>
  onRunUpscale: (req: UpscaleRunRequest) => Promise<UpscaleRunResult | null>
  onInspectKittyPath: (filePath: string, title: string) => Promise<void>
  onCreateShotFromUpscaledImage: (filePath: string, name: string, width: number, height: number) => Promise<void>
  onOpenFolder: (filePath: string) => void
}

interface UpscaleHistoryEntry {
  id: string
  title: string
  engine: UpscalerEngineId
  scale: number
  inputPath: string
  outputPath: string
  inputWidth: number
  inputHeight: number
  width: number
  height: number
  wallSec: number
  peakVram: string
  isVideo: boolean
}

export const UpscaleStudioView: React.FC<UpscaleStudioViewProps> = ({
  assets,
  shots,
  preselectedAssetId,
  busy,
  hwStatus,
  previewConfig,
  livePreview,
  onUpdatePreviewConfig,
  onRunUpscale,
  onInspectKittyPath,
  onCreateShotFromUpscaledImage,
  onOpenFolder
}) => {
  const models: UpscalerModelDescriptor[] = useMemo(() => {
    return hwStatus?.upscalerModels && hwStatus.upscalerModels.length > 0
      ? hwStatus.upscalerModels
      : FALLBACK_UPSCALER_MODELS
  }, [hwStatus])

  const mediaAssets = useMemo(
    () => [...assets].filter((a) => a.kind !== 'audio' && a.kind !== 'refmod' && Boolean(a.filePath)).reverse(),
    [assets]
  )

  const takeSources = useMemo(() => {
    const out: Array<{ key: string; label: string; path: string; width: number; height: number }> = []
    for (const s of shots) {
      const t = s.takes.find((x) => x.id === s.activeTakeId) || s.takes[s.takes.length - 1]
      if (t?.outputPath) {
        out.push({
          key: `${s.id}:${t.id}`,
          label: `${s.code} · ${s.title} (${t.width}×${t.height})`,
          path: t.outputPath,
          width: t.width,
          height: t.height
        })
      }
    }
    return out
  }, [shots])

  const [sourceMode, setSourceMode] = useState<'asset' | 'take' | 'local'>('asset')
  const [selectedAssetId, setSelectedAssetId] = useState('')
  const [selectedTakeKey, setSelectedTakeKey] = useState('')
  const [localFilePath, setLocalFilePath] = useState('')

  const [engine, setEngine] = useState<UpscalerEngineId>('relayvsr_x2')
  const [scale, setScale] = useState<number>(2)
  const [quant, setQuant] = useState<UpscalerQuant>('int8')
  const [vramBudget, setVramBudget] = useState<string>('auto')
  const [interval, setInterval] = useState<number>(15)
  const [colorFix, setColorFix] = useState<UpscalerColorFix>('lab')
  const [detail, setDetail] = useState<number>(-1)
  const [showAdvanced, setShowAdvanced] = useState(false)
  const [batch, setBatch] = useState<number>(0)
  const [overlap, setOverlap] = useState<number>(0)
  const [tile, setTile] = useState<number>(0)
  const [tileOverlap, setTileOverlap] = useState<number>(0)
  const [noise, setNoise] = useState<number>(-1)
  const [seed, setSeed] = useState<number>(0)
  const [autoImport, setAutoImport] = useState<boolean>(true)

  const [running, setRunning] = useState(false)
  const [compareMode, setCompareMode] = useState(false)
  const [splitPct, setSplitPct] = useState(50)
  const [zoomActual, setZoomActual] = useState(false)
  const [history, setHistory] = useState<UpscaleHistoryEntry[]>([])
  const [activeOutputPath, setActiveOutputPath] = useState('')

  useEffect(() => {
    if (preselectedAssetId) {
      setSourceMode('asset')
      setSelectedAssetId(preselectedAssetId)
    } else if (!selectedAssetId && mediaAssets.length > 0) {
      setSelectedAssetId(mediaAssets[0].id)
    }
  }, [preselectedAssetId, mediaAssets, selectedAssetId])

  const activeModel = models.find((m) => m.id === engine) || models[0]
  const isSeedvr2 = activeModel.family === 'seedvr2'
  const effectiveScale = isSeedvr2 ? scale : activeModel.defaultScale

  const selectedAsset = mediaAssets.find((a) => a.id === selectedAssetId) || (sourceMode === 'asset' ? mediaAssets[0] || null : null)
  const selectedTake = takeSources.find((t) => t.key === selectedTakeKey) || null

  const currentSource = useMemo(() => {
    if (sourceMode === 'local' && localFilePath) {
      const name = localFilePath.split(/[\\/]/).pop() || localFilePath
      return { path: localFilePath, name, width: 0, height: 0, assetId: undefined as string | undefined }
    }
    if (sourceMode === 'take' && selectedTake) {
      return { path: selectedTake.path, name: selectedTake.label, width: selectedTake.width, height: selectedTake.height, assetId: undefined }
    }
    if (selectedAsset) {
      return { path: selectedAsset.filePath, name: selectedAsset.name, width: selectedAsset.width, height: selectedAsset.height, assetId: selectedAsset.id }
    }
    if (takeSources.length > 0) {
      const t = takeSources[0]
      return { path: t.path, name: t.label, width: t.width, height: t.height, assetId: undefined }
    }
    return { path: '', name: '', width: 0, height: 0, assetId: undefined }
  }, [sourceMode, localFilePath, selectedTake, selectedAsset, takeSources])

  const activeResult = history.find((h) => h.outputPath === activeOutputPath) || null
  const displayOutPath = activeResult?.outputPath || ''
  const displayInPath = activeResult?.inputPath || currentSource.path
  const estWidth = currentSource.width > 0 ? Math.round(currentSource.width * effectiveScale) : 0
  const estHeight = currentSource.height > 0 ? Math.round(currentSource.height * effectiveScale) : 0

  const handleSelectEngine = (id: UpscalerEngineId) => {
    setEngine(id)
    const m = models.find((x) => x.id === id)
    if (m && !m.supportsCustomScale) {
      setScale(m.defaultScale)
    } else if (m && m.supportsCustomScale && scale === 4 && id !== 'seedvr2_3b') {
      // keep user choice or reset only if coming from fixed x4? Keep valid 2/3/4
    }
  }

  const handlePickLocalFile = async () => {
    const p = await window.directStudio.pickFile({
      title: '选择待超分放大的本地图片或视频',
      filters: [{ name: 'Media (Image & Video)', extensions: ['png', 'jpg', 'jpeg', 'webp', 'mp4', 'mov', 'mkv'] }]
    })
    if (p) {
      setLocalFilePath(p)
      setSourceMode('local')
      setActiveOutputPath('')
      setCompareMode(false)
    }
  }

  const handleRun = async () => {
    if (!currentSource.path || !activeModel.available) return
    setRunning(true)
    try {
      const res = await onRunUpscale({
        inputPath: currentSource.path,
        assetId: currentSource.assetId,
        engine,
        scale: effectiveScale,
        quant,
        colorFix: isSeedvr2 ? colorFix : undefined,
        interval: !isSeedvr2 ? interval : undefined,
        detail: detail >= 0 ? detail : undefined,
        batch: isSeedvr2 && batch > 0 ? batch : undefined,
        overlap: isSeedvr2 && overlap > 0 ? overlap : undefined,
        tile: tile > 0 ? tile : undefined,
        tileOverlap: tile > 0 && tileOverlap > 0 ? tileOverlap : undefined,
        noise: isSeedvr2 && noise >= 0 ? noise : undefined,
        seed: seed > 0 ? seed : undefined,
        vramBudget,
        autoImport
      })
      if (res?.ok && res.outputPath) {
        const entry: UpscaleHistoryEntry = {
          id: `${Date.now()}`,
          title: `${currentSource.name || 'Upscale'} · ${activeModel.label}`,
          engine,
          scale: res.scale || effectiveScale,
          inputPath: res.inputPath || currentSource.path,
          outputPath: res.outputPath,
          inputWidth: res.inputWidth || currentSource.width,
          inputHeight: res.inputHeight || currentSource.height,
          width: res.width,
          height: res.height,
          wallSec: res.wallSec,
          peakVram: res.perf?.peakVram || res.peakVram || '',
          isVideo: res.isVideo || isVideoPath(res.outputPath)
        }
        setHistory((prev) => [entry, ...prev])
        setActiveOutputPath(res.outputPath)
        setCompareMode(true)
      }
    } finally {
      setRunning(false)
    }
  }

  const upscaledGalleryAssets = useMemo(
    () => [...assets].filter((a) => a.tags.includes('upscaled')).reverse(),
    [assets]
  )

  const relayModels = models.filter((m) => m.family === 'relayvsr')
  const seedvrModels = models.filter((m) => m.family === 'seedvr2')

  const renderMediaElement = (filePath: string, actualSize = false) => {
    const url = buildMediaUrl(filePath)
    if (!url) return null
    if (isVideoPath(filePath)) {
      return <video key={url} src={url} className="monitor-media" controls loop playsInline />
    }
    return (
      <img
        key={url}
        src={url}
        alt="Upscale Preview"
        className="monitor-media"
        style={actualSize ? { maxWidth: 'none', maxHeight: 'none' } : undefined}
      />
    )
  }

  return (
    <main className="image-studio-main" data-testid="region-upscale-studio">
      {/* Left Column: Source, 5 Engine Cards, Scale & Engine Options */}
      <aside className="panel">
        <div className="panel-header">
          <span className="panel-title">🔍 2D / 3D 超分放大台</span>
          <span style={{ color: 'var(--text-2)', fontSize: 11 }}>RelayVSR &amp; SeedVR2</span>
        </div>

        <div className="panel-body">
          {/* 1. Source Selection */}
          <div className="edit-box">
            <div className="field-label" style={{ marginBottom: 6 }}>
              <span>输入素材源（图片 / 视频通用）</span>
              <button
                type="button"
                className="btn btn-xs btn-accent"
                data-testid="btn-upscale-pick-local"
                onClick={() => void handlePickLocalFile()}
              >
                📂 本地文件
              </button>
            </div>

            {currentSource.path && (
              <div className="edit-source-row">
                {isVideoPath(currentSource.path) ? (
                  <video className="edit-source-thumb" src={buildMediaUrl(currentSource.path)} muted />
                ) : (
                  <img className="edit-source-thumb" src={buildMediaUrl(currentSource.path)} alt={currentSource.name} />
                )}
                <div style={{ minWidth: 0, flex: 1 }}>
                  <div style={{ fontWeight: 700, fontSize: 12, overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                    {currentSource.name}
                  </div>
                  <div style={{ fontSize: 10, color: 'var(--text-1)', marginTop: 2 }}>
                    {isVideoPath(currentSource.path) ? '3D 视频' : '2D 静帧'}
                    {currentSource.width > 0 ? ` · ${currentSource.width}×${currentSource.height}` : ''}
                    {estWidth > 0 ? ` → ${estWidth}×${estHeight}` : ''}
                  </div>
                </div>
              </div>
            )}

            <div className="field" style={{ marginBottom: takeSources.length > 0 ? 6 : 0 }}>
              <select
                className="select"
                data-testid="upscale-source-asset-select"
                value={sourceMode === 'asset' ? (selectedAsset?.id || '') : ''}
                onChange={(e) => {
                  setSelectedAssetId(e.target.value)
                  setSourceMode('asset')
                  setActiveOutputPath('')
                  setCompareMode(false)
                }}
              >
                <option value="" disabled={mediaAssets.length > 0}>
                  {mediaAssets.length > 0 ? '-- 从资产库选择图片/视频 --' : '资产库暂无媒体'}
                </option>
                {mediaAssets.map((a) => (
                  <option key={a.id} value={a.id}>
                    {isVideoPath(a.filePath) ? '[视频]' : '[图片]'} {a.name} ({a.width}×{a.height})
                  </option>
                ))}
              </select>
            </div>

            {takeSources.length > 0 && (
              <div className="field" style={{ marginBottom: 0 }}>
                <select
                  className="select"
                  data-testid="upscale-source-take-select"
                  value={sourceMode === 'take' ? selectedTakeKey : ''}
                  onChange={(e) => {
                    setSelectedTakeKey(e.target.value)
                    setSourceMode('take')
                    setActiveOutputPath('')
                    setCompareMode(false)
                  }}
                >
                  <option value="">-- 或直接超分分镜 Take 渲染片 --</option>
                  {takeSources.map((t) => (
                    <option key={t.key} value={t.key}>{t.label}</option>
                  ))}
                </select>
              </div>
            )}
          </div>

          {/* 2. Engine Selector */}
          <div className="field" data-testid="upscaler-engine-grid">
            <div className="upscale-group-title">⚡ RelayVSR（极速光流扩散 · 零驱逐）</div>
            <div className="primary-model-grid" style={{ marginBottom: 8 }}>
              {relayModels.map((m) => (
                <button
                  key={m.id}
                  type="button"
                  data-testid={`upscaler-card-${m.id}`}
                  className={`primary-model-card ${engine === m.id ? 'active' : ''}`}
                  onClick={() => handleSelectEngine(m.id)}
                  title={m.description}
                >
                  <div className="model-card-top">
                    <span className="model-card-title">{m.label}</span>
                    <span className={`model-dot ${m.available ? 'ok' : 'warn'}`} />
                  </div>
                  <div className="model-card-sub">
                    <span className="quant-pill">{m.detectedQuant || 'INT8'}</span>
                    <span>{m.defaultScale}×</span>
                  </div>
                </button>
              ))}
            </div>

            <div className="upscale-group-title">💎 SeedVR2（单步扩散细节与肤质精修）</div>
            <div className="primary-model-grid">
              {seedvrModels.map((m) => (
                <button
                  key={m.id}
                  type="button"
                  data-testid={`upscaler-card-${m.id}`}
                  className={`primary-model-card ${engine === m.id ? 'active' : ''}`}
                  onClick={() => handleSelectEngine(m.id)}
                  title={m.description}
                >
                  <div className="model-card-top">
                    <span className="model-card-title">{m.label}</span>
                    <span className={`model-dot ${m.available ? 'ok' : 'warn'}`} />
                  </div>
                  <div className="model-card-sub">
                    <span className="quant-pill">{m.detectedQuant || 'INT8'}</span>
                    <span>{m.available ? '1.25–4×' : '缺权重'}</span>
                  </div>
                </button>
              ))}
            </div>

            <div style={{ fontSize: 10, color: 'var(--text-1)', marginTop: 6, lineHeight: 1.45 }}>
              {activeModel.description}
              {activeModel.recommendedFor ? ` · 适用：${activeModel.recommendedFor}` : ''}
            </div>

            {!activeModel.available && (
              <div className="missing-box" data-testid="upscaler-missing-hint">
                未检测到完整 <b>{activeModel.label}</b> 本地权重（已忽略未完成的 .download 文件）：
                <div style={{ marginTop: 3, fontFamily: 'monospace', fontSize: 10 }}>
                  {(activeModel.missingFiles || []).join(' ; ')}
                </div>
              </div>
            )}
          </div>

          {/* 3. Scale Selector */}
          <div className="field">
            <div className="field-label">
              <span>放大倍率</span>
              {estWidth > 0 && (
                <span className="upscale-dim-preview">{currentSource.width}×{currentSource.height} → {estWidth}×{estHeight}</span>
              )}
            </div>
            <div className="tier-segment" style={{ gridTemplateColumns: 'repeat(3, 1fr)' }}>
              {[2, 3, 4].map((s) => {
                const lockedOut = !activeModel.supportsCustomScale && activeModel.defaultScale !== s
                return (
                  <button
                    key={s}
                    type="button"
                    data-testid={`upscale-scale-${s}`}
                    className={`tier-btn ${effectiveScale === s ? 'active' : ''}`}
                    disabled={lockedOut}
                    onClick={() => setScale(s)}
                  >
                    {s}×
                  </button>
                )
              })}
            </div>
          </div>

          {/* 4. Quantization & VRAM Budget */}
          <div className="grid-2">
            <div className="field">
              <label className="field-label">DiT 量化精度</label>
              <select
                className="select"
                data-testid="select-upscale-quant"
                value={quant}
                onChange={(e) => setQuant(e.target.value as UpscalerQuant)}
              >
                <option value="int8">INT8-ConvRot (推荐)</option>
                <option value="bf16">BF16 原生精度</option>
              </select>
            </div>
            <div className="field">
              <label className="field-label">显存预算</label>
              <select
                className="select"
                data-testid="select-upscale-vram"
                value={vramBudget}
                onChange={(e) => setVramBudget(e.target.value)}
              >
                <option value="auto">auto (全速驻留)</option>
                <option value="6gb">6gb (中等流式)</option>
                <option value="3gb">3gb (省24G显存极限)</option>
              </select>
            </div>
          </div>

          {/* 5. Engine-Specific Controls */}
          {!isSeedvr2 ? (
            <div className="grid-2">
              <div className="field">
                <label className="field-label">RelayVSR 关键帧间隔</label>
                <select
                  className="select"
                  data-testid="select-upscale-interval"
                  value={String(interval)}
                  onChange={(e) => setInterval(Number(e.target.value) || 15)}
                >
                  <option value="15">15 (默认高质量)</option>
                  <option value="49">49 (极速 3.1s 模式)</option>
                  <option value="8">8 (高频强运动)</option>
                </select>
              </div>
              <div className="field">
                <label className="field-label">细节注入 ({detail < 0 ? '默认' : detail.toFixed(2)})</label>
                <input
                  type="range"
                  min={-0.05}
                  max={1}
                  step={0.05}
                  value={detail}
                  onChange={(e) => setDetail(Number(e.target.value))}
                  style={{ width: '100%', marginTop: 6 }}
                />
              </div>
            </div>
          ) : (
            <div className="field">
              <label className="field-label">SeedVR2 色彩锁正 (`color-fix`)</label>
              <select
                className="select"
                data-testid="select-upscale-colorfix"
                value={colorFix}
                onChange={(e) => setColorFix(e.target.value as UpscalerColorFix)}
              >
                <option value="lab">lab (零色偏推荐)</option>
                <option value="wavelet">wavelet (小波频域保色)</option>
                <option value="adain">adain</option>
                <option value="off">off (关闭色彩矫正)</option>
              </select>
            </div>
          )}

          {/* 6. Advanced Parameters */}
          <div className="field">
            <button
              type="button"
              className="btn btn-xs"
              style={{ width: '100%', justifyContent: 'space-between' }}
              onClick={() => setShowAdvanced(!showAdvanced)}
            >
              <span>高级分块与种子参数 (tile / batch / seed)</span>
              <span>{showAdvanced ? '▲ 收起' : '▼ 展开'}</span>
            </button>
            {showAdvanced && (
              <div style={{ marginTop: 8, padding: 8, borderRadius: 6, background: 'var(--bg-2)', border: '1px solid var(--border)' }}>
                <div className="grid-2">
                  <div className="field">
                    <label className="field-label">Tile 分块 (px, 0=关闭)</label>
                    <input type="number" className="input" value={tile} min={0} step={64} onChange={(e) => setTile(Math.max(0, Number(e.target.value) || 0))} />
                  </div>
                  <div className="field">
                    <label className="field-label">Tile Overlap (px)</label>
                    <input type="number" className="input" value={tileOverlap} min={0} step={16} onChange={(e) => setTileOverlap(Math.max(0, Number(e.target.value) || 0))} />
                  </div>
                </div>
                {isSeedvr2 && (
                  <div className="grid-2">
                    <div className="field">
                      <label className="field-label">视频 Batch (4k+1, 0=自动)</label>
                      <input type="number" className="input" value={batch} min={0} onChange={(e) => setBatch(Math.max(0, Number(e.target.value) || 0))} />
                    </div>
                    <div className="field">
                      <label className="field-label">时域 Overlap (帧)</label>
                      <input type="number" className="input" value={overlap} min={0} onChange={(e) => setOverlap(Math.max(0, Number(e.target.value) || 0))} />
                    </div>
                  </div>
                )}
                <div className="grid-2">
                  <div className="field" style={{ marginBottom: 0 }}>
                    <label className="field-label">Seed (0=默认)</label>
                    <input type="number" className="input" value={seed} min={0} onChange={(e) => setSeed(Math.max(0, Number(e.target.value) || 0))} />
                  </div>
                  {isSeedvr2 && (
                    <div className="field" style={{ marginBottom: 0 }}>
                      <label className="field-label">Noise (-1=默认)</label>
                      <input type="number" className="input" value={noise} step={0.05} min={-1} max={1} onChange={(e) => setNoise(Number(e.target.value))} />
                    </div>
                  )}
                </div>
              </div>
            )}
          </div>

          {/* 7. Kitty Preview & Auto Import */}
          <div className="kitty-bar">
            <label style={{ display: 'inline-flex', alignItems: 'center', gap: 5, cursor: 'pointer' }}>
              <input
                type="checkbox"
                checked={(previewConfig?.previewMode || 'on') !== 'off'}
                onChange={(e) =>
                  void onUpdatePreviewConfig({
                    previewMode: e.target.checked ? 'on' : 'off',
                    previewProto: 'kitty'
                  })
                }
              />
              <span>🐱 Kitty 实时预览</span>
            </label>
            <label style={{ display: 'inline-flex', alignItems: 'center', gap: 4, cursor: 'pointer' }}>
              <input
                type="checkbox"
                checked={autoImport}
                onChange={(e) => setAutoImport(e.target.checked)}
              />
              <span>自动入库</span>
            </label>
          </div>
        </div>

        <div style={{ padding: '10px 12px', borderTop: '1px solid var(--border)', background: 'var(--bg-1)' }}>
          <button
            type="button"
            className="btn btn-accent"
            data-testid="btn-upscale-run"
            style={{ width: '100%', padding: '8px 12px', fontSize: 13 }}
            disabled={busy || running || !currentSource.path || !activeModel.available}
            onClick={() => void handleRun()}
          >
            {running
              ? '⏳ 正在超分处理，请稍候...'
              : `🚀 立即开始放大 (${activeModel.label}${estWidth > 0 ? ` · ${estWidth}×${estHeight}` : ''})`}
          </button>
        </div>
      </aside>

      {/* Center Column: High-Res Stage & Split-Wipe Comparison */}
      <section className="monitor-stage" data-testid="upscale-studio-canvas">
        <div className="panel-header" style={{ background: 'var(--bg-1)' }}>
          <div style={{ display: 'flex', alignItems: 'center', gap: 8, minWidth: 0 }}>
            <span className="panel-title">
              {activeResult ? activeResult.title : (currentSource.name ? `预览原材 · ${currentSource.name}` : '2D / 3D 超分对比监视台')}
            </span>
            {activeResult && (
              <span style={{ color: 'var(--text-1)', fontSize: 11 }}>
                {activeResult.inputWidth > 0 ? `${activeResult.inputWidth}×${activeResult.inputHeight} → ` : ''}
                {activeResult.width}×{activeResult.height} · {activeResult.wallSec.toFixed(2)}s
                {activeResult.peakVram ? ` · ${activeResult.peakVram}` : ''}
              </span>
            )}
          </div>
          <div style={{ display: 'flex', gap: 5 }}>
            {displayOutPath && displayInPath && (
              <button
                className={`btn btn-xs ${compareMode ? 'btn-accent' : ''}`}
                data-testid="btn-upscale-compare"
                onClick={() => setCompareMode(!compareMode)}
              >
                {compareMode ? '退出卷帘对比' : '⚖ 前后卷帘对比'}
              </button>
            )}
            {(displayOutPath || currentSource.path) && !isVideoPath(displayOutPath || currentSource.path) && (
              <button className="btn btn-xs" onClick={() => setZoomActual(!zoomActual)}>
                {zoomActual ? '适应画布' : '1:1 像素'}
              </button>
            )}
            {(displayOutPath || currentSource.path) && (
              <>
                <button
                  className="btn btn-xs"
                  onClick={() => void onInspectKittyPath(displayOutPath || currentSource.path, activeResult?.title || currentSource.name || 'Upscale')}
                >
                  🐱 Kitty 预览
                </button>
                <button className="btn btn-xs" onClick={() => onOpenFolder(displayOutPath || currentSource.path)}>
                  📂 定位文件
                </button>
              </>
            )}
          </div>
        </div>

        <div className="monitor-viewport" style={{ overflow: zoomActual ? 'auto' : 'hidden' }}>
          {!displayOutPath && !currentSource.path ? (
            <div style={{ textAlign: 'center', color: 'var(--text-2)', lineHeight: 1.9 }}>
              <div style={{ fontSize: 15, fontWeight: 700, color: 'var(--text-1)' }}>支持 2D 图片与 3D 视频超分放大</div>
              <div>RelayVSR 2× / 4× 极速直出 4K · SeedVR2 3B / 7B 真实纹理精修 · 支持 3GB 低显存流式</div>
            </div>
          ) : compareMode && displayOutPath && displayInPath ? (
            <div className="split-compare" data-testid="upscale-split-compare">
              <div className="split-layer" style={{ aspectRatio: `${activeResult?.width || 16}/${activeResult?.height || 9}` }}>
                {isVideoPath(displayOutPath) ? (
                  <video src={buildMediaUrl(displayOutPath)} autoPlay muted loop />
                ) : (
                  <img src={buildMediaUrl(displayOutPath)} alt="Upscaled" />
                )}
                <div style={{ position: 'absolute', inset: 0, clipPath: `inset(0 ${100 - splitPct}% 0 0)` }}>
                  {isVideoPath(displayInPath) ? (
                    <video src={buildMediaUrl(displayInPath)} autoPlay muted loop />
                  ) : (
                    <img src={buildMediaUrl(displayInPath)} alt="Original" />
                  )}
                </div>
                <div className="split-divider" style={{ left: `${splitPct}%` }} />
                <span className="split-tag" style={{ left: 8 }}>
                  原图 {activeResult?.inputWidth ? `(${activeResult.inputWidth}×${activeResult.inputHeight})` : ''}
                </span>
                <span className="split-tag" style={{ right: 8 }}>
                  {activeResult?.engine} ({activeResult?.width}×{activeResult?.height})
                </span>
                <input
                  type="range"
                  min={5}
                  max={95}
                  value={splitPct}
                  onChange={(e) => setSplitPct(Number(e.target.value))}
                  style={{ position: 'absolute', inset: 0, opacity: 0, cursor: 'ew-resize', width: '100%', height: '100%' }}
                  aria-label="放大前后对比滑块"
                />
              </div>
            </div>
          ) : (
            renderMediaElement(displayOutPath || currentSource.path, zoomActual)
          )}

          {(running || livePreview?.active) && (
            <div className="kitty-live-hud" data-testid="upscale-kitty-live-hud">
              {livePreview?.frameDataUrl && (
                <img className="kitty-live-thumb" src={livePreview.frameDataUrl} alt="Kitty Live" />
              )}
              <div style={{ minWidth: 0, flex: 1 }}>
                <div><b>🐱 Kitty Live Preview</b> · {livePreview?.stage || 'upscaling'} ({livePreview?.proto || 'kitty'})</div>
                {livePreview?.stepText && (
                  <div style={{ color: '#9aa3b2', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                    {livePreview.stepText}
                  </div>
                )}
                {livePreview?.vramText && <div style={{ color: '#9aa3b2' }}>{livePreview.vramText}</div>}
              </div>
            </div>
          )}
        </div>

        <div className="monitor-bar">
          <div style={{ display: 'flex', gap: 6, alignItems: 'center' }}>
            {activeResult && !activeResult.isVideo && (
              <button
                className="btn btn-xs btn-purple"
                disabled={busy || running}
                onClick={() => void onCreateShotFromUpscaledImage(
                  activeResult.outputPath,
                  activeResult.title,
                  activeResult.width,
                  activeResult.height
                )}
              >
                🎬 以超分图新建 I2VA 镜头并切回制片 →
              </button>
            )}
          </div>
          <span style={{ color: 'var(--text-2)', fontSize: 11 }}>
            独立命令行进程运行 · 绝不驱逐 Tela Serve 常驻池
          </span>
        </div>
      </section>

      {/* Right Column: Upscale History & Upscaled Assets */}
      <aside className="panel" data-testid="upscale-history-panel">
        <div className="panel-header">
          <span className="panel-title">超分历史 ({history.length + upscaledGalleryAssets.length})</span>
        </div>
        <div className="panel-body">
          {history.length === 0 && upscaledGalleryAssets.length === 0 ? (
            <div style={{ color: 'var(--text-2)', textAlign: 'center', marginTop: 32, lineHeight: 1.7 }}>
              暂无超分记录<br />选择图片/视频并点击左下角开始放大
            </div>
          ) : (
            <div style={{ display: 'flex', flexDirection: 'column', gap: 8 }}>
              {history.map((h) => (
                <div
                  key={h.id}
                  className={`asset-card ${activeOutputPath === h.outputPath ? 'active' : ''}`}
                  onClick={() => {
                    setActiveOutputPath(h.outputPath)
                    setCompareMode(true)
                  }}
                >
                  <div className="asset-thumb">
                    {h.isVideo ? (
                      <video src={buildMediaUrl(h.outputPath)} muted />
                    ) : (
                      <img src={buildMediaUrl(h.outputPath)} alt={h.title} />
                    )}
                    <span className="asset-badge">{h.width}×{h.height}</span>
                  </div>
                  <div className="asset-meta">
                    <div className="asset-name" title={h.title}>{h.title}</div>
                    <div style={{ fontSize: 10, color: 'var(--text-1)' }}>
                      {h.wallSec.toFixed(2)}s{h.peakVram ? ` · ${h.peakVram}` : ''}
                    </div>
                  </div>
                </div>
              ))}
              {upscaledGalleryAssets
                .filter((a) => !history.some((h) => h.outputPath === a.filePath))
                .map((a) => (
                  <div
                    key={a.id}
                    className={`asset-card ${currentSource.path === a.filePath && !activeOutputPath ? 'active' : ''}`}
                    onClick={() => {
                      setSelectedAssetId(a.id)
                      setSourceMode('asset')
                      setActiveOutputPath('')
                      setCompareMode(false)
                    }}
                  >
                    <div className="asset-thumb">
                      {isVideoPath(a.filePath) ? (
                        <video src={buildMediaUrl(a.filePath)} muted />
                      ) : (
                        <img src={buildMediaUrl(a.filePath)} alt={a.name} loading="lazy" />
                      )}
                      <span className="asset-badge">{a.width}×{a.height}</span>
                    </div>
                    <div className="asset-meta">
                      <div className="asset-name" title={a.name}>{a.name}</div>
                      <div style={{ fontSize: 10, color: 'var(--text-1)' }}>
                        {a.tags.find((t) => t.startsWith('engine:'))?.slice(7) || 'upscaled'}
                      </div>
                    </div>
                  </div>
                ))}
            </div>
          )}
        </div>
      </aside>
    </main>
  )
}
