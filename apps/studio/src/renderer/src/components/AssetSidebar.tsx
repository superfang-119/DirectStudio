// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useMemo, useState } from 'react'
import { buildMediaUrl, isVideoPath, type AssetKind, type StudioAsset } from '@shared/studioTypes'

interface AssetSidebarProps {
  assets: StudioAsset[]
  selectedAssetId: string
  hasSelectedShot: boolean
  busy: boolean
  onSelectAsset: (id: string) => void
  onImportAsset: (kind: AssetKind) => void
  onOpenGenModal: () => void
  onBakeRefMod: (asset: StudioAsset) => void
  onBindShot: (asset: StudioAsset, role: 'first_frame' | 'last_frame' | 'ref' | 'motion') => void
  onDeleteAsset: (assetId: string) => void
}

const TABS: Array<{ key: 'all' | AssetKind; label: string }> = [
  { key: 'all', label: '全部' },
  { key: 'character', label: '角色卡' },
  { key: 'prop', label: '道具卡' },
  { key: 'scene', label: '场景空镜' },
  { key: 'refmod', label: 'RefMod' },
  { key: 'audio', label: '音频' }
]

const KIND_LABELS: Record<AssetKind, string> = {
  character: '角色',
  prop: '道具',
  scene: '场景',
  refmod: 'RefMod',
  audio: '音频'
}

export const AssetSidebar: React.FC<AssetSidebarProps> = ({
  assets,
  selectedAssetId,
  hasSelectedShot,
  busy,
  onSelectAsset,
  onImportAsset,
  onOpenGenModal,
  onBakeRefMod,
  onBindShot,
  onDeleteAsset
}) => {
  const [tab, setTab] = useState<'all' | AssetKind>('all')
  const [query, setQuery] = useState('')

  const filtered = useMemo(() => {
    const q = query.trim().toLowerCase()
    return assets.filter((a) => {
      if (tab !== 'all' && a.kind !== tab) return false
      if (!q) return true
      return a.name.toLowerCase().includes(q) || a.prompt.toLowerCase().includes(q) || a.tags.some((t) => t.toLowerCase().includes(q))
    })
  }, [assets, tab, query])

  return (
    <aside className="panel" data-testid="region-assets">
      <div className="panel-header">
        <span className="panel-title">三卡参考库 ({assets.length})</span>
        <div style={{ display: 'flex', gap: 4 }}>
          <button className="btn btn-xs btn-accent" data-testid="btn-open-gen" onClick={onOpenGenModal} disabled={busy}>+ AI 建卡</button>
          <button className="btn btn-xs" onClick={() => onImportAsset(tab === 'all' ? 'character' : tab)} disabled={busy}>+ 导入</button>
        </div>
      </div>

      <div style={{ padding: '6px 10px 0' }}>
        <input
          className="input"
          data-testid="asset-search"
          placeholder="搜索角色、道具、标签..."
          value={query}
          onChange={(e) => setQuery(e.target.value)}
        />
      </div>

      <div className="tab-row">
        {TABS.map((t) => (
          <button
            key={t.key}
            data-testid={`asset-tab-${t.key}`}
            className={`tab-chip ${tab === t.key ? 'active' : ''}`}
            onClick={() => setTab(t.key)}
          >
            {t.label}
          </button>
        ))}
      </div>

      <div className="panel-body">
        {filtered.length === 0 ? (
          <div style={{ color: 'var(--text-2)', textAlign: 'center', marginTop: 32, lineHeight: 1.7 }}>
            暂无三卡资产<br />点击右上角「+ AI 建卡」或「+ 导入」
          </div>
        ) : (
          <div className="asset-grid">
            {filtered.map((a) => {
              const url = buildMediaUrl(a.filePath)
              const isVid = isVideoPath(a.filePath)
              return (
                <div
                  key={a.id}
                  className={`asset-card ${selectedAssetId === a.id ? 'active' : ''}`}
                  onClick={() => onSelectAsset(a.id)}
                >
                  <div className="asset-thumb">
                    {a.kind === 'audio' ? (
                      <span style={{ color: 'var(--green)', fontWeight: 700 }}>♪ 音频资产</span>
                    ) : isVid ? (
                      <video src={url} muted preload="metadata" />
                    ) : url ? (
                      <img src={url} alt={a.name} loading="lazy" />
                    ) : (
                      <span style={{ color: 'var(--text-2)' }}>无预览</span>
                    )}
                    <span className="asset-badge">{KIND_LABELS[a.kind]}</span>
                  </div>
                  <div className="asset-meta">
                    <div className="asset-name" title={a.name}>{a.name}</div>
                    <div style={{ fontSize: 10, color: 'var(--text-2)' }}>
                      {a.width > 0 ? `${a.width}×${a.height}` : a.kind === 'refmod' ? 'Concept .safetensors' : '本地资产'}
                    </div>
                    <div className="asset-actions" onClick={(e) => e.stopPropagation()}>
                      {hasSelectedShot && a.kind !== 'audio' && a.kind !== 'refmod' && !isVid && (
                        <>
                          <button className="btn btn-xs" onClick={() => onBindShot(a, 'first_frame')} disabled={busy}>首帧</button>
                          <button className="btn btn-xs" onClick={() => onBindShot(a, 'last_frame')} disabled={busy}>尾帧</button>
                        </>
                      )}
                      {hasSelectedShot && isVid && (
                        <button className="btn btn-xs" onClick={() => onBindShot(a, 'motion')} disabled={busy} title="作为参考动作视频并切换至 Motion2VA">🕺 动作</button>
                      )}
                      {hasSelectedShot && (
                        <button className="btn btn-xs" onClick={() => onBindShot(a, 'ref')} disabled={busy}>+参考</button>
                      )}
                      {(a.kind === 'character' || a.kind === 'prop' || a.kind === 'scene') && (
                        <button className="btn btn-xs" onClick={() => onBakeRefMod(a)} disabled={busy} title="烘焙 <400KB RefMod">烘焙</button>
                      )}
                      <button className="btn btn-xs" onClick={() => onDeleteAsset(a.id)} disabled={busy} title="删除资产">删</button>
                    </div>
                  </div>
                </div>
              )
            })}
          </div>
        )}
      </div>
    </aside>
  )
}
