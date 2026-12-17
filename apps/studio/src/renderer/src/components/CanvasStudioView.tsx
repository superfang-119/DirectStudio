// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react'
import type { StudioCanvasEdge, StudioCanvasGraph, StudioCanvasNode, StudioSubtitleCue } from '@shared/studioTypes'

interface CanvasStudioViewProps {
  graph: StudioCanvasGraph | null
  subtitles: StudioSubtitleCue[]
  busy: boolean
  onRefreshGraph: (autoLayout?: boolean) => Promise<void>
  onMutateGraph: (ops: Record<string, unknown>, expectedRevision?: number, quiet?: boolean) => Promise<boolean>
  onOpenShot: (shotId: string) => void
  onSynthesizeAndLipSync: (shotId: string, text: string, speaker: string) => Promise<void>
  onAutoSubtitles: () => Promise<void>
  onExportSubtitledCut: () => Promise<void>
}

const NODE_COLORS: Record<string, { border: string; badge: string; label: string }> = {
  character: { border: '#f97316', badge: 'rgba(249, 115, 22, 0.16)', label: '角色卡' },
  prop: { border: '#eab308', badge: 'rgba(234, 179, 8, 0.16)', label: '道具卡' },
  scene: { border: '#38bdf8', badge: 'rgba(56, 189, 248, 0.16)', label: '场景卡' },
  voice: { border: '#10b981', badge: 'rgba(16, 185, 129, 0.16)', label: '配音 WAV' },
  shot: { border: '#ff4a1c', badge: 'rgba(255, 74, 28, 0.18)', label: '分镜节点' },
  subtitle: { border: '#a855f7', badge: 'rgba(168, 85, 247, 0.16)', label: '字幕轨' },
  export: { border: '#22c55e', badge: 'rgba(34, 197, 94, 0.18)', label: '成片交付' }
}

const EDGE_COLORS: Record<string, string> = {
  first_frame: '#f97316',
  last_frame: '#fb7185',
  ref: '#38bdf8',
  audio: '#10b981',
  subtitle: '#a855f7',
  flow: '#9ca3af'
}

export const CanvasStudioView: React.FC<CanvasStudioViewProps> = ({
  graph,
  subtitles,
  busy,
  onRefreshGraph,
  onMutateGraph,
  onOpenShot,
  onSynthesizeAndLipSync,
  onAutoSubtitles,
  onExportSubtitledCut
}) => {
  const [nodes, setNodes] = useState<StudioCanvasNode[]>([])
  const [selectedNodeId, setSelectedNodeId] = useState('')
  const [pan, setPan] = useState({ x: 24, y: 24 })
  const [zoom, setZoom] = useState(0.92)
  const [voText, setVoText] = useState('')
  const [voSpeaker, setVoSpeaker] = useState('')

  const dragRef = useRef<{
    type: 'node' | 'pan'
    nodeId?: string
    startClientX: number
    startClientY: number
    originX: number
    originY: number
    moved: boolean
  } | null>(null)

  useEffect(() => {
    setNodes(graph?.nodes || [])
  }, [graph])

  useEffect(() => {
    void onRefreshGraph(false)
  }, [onRefreshGraph])

  const edges: StudioCanvasEdge[] = useMemo(() => graph?.edges || [], [graph])
  const nodeMap = useMemo(() => new Map(nodes.map((n) => [n.id, n])), [nodes])
  const selectedNode = useMemo(() => nodeMap.get(selectedNodeId) || nodes.find((n) => n.kind === 'shot') || nodes[0] || null, [nodeMap, nodes, selectedNodeId])

  useEffect(() => {
    if (selectedNode?.kind === 'shot') {
      const dlg = typeof selectedNode.data?.dialogue === 'string' ? selectedNode.data.dialogue : ''
      const spk = typeof selectedNode.data?.speaker === 'string' ? selectedNode.data.speaker : ''
      setVoText(dlg)
      setVoSpeaker(spk)
    }
  }, [selectedNode])

  const handleMouseMove = useCallback((e: React.MouseEvent<HTMLDivElement>) => {
    const d = dragRef.current
    if (!d) return
    const dx = e.clientX - d.startClientX
    const dy = e.clientY - d.startClientY
    if (Math.abs(dx) > 2 || Math.abs(dy) > 2) d.moved = true
    if (d.type === 'pan') {
      setPan({ x: d.originX + dx, y: d.originY + dy })
    } else if (d.type === 'node' && d.nodeId) {
      const nx = Math.round(d.originX + dx / zoom)
      const ny = Math.round(d.originY + dy / zoom)
      setNodes((prev) => prev.map((n) => (n.id === d.nodeId ? { ...n, x: nx, y: ny } : n)))
    }
  }, [zoom])

  const handleMouseUp = useCallback(async () => {
    const d = dragRef.current
    dragRef.current = null
    if (!d || d.type !== 'node' || !d.moved || !d.nodeId) return
    const cur = nodes.find((n) => n.id === d.nodeId)
    if (!cur) return
    await onMutateGraph(
      { updateNodes: [{ id: cur.id, x: cur.x, y: cur.y }] },
      graph?.revision,
      true
    )
  }, [graph?.revision, nodes, onMutateGraph])

  return (
    <div className="canvas-studio-shell" data-testid="view-canvas-studio">
      <div className="canvas-toolbar">
        <div className="canvas-toolbar-left">
          <span className="status-pill" data-testid="canvas-revision-badge">
            🕸 无限画布 DAG · Rev #{graph?.revision ?? 1} · {nodes.length} 节点 / {edges.length} 连线
          </span>
          <button
            className="btn btn-xs"
            data-testid="btn-canvas-autolayout"
            disabled={busy}
            onClick={() => void onRefreshGraph(true)}
          >
            🔄 同步 / 自动排版
          </button>
          <button
            className="btn btn-xs"
            disabled={busy}
            onClick={() => setZoom((z) => Math.max(0.45, Math.min(1.6, Number((z - 0.1).toFixed(2)))))}
          >
            － 缩小
          </button>
          <span style={{ fontSize: 11, color: 'var(--text-1)' }}>{Math.round(zoom * 100)}%</span>
          <button
            className="btn btn-xs"
            disabled={busy}
            onClick={() => setZoom((z) => Math.max(0.45, Math.min(1.6, Number((z + 0.1).toFixed(2)))))}
          >
            ＋ 放大
          </button>
        </div>

        <div className="canvas-toolbar-right">
          <button
            className="btn btn-xs"
            data-testid="btn-canvas-auto-subtitles"
            disabled={busy}
            onClick={() => void onAutoSubtitles()}
          >
            💬 生成字幕轨 ({subtitles.length})
          </button>
          <button
            className="btn btn-xs btn-accent"
            data-testid="btn-canvas-export-subtitled"
            disabled={busy}
            onClick={() => void onExportSubtitledCut()}
          >
            🎬 导出带字幕成片
          </button>
        </div>
      </div>

      <div className="canvas-body-split">
        <div
          className="canvas-viewport"
          onMouseDown={(e) => {
            if (e.target === e.currentTarget || (e.target as HTMLElement).dataset.canvasBg === '1') {
              dragRef.current = {
                type: 'pan',
                startClientX: e.clientX,
                startClientY: e.clientY,
                originX: pan.x,
                originY: pan.y,
                moved: false
              }
            }
          }}
          onMouseMove={handleMouseMove}
          onMouseUp={() => void handleMouseUp()}
          onWheel={(e) => {
            const delta = e.deltaY > 0 ? -0.06 : 0.06
            setZoom((z) => Math.max(0.45, Math.min(1.6, Number((z + delta).toFixed(2)))))
          }}
        >
          <div
            className="canvas-stage-transform"
            data-canvas-bg="1"
            style={{ transform: `translate(${pan.x}px, ${pan.y}px) scale(${zoom})`, transformOrigin: '0 0' }}
          >
            <svg className="canvas-svg-edges" width={2600} height={2200} data-canvas-bg="1">
              {edges.map((edge) => {
                const fromN = nodeMap.get(edge.fromNodeId)
                const toN = nodeMap.get(edge.toNodeId)
                if (!fromN || !toN) return null
                const x1 = fromN.x + (fromN.width || 240)
                const y1 = fromN.y + (fromN.height || 132) / 2
                const x2 = toN.x
                const y2 = toN.y + (toN.height || 132) / 2
                const cx = Math.max(48, Math.abs(x2 - x1) * 0.45)
                const pathD = `M ${x1} ${y1} C ${x1 + cx} ${y1}, ${x2 - cx} ${y2}, ${x2} ${y2}`
                const color = EDGE_COLORS[edge.port] || '#9ca3af'
                return (
                  <g key={edge.id}>
                    <path d={pathD} fill="none" stroke={color} strokeWidth={2.2} strokeOpacity={0.78} />
                    <circle cx={x2} cy={y2} r={3.5} fill={color} />
                  </g>
                )
              })}
            </svg>

            {nodes.map((node) => {
              const meta = NODE_COLORS[node.kind] || { border: '#6b7280', badge: 'rgba(107, 114, 128, 0.16)', label: node.kind }
              const isSelected = selectedNode?.id === node.id
              const isShot = node.kind === 'shot'
              const hasTake = Boolean(node.data?.hasTake)
              const takePath = typeof node.data?.takePath === 'string' ? node.data.takePath : ''
              const dialogue = typeof node.data?.dialogue === 'string' ? node.data.dialogue : ''
              return (
                <div
                  key={node.id}
                  data-testid={`canvas-node-${node.kind}`}
                  className={`canvas-node-card ${isSelected ? 'selected' : ''}`}
                  style={{
                    left: node.x,
                    top: node.y,
                    width: node.width || 240,
                    minHeight: node.height || 132,
                    borderColor: isSelected ? '#ffffff' : meta.border
                  }}
                  onMouseDown={(e) => {
                    e.stopPropagation()
                    setSelectedNodeId(node.id)
                    dragRef.current = {
                      type: 'node',
                      nodeId: node.id,
                      startClientX: e.clientX,
                      startClientY: e.clientY,
                      originX: node.x,
                      originY: node.y,
                      moved: false
                    }
                  }}
                  onDoubleClick={() => {
                    if (isShot && node.refId) onOpenShot(node.refId)
                  }}
                >
                  <div className="canvas-node-head">
                    <span className="canvas-node-badge" style={{ background: meta.badge, color: meta.border }}>
                      {meta.label}
                    </span>
                    {isShot && (
                      <span style={{ fontSize: 10, color: hasTake ? 'var(--green)' : 'var(--text-2)' }}>
                        {hasTake ? '● 已出片' : '○ 待渲染'}
                      </span>
                    )}
                  </div>
                  <div className="canvas-node-title" title={node.label}>{node.label}</div>
                  {isShot && (
                    <div className="canvas-node-meta">
                      {String(node.data?.mode || '').toUpperCase()} · {String(node.data?.aspectRatio || '')} · {String(node.data?.frames || 56)}f
                    </div>
                  )}
                  {dialogue && (
                    <div className="canvas-node-dialogue" title={dialogue}>「{dialogue}」</div>
                  )}
                  {!isShot && node.kind === 'voice' && (
                    <div className="canvas-node-meta">
                      时长 {Number(node.data?.duration || 0).toFixed(2)}s · 48kHz WAV
                    </div>
                  )}
                  {takePath && (
                    <div className="canvas-node-meta" style={{ color: 'var(--green)' }}>
                      {takePath.split(/[\\/]/).pop()}
                    </div>
                  )}
                </div>
              )
            })}
          </div>
        </div>

        <aside className="canvas-side-panel">
          <div className="panel-header">
            <span className="panel-title">节点与配音字幕控制台</span>
          </div>
          <div className="panel-body" style={{ display: 'flex', flexDirection: 'column', gap: 10 }}>
            {selectedNode ? (
              <>
                <div style={{ padding: 8, borderRadius: 7, border: '1px solid var(--border)', background: 'var(--bg-2)' }}>
                  <div style={{ fontSize: 11, fontWeight: 700, marginBottom: 4 }}>{selectedNode.label}</div>
                  <div style={{ fontSize: 10.5, color: 'var(--text-2)' }}>
                    ID: <code>{selectedNode.id}</code> · 类型: {selectedNode.kind} · ({Math.round(selectedNode.x)}, {Math.round(selectedNode.y)})
                  </div>
                </div>

                {selectedNode.kind === 'shot' && selectedNode.refId && (
                  <>
                    <button
                      className="btn btn-xs"
                      onClick={() => onOpenShot(selectedNode.refId)}
                    >
                      🎬 切回分镜检视器精调 →
                    </button>

                    <div style={{ borderTop: '1px solid var(--border)', paddingTop: 8 }}>
                      <div style={{ fontSize: 11, fontWeight: 700, marginBottom: 6 }}>🎙 本地配音 + 口型同步</div>
                      <div className="field">
                        <label className="field-label">说话人</label>
                        <input
                          className="input"
                          value={voSpeaker}
                          placeholder="例如：林深"
                          onChange={(e) => setVoSpeaker(e.target.value)}
                        />
                      </div>
                      <div className="field">
                        <label className="field-label">台词（自动绑定音轨与字幕）</label>
                        <textarea
                          className="textarea"
                          style={{ minHeight: 58 }}
                          value={voText}
                          placeholder="输入本镜角色台词..."
                          onChange={(e) => setVoText(e.target.value)}
                        />
                      </div>
                      <button
                        className="btn btn-accent"
                        style={{ width: '100%' }}
                        disabled={busy || !voText.trim()}
                        onClick={() => void onSynthesizeAndLipSync(selectedNode.refId, voText, voSpeaker)}
                      >
                        🎙 合成 48kHz 配音并对齐口型渲染
                      </button>
                    </div>
                  </>
                )}
              </>
            ) : (
              <div style={{ fontSize: 12, color: 'var(--text-2)' }}>点击画布节点查看详情，或使用右上角 BYOA 编程 Agent 执导整部短剧。</div>
            )}

            <div style={{ borderTop: '1px solid var(--border)', paddingTop: 8 }}>
              <div style={{ fontSize: 11, fontWeight: 700, marginBottom: 6 }}>💬 当前字幕轨 ({subtitles.length})</div>
              {subtitles.length === 0 ? (
                <div style={{ fontSize: 11, color: 'var(--text-2)' }}>暂无字幕，填写分镜台词后点击上方「生成字幕轨」。</div>
              ) : (
                <div style={{ display: 'flex', flexDirection: 'column', gap: 5, maxHeight: 240, overflowY: 'auto' }}>
                  {subtitles.map((c, idx) => (
                    <div key={c.id || idx} style={{ padding: '5px 7px', borderRadius: 6, border: '1px solid var(--border)', fontSize: 11 }}>
                      <div style={{ color: 'var(--text-2)', fontSize: 10 }}>
                        #{idx + 1} · {c.startSec.toFixed(2)}s → {c.endSec.toFixed(2)}s {c.speaker ? `· ${c.speaker}` : ''}
                      </div>
                      <div>{c.text}</div>
                    </div>
                  ))}
                </div>
              )}
            </div>
          </div>
        </aside>
      </div>
    </div>
  )
}
