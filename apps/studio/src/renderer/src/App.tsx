// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useCallback, useEffect, useRef, useState } from 'react'
import {
  FALLBACK_IMAGE_MODELS,
  IMAGE_ASPECT_RATIOS,
  IMAGE_RESOLUTION_TIERS,
  STUDIO_TEMPLATES,
  resolveImageDimensions,
  type AgentHostStatus,
  type AssetKind,
  type ByoaAgentInfo,
  type ImageAspectRatio,
  type ImageModelId,
  type ImageResolutionTier,
  type LivePreviewState,
  type McpStatus,
  type ProjectAuditReport,
  type QualityTier,
  type RenderJob,
  type StudioAsset,
  type StudioCanvasGraph,
  type StudioStateSnapshot,
  type StudioSubtitleCue,
  type StudioTemplateInfo,
  type TelaHardwareStatus,
  type UpscalerEngineId,
  type WorkspaceMode
} from '@shared/studioTypes'
import { AssetSidebar } from './components/AssetSidebar'
import { ByoaDirectorDrawer } from './components/ByoaDirectorDrawer'
import { CanvasStudioView } from './components/CanvasStudioView'
import { ImageStudioView } from './components/ImageStudioView'
import { MonitorStage } from './components/MonitorStage'
import { ShotInspector } from './components/ShotInspector'
import { StoryboardDock } from './components/StoryboardDock'
import { TopBar } from './components/TopBar'
import { UpscaleStudioView, type UpscaleRunResult } from './components/UpscaleStudioView'

export const App: React.FC = () => {
  const [state, setState] = useState<StudioStateSnapshot | null>(null)
  const [jobs, setJobs] = useState<RenderJob[]>([])
  const [livePreview, setLivePreview] = useState<LivePreviewState | null>(null)
  const [hwStatus, setHwStatus] = useState<TelaHardwareStatus | null>(null)
  const [mcpStatus, setMcpStatus] = useState<McpStatus>({ running: false, port: 47921, url: '', toolCount: 44 })
  const [canvasGraph, setCanvasGraph] = useState<StudioCanvasGraph | null>(null)
  const [byoaAgents, setByoaAgents] = useState<ByoaAgentInfo[]>([])
  const [showByoaDrawer, setShowByoaDrawer] = useState(false)
  const [theme, setTheme] = useState<'dark' | 'light'>('dark')
  const [workspaceMode, setWorkspaceMode] = useState<WorkspaceMode>('video')
  const [upscalePreselectAssetId, setUpscalePreselectAssetId] = useState('')
  const [busy, setBusy] = useState(false)
  const [toast, setToast] = useState<{ msg: string; err?: boolean } | null>(null)

  const [mcpModalConfigs, setMcpModalConfigs] = useState<Record<string, string> | null>(null)
  const [agentHosts, setAgentHosts] = useState<AgentHostStatus[]>([])
  const [showTemplatesModal, setShowTemplatesModal] = useState(false)
  const [auditReport, setAuditReport] = useState<ProjectAuditReport | null>(null)
  const [continuityStripPath, setContinuityStripPath] = useState('')
  const [showTelaModal, setShowTelaModal] = useState(false)
  const [showGenModal, setShowGenModal] = useState(false)
  const [showAboutModal, setShowAboutModal] = useState(false)
  const [kittyModalData, setKittyModalData] = useState<{
    title: string
    width: number
    height: number
    kittyBytes: number
    kittyChunks: number
    kittySequence: string
    cliCommand: string
    terminalKittySupported: boolean
  } | null>(null)
  const [genKind, setGenKind] = useState<'character' | 'prop' | 'scene'>('character')
  const [genName, setGenName] = useState('Hero_Portrait')
  const [genModel, setGenModel] = useState<ImageModelId>('ideogram_4_6')
  const [genResTier, setGenResTier] = useState<Exclude<ImageResolutionTier, 'custom'>>('1k')
  const [genRatio, setGenRatio] = useState<ImageAspectRatio>('1:1')
  const [genPrompt, setGenPrompt] = useState('Bright natural daylight portrait, 85mm lens, clean warm background, Kodak Portra 400., skntxtr')

  const notify = useCallback((msg: string, err = false) => {
    setToast({ msg, err })
  }, [])

  useEffect(() => {
    if (!toast) return
    const t = setTimeout(() => setToast(null), 4000)
    return () => clearTimeout(t)
  }, [toast])

  useEffect(() => {
    document.documentElement.setAttribute('data-theme', theme)
  }, [theme])

  const refreshState = useCallback(async () => {
    const [stRes, jqRes, mcpRes] = await Promise.all([
      window.directStudio.callTool<StudioStateSnapshot>('get_studio_state'),
      window.directStudio.callTool<{ jobs: RenderJob[]; livePreview?: LivePreviewState }>('get_job_queue'),
      window.directStudio.getMcpStatus()
    ])
    if (stRes.ok && stRes.data) setState(stRes.data)
    if (jqRes.ok && jqRes.data?.jobs) setJobs(jqRes.data.jobs)
    if (jqRes.ok && jqRes.data?.livePreview) setLivePreview(jqRes.data.livePreview)
    setMcpStatus(mcpRes)
  }, [])

  const refreshHardware = useCallback(async () => {
    const [r, ba] = await Promise.all([
      window.directStudio.callTool<TelaHardwareStatus>('get_hardware_and_tela_status'),
      window.directStudio.discoverByoaAgents().catch(() => [])
    ])
    if (r.ok && r.data) setHwStatus(r.data)
    if (Array.isArray(ba)) setByoaAgents(ba)
  }, [])

  const refreshCanvasGraph = useCallback(async (autoLayout = false) => {
    const r = await window.directStudio.callTool<StudioCanvasGraph & { ok?: boolean }>('get_canvas_graph', {
      autoSync: true,
      autoLayout
    })
    if (r.ok && r.data) {
      setCanvasGraph({
        revision: r.data.revision,
        nodes: r.data.nodes || [],
        edges: r.data.edges || []
      })
    }
  }, [])

  useEffect(() => {
    void refreshState()
    void refreshHardware()
  }, [refreshState, refreshHardware])

  const lastQueueSigRef = useRef('')
  const lastPreviewSigRef = useRef('')

  // Poll queue & inline Kitty live preview only while jobs are active, skipping redundant React re-renders
  const hasActiveJobs = busy || jobs.some((j) => j.status === 'running' || j.status === 'queued')
  useEffect(() => {
    if (!hasActiveJobs) return
    const id = setInterval(() => {
      void window.directStudio.callTool<{ jobs: RenderJob[]; livePreview?: LivePreviewState }>('get_job_queue').then((r) => {
        if (!r.ok || !r.data) return
        if (r.data.jobs) {
          const sig = r.data.jobs.map((j) => `${j.jobId}:${j.status}:${j.wallSec}`).join('|')
          if (sig !== lastQueueSigRef.current) {
            lastQueueSigRef.current = sig
            setJobs(r.data.jobs)
          }
        }
        if (r.data.livePreview) {
          const lp = r.data.livePreview
          const pSig = `${lp.active}:${lp.stage}:${lp.stepText}:${lp.kittyFrameCount}:${lp.frameDataUrl.length}`
          if (pSig !== lastPreviewSigRef.current) {
            lastPreviewSigRef.current = pSig
            setLivePreview(lp)
          }
        }
      })
    }, 450)
    return () => clearInterval(id)
  }, [hasActiveJobs])

  const runAction = useCallback(async <T = Record<string, unknown>>(
    tool: string,
    args: Record<string, unknown> = {},
    successMsg?: string,
    lockUi = true
  ) => {
    if (lockUi) setBusy(true)
    try {
      const r = await window.directStudio.callTool<T>(tool, args)
      if (!r.ok) {
        notify(r.error || `${tool} 执行失败`, true)
        return null
      }
      await refreshState()
      if (successMsg) notify(successMsg)
      return r.data || ({} as T)
    } finally {
      if (lockUi) setBusy(false)
    }
  }, [notify, refreshState])

  // Keyboard shortcuts
  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') {
        if (mcpModalConfigs || showTemplatesModal || auditReport || showTelaModal || showGenModal || showAboutModal || kittyModalData) {
          e.preventDefault()
          setMcpModalConfigs(null)
          setShowTemplatesModal(false)
          setAuditReport(null)
          setShowTelaModal(false)
          setShowGenModal(false)
          setShowAboutModal(false)
          setKittyModalData(null)
        }
      } else if (e.ctrlKey && e.key.toLowerCase() === 'z' && !e.shiftKey) {
        e.preventDefault()
        void runAction('history', { action: 'undo' }, '已撤销', false)
      } else if (e.ctrlKey && (e.key.toLowerCase() === 'y' || (e.shiftKey && e.key.toLowerCase() === 'z'))) {
        e.preventDefault()
        void runAction('history', { action: 'redo' }, '已重做', false)
      } else if (e.ctrlKey && e.key.toLowerCase() === 's') {
        e.preventDefault()
        void runAction('save_studio_project', {}, '工程已保存', false)
      }
    }
    window.addEventListener('keydown', onKey)
    return () => window.removeEventListener('keydown', onKey)
  }, [runAction, mcpModalConfigs, showTemplatesModal, auditReport, showTelaModal, showGenModal, showAboutModal, kittyModalData])

  const handleInspectKitty = async (args: { assetId?: string; shotId?: string; path?: string; title: string }) => {
    const r = await runAction<{
      width: number
      height: number
      kittyOk?: boolean
      kittyBytes?: number
      kittyChunks?: number
      kittySequence?: string
      cliCommand?: string
      terminalKittySupported?: boolean
      kittyError?: string
    }>('inspect_asset_frame', {
      ...(args.assetId ? { assetId: args.assetId } : {}),
      ...(args.shotId ? { shotId: args.shotId } : {}),
      ...(args.path ? { path: args.path } : {}),
      kittyPreview: true,
      kittyCols: 60
    })
    if (!r) return
    if (!r.kittyOk || !r.kittySequence) {
      notify(r.kittyError || '生成 Kitty Graphics 序列失败', true)
      return
    }
    setKittyModalData({
      title: args.title,
      width: r.width,
      height: r.height,
      kittyBytes: r.kittyBytes || 0,
      kittyChunks: r.kittyChunks || 0,
      kittySequence: r.kittySequence,
      cliCommand: r.cliCommand || '',
      terminalKittySupported: Boolean(r.terminalKittySupported)
    })
  }

  const project = state?.project
  const shots = project?.shots || []
  const assets = project?.assets || []
  const uiState = state?.uiState
  const selectedShot = shots.find((s) => s.id === uiState?.selectedShotId) || shots[0] || null

  const handleOpenProject = async () => {
    const p = await window.directStudio.pickFile({
      title: '打开 DirectStudio 工程或便携包 (.dstudio / .dstudio.zip)',
      filters: [{ name: 'DirectStudio Project & Bundle', extensions: ['dstudio', 'zip', 'json'] }]
    })
    if (p) await runAction('open_studio_project', { path: p }, `已打开工程: ${p}`)
  }

  const handleSaveProject = async () => {
    let target = state?.projectFilePath
    if (!target) {
      target = await window.directStudio.saveFile({
        title: '保存 DirectStudio 工程',
        defaultPath: 'project.dstudio',
        filters: [{ name: 'DirectStudio Project', extensions: ['dstudio'] }]
      }) || undefined
    }
    if (target) await runAction('save_studio_project', { path: target }, `已保存: ${target}`)
  }

  const handleExportBundle = async () => {
    const target = await window.directStudio.saveFile({
      title: '导出自包含便携工程包 (.dstudio.zip)',
      defaultPath: `${(project?.name || 'directstudio_project').replace(/[^a-zA-Z0-9_\-\u4e00-\u9fa5]/g, '_')}.dstudio.zip`,
      filters: [{ name: 'DirectStudio Portable Bundle', extensions: ['zip'] }]
    })
    if (target) {
      await runAction('save_studio_project', { path: target, bundle: true, includeTakes: true }, `已导出便携工程包: ${target}`)
    }
  }

  const handleRunAudit = async (tier: QualityTier = 'draft') => {
    const r = await runAction<ProjectAuditReport>('lint_h3_prompt', { scope: 'project', tier }, undefined, false)
    if (r) {
      setContinuityStripPath('')
      setAuditReport(r)
    }
  }

  const handleImportAsset = async (kind: AssetKind) => {
    const p = await window.directStudio.pickFile({ title: '导入本地参考资产' })
    if (p) await runAction('import_asset', { path: p, kind }, '资产已导入')
  }

  const handleBindShot = async (asset: StudioAsset, role: 'first_frame' | 'last_frame' | 'ref' | 'motion') => {
    if (!selectedShot) return
    if (role === 'first_frame') {
      await runAction('bind_shot_refs', { shotId: selectedShot.id, firstFrameAssetId: asset.id }, `已绑定首帧: ${asset.name}`)
    } else if (role === 'last_frame') {
      await runAction('bind_shot_refs', { shotId: selectedShot.id, lastFrameAssetId: asset.id }, `已绑定尾帧: ${asset.name}`)
    } else if (role === 'motion') {
      await runAction('bind_shot_refs', { shotId: selectedShot.id, motionVideoAssetId: asset.id, motionVideoPath: asset.filePath }, undefined, false)
      await runAction('update_shot', { shotId: selectedShot.id, patch: { mode: 'motion2va' } }, `已设为参考动作视频 (Motion2VA): ${asset.name}`)
    } else {
      const nextRefs = [...selectedShot.refs, { assetId: asset.id, role: asset.kind === 'audio' ? 'audio' : asset.kind === 'refmod' ? 'refmod' : 'ref', sizeMode: 'match', strength: 0.85 }]
      await runAction('bind_shot_refs', { shotId: selectedShot.id, refs: nextRefs }, `已绑定参考槽: ${asset.name}`)
    }
  }

  const handleClearRef = async (shotId: string, role: 'first_frame' | 'last_frame' | 'motion' | 'ref_index', index?: number) => {
    const shot = shots.find((s) => s.id === shotId)
    if (!shot) return
    if (role === 'first_frame') {
      await runAction('bind_shot_refs', { shotId, firstFrameAssetId: '' }, '已清除首帧', false)
    } else if (role === 'last_frame') {
      await runAction('bind_shot_refs', { shotId, lastFrameAssetId: '' }, '已清除尾帧', false)
    } else if (role === 'motion') {
      await runAction('bind_shot_refs', { shotId, motionVideoAssetId: '', motionVideoPath: '' }, '已清除参考动作视频', false)
    } else if (role === 'ref_index' && typeof index === 'number') {
      const nextRefs = shot.refs.filter((_, i) => i !== index)
      await runAction('bind_shot_refs', { shotId, refs: nextRefs }, '已移除参考槽', false)
    }
  }

  const handlePickAndBindImage = async (shotId: string, role: 'first_frame' | 'last_frame' | 'ref') => {
    const p = await window.directStudio.pickFile({
      title: '选择本地参考图片',
      filters: [{ name: 'Images', extensions: ['png', 'jpg', 'jpeg', 'webp'] }]
    })
    if (!p) return
    const imp = await runAction<{ assetId: string }>('import_asset', { path: p, kind: role === 'first_frame' ? 'character' : 'scene' }, undefined, false)
    if (!imp?.assetId) return
    if (role === 'first_frame') {
      await runAction('bind_shot_refs', { shotId, firstFrameAssetId: imp.assetId }, '已导入并绑定首帧')
    } else if (role === 'last_frame') {
      await runAction('bind_shot_refs', { shotId, lastFrameAssetId: imp.assetId }, '已导入并绑定尾帧')
    } else {
      const shot = shots.find((s) => s.id === shotId)
      const nextRefs = [...(shot?.refs || []), { assetId: imp.assetId, role: 'ref', sizeMode: 'match', strength: 1.0 }]
      await runAction('bind_shot_refs', { shotId, refs: nextRefs }, '已导入并绑定参考图')
    }
  }

  const handlePickMotionVideo = async (shotId: string) => {
    const p = await window.directStudio.pickFile({
      title: '选择参考动作视频 (MP4 / MOV / MKV)',
      filters: [{ name: 'Videos', extensions: ['mp4', 'mov', 'mkv', 'webm'] }]
    })
    if (!p) return
    const imp = await runAction<{ assetId: string }>('import_asset', { path: p, kind: 'scene', name: `Motion_${p.split(/[\\/]/).pop()}` }, undefined, false)
    if (imp?.assetId) {
      await runAction('update_shot', { shotId, patch: { mode: 'motion2va', motionVideoAssetId: imp.assetId, motionVideoPath: p } }, '已导入并绑定参考动作视频')
    } else {
      await runAction('update_shot', { shotId, patch: { mode: 'motion2va', motionVideoPath: p } }, '已绑定本地参考动作视频')
    }
  }

  const handleSendToDirectCut = async () => {
    const p = await window.directStudio.saveFile({
      title: '导出至 DirectCut 精剪工程 (.room)',
      defaultPath: 'directstudio_export.room',
      filters: [{ name: 'DirectCut Project', extensions: ['room', 'dcut'] }]
    })
    if (!p) return
    const exp = await runAction<{ exportedShots: number; roomPath: string }>('export_to_directcut', { roomPath: p, verifyRoundtrip: true })
    if (!exp) return
    const op = await window.directStudio.callTool<{ directcutReachable: boolean; opened: boolean }>('open_in_directcut', { roomPath: p })
    if (op.ok && op.data?.directcutReachable && op.data?.opened) {
      notify(`已导出 ${exp.exportedShots} 镜并在运行中的 DirectCut 中自动打开!`)
    } else {
      notify(`已导出 .room (${exp.exportedShots} 镜) -> ${p}（可在 DirectCut 中直接打开）`)
    }
  }

  return (
    <div className="studio-shell">
      <TopBar
        projectName={project?.name || 'Untitled DirectStudio'}
        projectPath={state?.projectFilePath || ''}
        workspaceMode={workspaceMode}
        theme={theme}
        canUndo={Boolean(state?.canUndo)}
        canRedo={Boolean(state?.canRedo)}
        busy={busy}
        hwStatus={hwStatus}
        mcpStatus={mcpStatus}
        byoaReadyCount={byoaAgents.filter((a) => a.installed).length}
        byoaDrawerOpen={showByoaDrawer}
        onChangeWorkspaceMode={(m) => setWorkspaceMode(m)}
        onToggleByoaDrawer={() => setShowByoaDrawer((v) => !v)}
        onNewProject={() => void runAction('new_studio_project', { name: '新建自媒体制片' }, '已新建工程')}
        onOpenTemplatesModal={() => setShowTemplatesModal(true)}
        onOpenProject={() => void handleOpenProject()}
        onSaveProject={() => void handleSaveProject()}
        onExportBundle={() => void handleExportBundle()}
        onUndo={() => void runAction('history', { action: 'undo' }, undefined, false)}
        onRedo={() => void runAction('history', { action: 'redo' }, undefined, false)}
        onToggleTheme={() => setTheme((t) => (t === 'dark' ? 'light' : 'dark'))}
        onOpenMcpModal={async () => {
          const [cfgs, hosts] = await Promise.all([
            window.directStudio.getAgentConfigs(),
            window.directStudio.detectAgentHosts().catch(() => [])
          ])
          setAgentHosts(hosts)
          setMcpModalConfigs(cfgs)
        }}
        onOpenTelaModal={() => {
          void refreshHardware()
          setShowTelaModal(true)
        }}
        onOpenAboutModal={() => setShowAboutModal(true)}
        onSendToDirectCut={() => void handleSendToDirectCut()}
      />

      {workspaceMode === 'canvas' ? (
        <CanvasStudioView
          graph={canvasGraph}
          subtitles={(project?.subtitles || []) as StudioSubtitleCue[]}
          busy={busy}
          onRefreshGraph={refreshCanvasGraph}
          onMutateGraph={async (ops, expectedRevision, quiet) => {
            const res = await runAction<StudioCanvasGraph>('mutate_canvas_graph', {
              ...ops,
              ...(expectedRevision !== undefined ? { expectedRevision } : {})
            }, quiet ? undefined : '画布已更新', false)
            if (res) {
              setCanvasGraph({ revision: res.revision, nodes: res.nodes || [], edges: res.edges || [] })
              return true
            }
            return false
          }}
          onOpenShot={(shotId) => {
            void runAction('set_studio_ui', { selectedShotId: shotId }, undefined, false)
            setWorkspaceMode('video')
          }}
          onSynthesizeAndLipSync={async (shotId, text, speaker) => {
            const vo = await runAction<{ outputPath: string; durationSec: number }>('synthesize_voiceover', {
              shotId,
              text,
              speaker,
              engine: 'auto',
              bindToShot: true,
              updateSubtitle: true
            }, undefined)
            if (!vo) return
            await runAction('apply_lip_sync', { shotId, tier: 'draft', async: true }, `已合成 ${vo.durationSec.toFixed(2)}s 配音并提交口型同步渲染`, false)
            await refreshCanvasGraph(false)
          }}
          onAutoSubtitles={async () => {
            const r = await runAction<{ cueCount: number }>('manage_subtitles', { action: 'auto_from_shots' })
            if (r) {
              notify(`已自动生成 ${r.cueCount} 条时间轴字幕`)
              await refreshCanvasGraph(false)
            }
          }}
          onExportSubtitledCut={async () => {
            const r = await runAction<{ outputPath: string; srtPath?: string; burnedSubtitles?: boolean }>('export_rough_cut', {
              burnSubtitles: true,
              embedSubtitles: true,
              normalizeLoudness: true
            })
            if (r) notify(`已导出带字幕成片: ${r.outputPath}`)
          }}
        />
      ) : workspaceMode === 'image' ? (
        <ImageStudioView
          assets={assets}
          selectedAssetId={uiState?.selectedAssetId || ''}
          hasSelectedShot={Boolean(selectedShot)}
          busy={busy}
          hwStatus={hwStatus}
          previewConfig={state?.previewConfig || null}
          livePreview={livePreview}
          onUpdatePreviewConfig={async (patch) => {
            await runAction('set_studio_ui', patch, undefined, false)
          }}
          onInspectKittyPreview={async (a) => {
            await handleInspectKitty({ assetId: a.id, title: a.name })
          }}
          onSelectAsset={(id) => void runAction('set_studio_ui', { selectedAssetId: id }, undefined, false)}
          onGenerateImage={async (params) => {
            const res = await runAction<{ assetId: string; wallSec?: number; peakVram?: string; model?: string; task?: string }>(
              'generate_asset_image',
              params,
              params.task && params.task !== 't2i'
                ? `图片编辑完成: ${params.name} (${params.model})`
                : `AI 生图完成: ${params.name} (${params.model})`
            )
            return res
          }}
          onImportLocalImage={async (imgKind) => {
            const p = await window.directStudio.pickFile({
              title: '选择要编辑的本地图片',
              filters: [{ name: 'Images', extensions: ['png', 'jpg', 'jpeg', 'webp'] }]
            })
            if (!p) return null
            const res = await runAction<{ assetId: string }>('import_asset', { path: p, kind: imgKind }, '已导入待编辑原图')
            if (!res?.assetId) return null
            const st = await window.directStudio.callTool<StudioStateSnapshot>('get_studio_state')
            const found = st.ok ? st.data?.project.assets.find((x) => x.id === res.assetId) || null : null
            return found
          }}
          onUpscaleAsset={async (asset, engine: UpscalerEngineId) => {
            const r = await runAction<{ outputPath: string; importedAssetId?: string }>(
              'upscale_media',
              { inputPath: asset.filePath, assetId: asset.id, engine, autoImport: true, async: false },
              `已完成 ${engine} 图片超分`
            )
            if (r?.importedAssetId) {
              await runAction('set_studio_ui', { selectedAssetId: r.importedAssetId }, undefined, false)
            }
          }}
          onOpenUpscaleWithAsset={(asset) => {
            setUpscalePreselectAssetId(asset.id)
            setWorkspaceMode('upscale')
          }}
          onBakeRefMod={async (a) => {
            await runAction('bake_refmod', { refAssetId: a.id, name: `rm_${a.name}`, description: a.prompt || a.name }, `RefMod 烘焙完成: ${a.name}`)
          }}
          onBindAsFirstFrame={async (a) => {
            await handleBindShot(a, 'first_frame')
          }}
          onCreateShotFromImage={async (a) => {
            const addRes = await runAction<{ shotId: string }>('add_shot', {
              title: a.name,
              mode: 'i2va',
              width: a.width > 0 ? a.width : 960,
              height: a.height > 0 ? a.height : 544,
              frames: 56,
              prompt: a.prompt || 'Warm sunlit cinematic scene with smooth natural movement and clean ambient sound.'
            })
            if (addRes?.shotId) {
              await runAction('bind_shot_refs', { shotId: addRes.shotId, firstFrameAssetId: a.id }, undefined, false)
              await runAction('set_studio_ui', { selectedShotId: addRes.shotId }, `已新建 I2VA 镜头并绑定首帧: ${a.name}`, false)
              setWorkspaceMode('video')
            }
          }}
          onOpenFolder={(p) => void window.directStudio.openPath(p)}
          onDeleteAsset={(id) => void runAction('delete_asset', { assetId: id }, '已移除资产')}
        />
      ) : workspaceMode === 'upscale' ? (
        <UpscaleStudioView
          assets={assets}
          shots={shots}
          preselectedAssetId={upscalePreselectAssetId}
          busy={busy}
          hwStatus={hwStatus}
          previewConfig={state?.previewConfig || null}
          livePreview={livePreview}
          onUpdatePreviewConfig={async (patch) => {
            await runAction('set_studio_ui', patch, undefined, false)
          }}
          onRunUpscale={async (req) => {
            const res = await runAction<UpscaleRunResult>(
              'upscale_media',
              {
                inputPath: req.inputPath,
                ...(req.assetId ? { assetId: req.assetId } : {}),
                engine: req.engine,
                ...(req.scale ? { scale: req.scale } : {}),
                quant: req.quant,
                ...(req.colorFix ? { colorFix: req.colorFix } : {}),
                ...(req.interval ? { interval: req.interval } : {}),
                ...(req.detail !== undefined ? { detail: req.detail } : {}),
                ...(req.batch ? { batch: req.batch } : {}),
                ...(req.overlap ? { overlap: req.overlap } : {}),
                ...(req.tile ? { tile: req.tile } : {}),
                ...(req.tileOverlap ? { tileOverlap: req.tileOverlap } : {}),
                ...(req.noise !== undefined ? { noise: req.noise } : {}),
                ...(req.seed ? { seed: req.seed } : {}),
                vramBudget: req.vramBudget,
                autoImport: req.autoImport,
                async: false
              },
              `超分完成 (${req.engine})`
            )
            return res
          }}
          onInspectKittyPath={async (filePath, title) => {
            await handleInspectKitty({ path: filePath, title })
          }}
          onCreateShotFromUpscaledImage={async (filePath, title, w, h) => {
            const imp = await runAction<{ assetId: string }>('import_asset', {
              path: filePath,
              kind: 'scene',
              name: title.slice(0, 40)
            })
            const addRes = await runAction<{ shotId: string }>('add_shot', {
              title: title.slice(0, 40),
              mode: 'i2va',
              width: w > 0 ? w : 1920,
              height: h > 0 ? h : 1088,
              frames: 56,
              prompt: 'Crisp high-resolution sunlit scene with smooth natural camera movement and ambient sound.'
            })
            if (addRes?.shotId && imp?.assetId) {
              await runAction('bind_shot_refs', { shotId: addRes.shotId, firstFrameAssetId: imp.assetId }, undefined, false)
              await runAction('set_studio_ui', { selectedShotId: addRes.shotId }, '已以超分图新建 I2VA 镜头并切回制片', false)
              setWorkspaceMode('video')
            }
          }}
          onOpenFolder={(p) => void window.directStudio.openPath(p)}
        />
      ) : (
        <>
          <main className="workspace-main">
            <AssetSidebar
              assets={assets}
              selectedAssetId={uiState?.selectedAssetId || ''}
              hasSelectedShot={Boolean(selectedShot)}
              busy={busy}
              onSelectAsset={(id) => void runAction('set_studio_ui', { selectedAssetId: id }, undefined, false)}
              onImportAsset={(k) => void handleImportAsset(k)}
              onOpenGenModal={() => setShowGenModal(true)}
              onBakeRefMod={(a) => void runAction('bake_refmod', { refAssetId: a.id, name: `rm_${a.name}`, description: a.prompt || a.name }, `RefMod 烘焙完成: ${a.name}`)}
              onBindShot={(a, role) => void handleBindShot(a, role)}
              onDeleteAsset={(id) => void runAction('delete_asset', { assetId: id }, '已移除资产')}
            />

            <MonitorStage
              shot={selectedShot}
              busy={busy}
              leftTakeId={uiState?.leftTakeId || ''}
              rightTakeId={uiState?.rightTakeId || ''}
              livePreview={livePreview}
              onSelectTake={(tid) => selectedShot && void runAction('manage_takes', { shotId: selectedShot.id, action: 'set_active', takeId: tid }, undefined, false)}
              onSetCompareTakes={(l, r) => void runAction('set_studio_ui', { leftTakeId: l, rightTakeId: r }, undefined, false)}
              onUpscaleTake={(engine) => selectedShot && void runAction('upscale_media', { shotId: selectedShot.id, engine, async: true }, `已入队 ${engine} 隔离超分`, false)}
              onContactSheet={async () => {
                if (!selectedShot) return
                const r = await runAction<{ outputPath: string }>('get_shot_contact_sheet', { shotId: selectedShot.id, cols: 3, rows: 2 })
                if (r?.outputPath) notify(`3×2 接触表已生成: ${r.outputPath}`)
              }}
              onVerifyQa={async () => {
                if (!selectedShot) return
                const r = await runAction<{ pass: boolean; width: number; height: number; avDriftMs: number; decodeXerrorOk: boolean }>('verify_media_qa', { shotId: selectedShot.id })
                if (r) notify(`QA ${r.pass ? 'PASS' : 'FAIL'} · ${r.width}×${r.height} · Drift=${r.avDriftMs}ms · XError=${r.decodeXerrorOk}`, !r.pass)
              }}
              onInspectKitty={() => selectedShot && void handleInspectKitty({ shotId: selectedShot.id, title: `${selectedShot.code} · ${selectedShot.title}` })}
              onOpenFolder={(p) => void window.directStudio.openPath(p)}
            />

            <ShotInspector
              shot={selectedShot}
              shots={shots}
              assets={assets}
              hwStatus={hwStatus}
              busy={busy}
              onPatchShot={async (shotId, patch) => { await runAction('update_shot', { shotId, patch }, undefined, false) }}
              onBindRefs={async (shotId, refs) => { await runAction('bind_shot_refs', { shotId, refs }, undefined, false) }}
              onClearRef={handleClearRef}
              onPickAndBindImage={handlePickAndBindImage}
              onPickMotionVideo={handlePickMotionVideo}
              onRenderDraft={(shotId) => void runAction('render_shot_draft', { shotId, async: true }, '已提交 Draft 草稿渲染队列', false)}
              onRefineShot={(shotId, tier: QualityTier) => void runAction('refine_shot', { shotId, tier, async: true }, `已提交 ${tier} 精修队列`, false)}
            />
          </main>

          <StoryboardDock
            shots={shots}
            selectedShotId={selectedShot?.id || ''}
            viewMode={uiState?.viewMode || 'storyboard'}
            jobs={jobs}
            busy={busy}
            onChangeView={(m) => void runAction('set_studio_ui', { viewMode: m }, undefined, false)}
            onSelectShot={(id) => void runAction('set_studio_ui', { selectedShotId: id }, undefined, false)}
            onAddShot={async () => {
              const r = await runAction<{ shotId: string }>('add_shot', {
                title: `镜头 ${shots.length + 1}`,
                mode: 'fl2va',
                frames: 56,
                prompt: 'Warm sunlit cinematic scene with smooth natural movement and clean ambient sound.'
              })
              if (r?.shotId) await runAction('set_studio_ui', { selectedShotId: r.shotId }, undefined, false)
            }}
            onDeleteShot={(id) => void runAction('delete_shots', { shotIds: [id] }, '已删除镜头')}
            onMoveShot={async (id, delta) => {
              const idx = shots.findIndex((s) => s.id === id)
              if (idx < 0 || idx + delta < 0 || idx + delta >= shots.length) return
              const order = shots.map((s) => s.id)
              const [item] = order.splice(idx, 1)
              order.splice(idx + delta, 0, item)
              await runAction('reorder_shots', { orderedShotIds: order })
            }}
            onOpenAuditModal={() => void handleRunAudit('draft')}
            onBatchDraft={() => void runAction('batch_render_shots', { tier: 'draft', reuseUnchanged: true, wait: false }, '已智能入队 Draft 队列（跳过未改动）', false)}
            onExportRoughCut={async () => {
              const r = await runAction<{ outputPath: string; durationSec: number; avDriftMs: number }>('export_rough_cut', {})
              if (r) notify(`48kHz 粗剪拼装完成 (${r.durationSec.toFixed(2)}s, Drift=${r.avDriftMs}ms): ${r.outputPath}`)
            }}
            onCancelJob={(jid) => void runAction('cancel_job', { jobId: jid }, '已取消任务', false)}
          />
        </>
      )}

      <ByoaDirectorDrawer
        open={showByoaDrawer}
        projectSummary={`${project?.name || 'Untitled'} · ${assets.length} assets · ${shots.length} shots`}
        onClose={() => setShowByoaDrawer(false)}
        onRefreshWorkspace={async () => {
          await refreshState()
          await refreshCanvasGraph(false)
        }}
        onNotify={notify}
      />

      {mcpModalConfigs && (
        <div className="modal-backdrop" onClick={() => setMcpModalConfigs(null)}>
          <div className="modal-card" data-testid="modal-mcp" onClick={(e) => e.stopPropagation()}>
            <div className="panel-header">
              <span className="panel-title">一键接入 AI 智能体 (44/44 MCP 全可控 · 12 宿主)</span>
              <button className="btn btn-xs" onClick={() => setMcpModalConfigs(null)}>关闭</button>
            </div>
            <div className="modal-body">
              {agentHosts.length > 0 && (
                <div style={{ marginBottom: 14, padding: 10, borderRadius: 8, border: '1px solid var(--border)', background: 'rgba(255,255,255,0.02)' }}>
                  <div style={{ fontWeight: 700, marginBottom: 8, fontSize: 12 }}>🤖 一键自动写入本地 Coding Agent MCP 配置与导演技能（支持 7 项标准 MCP Resources）</div>
                  <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 6 }}>
                    {agentHosts.map((h) => (
                      <div key={h.host} style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', padding: '5px 8px', borderRadius: 6, border: '1px solid var(--border)' }}>
                        <div style={{ minWidth: 0 }}>
                          <div style={{ fontSize: 11, fontWeight: 700 }}>{h.label}</div>
                          <div style={{ fontSize: 10, color: h.configured ? 'var(--green)' : 'var(--text-2)' }}>
                            {h.configured ? `✓ 已接入 (${h.transportMode})` : h.detected ? '已检测到宿主目录' : '未配置'}
                          </div>
                        </div>
                        <button
                          className="btn btn-xs btn-accent"
                          data-testid={`btn-setup-host-${h.host}`}
                          onClick={async () => {
                            const res = await window.directStudio.setupAgentHost(h.host, 'stdio', true)
                            if (res.ok) {
                              notify(`已为 ${res.label} 写入 DirectStudio MCP 与导演技能 (${res.transport})`)
                              setAgentHosts(await window.directStudio.detectAgentHosts())
                            } else {
                              notify(res.error || `写入 ${h.label} 配置失败`, true)
                            }
                          }}
                        >
                          一键接入
                        </button>
                      </div>
                    ))}
                  </div>
                  <div style={{ marginTop: 8, fontSize: 10.5, color: 'var(--text-2)' }}>
                    内置 MCP Resources：<code>directstudio://skills/director</code> · <code>short-drama</code> · <code>drama-byoa</code> · <code>motion2va</code> · <code>upscaler</code> · <code>project/current/state</code> · <code>project/current/canvas</code>
                  </div>
                </div>
              )}

              {Object.entries(mcpModalConfigs).map(([label, jsonTxt]) => (
                <div key={label} style={{ marginBottom: 14 }}>
                  <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: 6 }}>
                    <b>{label}</b>
                    <button
                      className="btn btn-xs btn-accent"
                      onClick={() => {
                        void window.directStudio.copyText(jsonTxt)
                        notify('已复制 MCP 配置到剪贴板')
                      }}
                    >
                      复制配置
                    </button>
                  </div>
                  <pre className="code-block">{jsonTxt}</pre>
                </div>
              ))}
            </div>
          </div>
        </div>
      )}

      {showTemplatesModal && (
        <div className="modal-backdrop" onClick={() => setShowTemplatesModal(false)}>
          <div className="modal-card" data-testid="modal-templates" style={{ maxWidth: 760 }} onClick={(e) => e.stopPropagation()}>
            <div className="panel-header">
              <span className="panel-title">📚 开箱剧种与工作流模板（一键创建本地 Tela 工程）</span>
              <button className="btn btn-xs" onClick={() => setShowTemplatesModal(false)}>关闭</button>
            </div>
            <div className="modal-body">
              <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 10 }}>
                {(state?.availableTemplates || STUDIO_TEMPLATES).map((tpl: StudioTemplateInfo) => (
                  <div key={tpl.id} style={{ padding: 10, borderRadius: 8, border: '1px solid var(--border)', display: 'flex', flexDirection: 'column', gap: 6 }}>
                    <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', gap: 6 }}>
                      <b style={{ fontSize: 12 }}>{tpl.name}</b>
                      <span className="status-pill" style={{ fontSize: 10, padding: '1px 6px' }}>{tpl.aspectRatio} · {tpl.resolution}</span>
                    </div>
                    <div style={{ fontSize: 11, color: 'var(--text-1)', lineHeight: 1.5 }}>{tpl.description}</div>
                    <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginTop: 'auto', paddingTop: 4 }}>
                      <span style={{ fontSize: 10, color: 'var(--text-2)' }}>{tpl.shotCount} 镜 · {tpl.tags.join(' / ')}</span>
                      <button
                        className="btn btn-xs btn-accent"
                        data-testid={`btn-use-template-${tpl.id}`}
                        disabled={busy}
                        onClick={async () => {
                          setShowTemplatesModal(false)
                          await runAction('new_studio_project', { templateId: tpl.id }, `已从模板创建: ${tpl.name}`)
                        }}
                      >
                        立即套用 →
                      </button>
                    </div>
                  </div>
                ))}
              </div>
            </div>
          </div>
        </div>
      )}

      {auditReport && (
        <div className="modal-backdrop" onClick={() => setAuditReport(null)}>
          <div className="modal-card" data-testid="modal-preflight-audit" style={{ maxWidth: 820 }} onClick={(e) => e.stopPropagation()}>
            <div className="panel-header">
              <span className="panel-title">🛡 发射前 5 维巡检与 SHA-256 增量复用报告</span>
              <div style={{ display: 'flex', gap: 6 }}>
                <button className="btn btn-xs" onClick={() => void handleRunAudit('draft')}>重新巡检</button>
                <button className="btn btn-xs" onClick={() => setAuditReport(null)}>关闭</button>
              </div>
            </div>
            <div className="modal-body">
              <div style={{ display: 'flex', flexWrap: 'wrap', gap: 8, marginBottom: 10 }}>
                <span className="status-pill">总镜头：{auditReport.totalShots} · 总时长：{auditReport.totalDurationSec.toFixed(2)}s</span>
                <span className="status-pill" style={{ color: 'var(--green)' }}>可增量复用：{auditReport.reusableShots}</span>
                <span className="status-pill">待渲染就绪：{auditReport.readyShots}</span>
                <span className="status-pill" style={{ color: auditReport.warningShots > 0 ? 'var(--amber)' : 'var(--text-2)' }}>警告：{auditReport.warningShots}</span>
                <span className="status-pill" style={{ color: auditReport.blockedShots > 0 ? 'var(--red)' : 'var(--green)' }}>阻塞：{auditReport.blockedShots}</span>
              </div>

              {auditReport.projectIssues.length > 0 && (
                <div className="lint-box" style={{ marginBottom: 10 }}>
                  {auditReport.projectIssues.map((iss, idx) => (
                    <div key={idx}>• [{iss.code}] {iss.message} — {iss.suggestion}</div>
                  ))}
                </div>
              )}

              <div style={{ display: 'flex', flexDirection: 'column', gap: 6, maxHeight: 280, overflowY: 'auto', marginBottom: 12 }}>
                {auditReport.shots.map((row) => {
                  const statusColor = row.status === 'blocked'
                    ? 'var(--red)'
                    : row.status === 'warning'
                      ? 'var(--amber)'
                      : row.status === 'reuse'
                        ? 'var(--green)'
                        : 'var(--text-1)'
                  const statusLabel = row.status === 'blocked'
                    ? '阻塞'
                    : row.status === 'warning'
                      ? '告警'
                      : row.status === 'reuse'
                        ? '可复用 Take'
                        : '就绪'
                  return (
                    <div key={row.shotId} style={{ padding: '6px 8px', borderRadius: 6, border: '1px solid var(--border)' }}>
                      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', fontSize: 11 }}>
                        <span><b>{row.shotCode}</b> · {row.title} ({row.mode}) · {row.durationSec.toFixed(2)}s</span>
                        <span style={{ color: statusColor, fontWeight: 700 }}>{statusLabel} · #{row.inputFingerprint.slice(0, 8)}</span>
                      </div>
                      {row.issues.map((iss, j) => (
                        <div key={j} style={{ fontSize: 10.5, color: iss.severity === 'error' ? 'var(--red)' : 'var(--amber)', marginTop: 3 }}>
                          [{iss.code}] {iss.message}（{iss.suggestion}）
                        </div>
                      ))}
                    </div>
                  )
                })}
              </div>

              {continuityStripPath && (
                <div style={{ marginBottom: 10 }}>
                  <div style={{ fontSize: 11, color: 'var(--text-1)', marginBottom: 4 }}>🎞 跨镜连戏对比条：{continuityStripPath}</div>
                  <img
                    src={window.directStudio.mediaUrl(continuityStripPath)}
                    alt="Continuity Strip"
                    style={{ width: '100%', maxHeight: 160, objectFit: 'contain', borderRadius: 6, border: '1px solid var(--border)' }}
                  />
                </div>
              )}

              <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', gap: 8 }}>
                <button
                  className="btn btn-xs"
                  data-testid="btn-continuity-strip"
                  disabled={busy}
                  onClick={async () => {
                    const r = await runAction<{ outputPath: string; frameCount: number }>('get_shot_contact_sheet', { mode: 'continuity_strip' })
                    if (r?.outputPath) {
                      setContinuityStripPath(r.outputPath)
                      notify(`已生成 ${r.frameCount} 镜连戏对比条`)
                    }
                  }}
                >
                  🎞 生成连戏对比条
                </button>
                <button
                  className="btn btn-accent"
                  data-testid="btn-audit-smart-batch"
                  disabled={busy || !auditReport.ok}
                  onClick={async () => {
                    setAuditReport(null)
                    const r = await runAction<{ queuedCount: number; reusedCount: number }>('batch_render_shots', {
                      tier: 'draft',
                      reuseUnchanged: true,
                      wait: false
                    })
                    if (r) notify(`智能入队完成：新建渲染 ${r.queuedCount} 镜，复用已验证 Take ${r.reusedCount} 镜`)
                  }}
                >
                  ⚡ 智能批量渲染（跳过 {auditReport.reusableShots} 个未改动镜头）
                </button>
              </div>
            </div>
          </div>
        </div>
      )}

      {showTelaModal && (
        <div className="modal-backdrop" onClick={() => setShowTelaModal(false)}>
          <div className="modal-card" data-testid="modal-tela" onClick={(e) => e.stopPropagation()}>
            <div className="panel-header">
              <span className="panel-title">Tela 引擎体检与常驻池管理</span>
              <button className="btn btn-xs" onClick={() => setShowTelaModal(false)}>关闭</button>
            </div>
            <div className="modal-body">
              <div style={{ marginBottom: 12, lineHeight: 1.7 }}>
                <div><b>GPU：</b>{hwStatus?.gpu?.name} ({hwStatus?.gpu?.totalVramMiB} MiB, sm_{hwStatus?.gpu?.smArch})</div>
                <div><b>Tela：</b>v{hwStatus?.telaVersion} ({hwStatus?.telaExe})</div>
                <div><b>调度模式：</b><span style={{ color: 'var(--green)', fontWeight: 700 }}>{hwStatus?.executionPlan?.mode}</span></div>
                <div style={{ color: 'var(--text-1)', fontSize: 11 }}>{hwStatus?.executionPlan?.rationale}</div>
              </div>
              <div className="kitty-bar" style={{ marginBottom: 12 }}>
                <label style={{ display: 'inline-flex', alignItems: 'center', gap: 6, cursor: 'pointer' }}>
                  <input
                    type="checkbox"
                    checked={(state?.previewConfig?.previewMode || 'on') !== 'off'}
                    onChange={(e) => void runAction('set_studio_ui', { previewMode: e.target.checked ? 'on' : 'off', previewProto: 'kitty' }, undefined, false)}
                  />
                  <span>启用 Inline Kitty Preview (<code>--preview on</code> + <code>TELA_PREVIEW_PROTO=kitty</code>)</span>
                </label>
                <span style={{ color: 'var(--text-1)' }}>
                  Scale: {state?.previewConfig?.previewScale ?? 1}×
                </span>
              </div>
              <div style={{ display: 'flex', flexWrap: 'wrap', gap: 8, marginBottom: 12 }}>
                <button
                  className="btn btn-accent"
                  data-testid="btn-warm-dual-serve"
                  disabled={busy}
                  onClick={async () => {
                    const r1 = await runAction('manage_tela_workers', { action: 'start', workerId: 'ideo_serve', preset: 'ideogram', port: 18781 }, undefined)
                    if (!r1) return
                    const r2 = await runAction('manage_tela_workers', { action: 'start', workerId: 'h3_serve', preset: 'h3_fl2va', port: 18782 }, '双池热机已就绪（生图 ~1.2s · H3 Draft 零冷启动）')
                    if (r2) await refreshHardware()
                  }}
                >
                  ⚡ 一键双池热机加速 (Ideogram + H3 Draft)
                </button>
                <button className="btn" disabled={busy} onClick={() => void runAction('manage_tela_workers', { action: 'start', workerId: 'ideo_serve', preset: 'ideogram', port: 18781 }, 'Ideogram 常驻池已就绪').then(refreshHardware)}>
                  仅启动 Ideogram 常驻
                </button>
                <button className="btn btn-purple" disabled={busy} onClick={() => void runAction('manage_tela_workers', { action: 'start', workerId: 'h3_serve', preset: 'h3_fl2va', port: 18782 }, 'H3 FL2VA 常驻池已就绪').then(refreshHardware)}>
                  仅启动 H3 常驻池
                </button>
                <button className="btn" disabled={busy} onClick={() => void runAction('manage_tela_workers', { action: 'stop_all' }, '已停止全部常驻进程').then(refreshHardware)}>
                  释放全部显存
                </button>
              </div>
              <div className="code-block" style={{ marginBottom: 10 }}>
                {JSON.stringify(hwStatus?.workers || [], null, 2)}
              </div>
              {hwStatus?.upscalerModels && hwStatus.upscalerModels.length > 0 && (
                <div>
                  <div style={{ fontWeight: 700, marginBottom: 6, fontSize: 12 }}>🔍 RelayVSR &amp; SeedVR2 超分权重自检</div>
                  <div style={{ display: 'flex', flexWrap: 'wrap', gap: 6 }}>
                    {hwStatus.upscalerModels.map((u) => (
                      <span key={u.id} className="status-pill" style={{ fontSize: 11 }}>
                        <span className={`dot ${u.available ? '' : 'warn'}`} />
                        <span>{u.label} ({u.available ? u.detectedQuant || 'INT8' : '缺失'})</span>
                      </span>
                    ))}
                  </div>
                </div>
              )}
            </div>
          </div>
        </div>
      )}

      {showGenModal && (
        <div className="modal-backdrop" onClick={() => setShowGenModal(false)}>
          <div className="modal-card" data-testid="modal-gen" onClick={(e) => e.stopPropagation()}>
            <div className="panel-header">
              <span className="panel-title">快速 AI 生图建卡</span>
              <div style={{ display: 'flex', gap: 6 }}>
                <button
                  className="btn btn-xs btn-purple"
                  onClick={() => {
                    setShowGenModal(false)
                    setWorkspaceMode('image')
                  }}
                >
                  打开完整 AI 绘图台 →
                </button>
                <button className="btn btn-xs" onClick={() => setShowGenModal(false)}>关闭</button>
              </div>
            </div>
            <div className="modal-body">
              <div className="grid-3">
                <div className="field">
                  <label className="field-label">生图模型</label>
                  <select className="select" data-testid="modal-gen-model" value={genModel} onChange={(e) => setGenModel(e.target.value as ImageModelId)}>
                    {(() => {
                      const list = hwStatus?.imageModels && hwStatus.imageModels.length > 0 ? hwStatus.imageModels : FALLBACK_IMAGE_MODELS
                      const primaryList = list.filter((m) => m.primary !== false && (m.id === 'ideogram_4_6' || m.id === 'h3_image'))
                      const extraList = list.filter((m) => !primaryList.includes(m))
                      return (
                        <>
                          <optgroup label="官方开源生图主力模型">
                            {primaryList.map((m) => (
                              <option key={m.id} value={m.id}>{m.label}{m.detectedQuant ? ` (${m.detectedQuant})` : ''}</option>
                            ))}
                          </optgroup>
                          {extraList.length > 0 && (
                            <optgroup label="扩展 / 视频同源静帧">
                              {extraList.map((m) => (
                                <option key={m.id} value={m.id}>{m.label}</option>
                              ))}
                            </optgroup>
                          )}
                        </>
                      )
                    })()}
                  </select>
                </div>
                <div className="field">
                  <label className="field-label">分辨率档位</label>
                  <select className="select" data-testid="modal-gen-res" value={genResTier} onChange={(e) => setGenResTier(e.target.value as Exclude<ImageResolutionTier, 'custom'>)}>
                    {IMAGE_RESOLUTION_TIERS.map((t) => (
                      <option key={t.id} value={t.id}>{t.label} ({t.hint})</option>
                    ))}
                  </select>
                </div>
                <div className="field">
                  <label className="field-label">宽高比</label>
                  <select className="select" data-testid="modal-gen-ratio" value={genRatio} onChange={(e) => setGenRatio(e.target.value as ImageAspectRatio)}>
                    {IMAGE_ASPECT_RATIOS.map((r) => {
                      const d = resolveImageDimensions(genResTier, r.id)
                      return (
                        <option key={r.id} value={r.id}>{r.label} ({d.width}×{d.height})</option>
                      )
                    })}
                  </select>
                </div>
              </div>
              <div className="grid-2">
                <div className="field">
                  <label className="field-label">三卡分类</label>
                  <select className="select" value={genKind} onChange={(e) => setGenKind(e.target.value as 'character' | 'prop' | 'scene')}>
                    <option value="character">角色卡</option>
                    <option value="prop">道具卡</option>
                    <option value="scene">场景空镜</option>
                  </select>
                </div>
                <div className="field">
                  <label className="field-label">资产名称</label>
                  <input className="input" value={genName} onChange={(e) => setGenName(e.target.value)} />
                </div>
              </div>
              <div className="field">
                <label className="field-label">生图提示词</label>
                <textarea className="textarea" value={genPrompt} onChange={(e) => setGenPrompt(e.target.value)} />
              </div>
              <div style={{ display: 'flex', justifyContent: 'flex-end', gap: 8 }}>
                <button className="btn" onClick={() => setShowGenModal(false)}>取消</button>
                <button
                  className="btn btn-accent"
                  disabled={busy || !genPrompt.trim()}
                  onClick={async () => {
                    setShowGenModal(false)
                    const dims = resolveImageDimensions(genResTier, genRatio)
                    await runAction('generate_asset_image', {
                      kind: genKind,
                      name: genName || 'Hero_Card',
                      model: genModel,
                      resolution: genResTier,
                      aspectRatio: genRatio,
                      prompt: genPrompt,
                      width: dims.width,
                      height: dims.height,
                      steps: genModel === 'h3_ref2va_still' ? 12 : 8,
                      useSkinLora: true
                    }, `AI 建卡完成: ${genName} (${dims.width}×${dims.height})`)
                  }}
                >
                  立即生成 {resolveImageDimensions(genResTier, genRatio).width}×{resolveImageDimensions(genResTier, genRatio).height} 底卡
                </button>
              </div>
            </div>
          </div>
        </div>
      )}

      {showAboutModal && (
        <div className="modal-backdrop" onClick={() => setShowAboutModal(false)}>
          <div className="modal-card" data-testid="modal-about" onClick={(e) => e.stopPropagation()}>
            <div className="panel-header">
              <span className="panel-title">关于 DirectStudio &amp; 开源许可声明</span>
              <button className="btn btn-xs" onClick={() => setShowAboutModal(false)}>关闭</button>
            </div>
            <div className="modal-body" style={{ lineHeight: 1.75 }}>
              <div><b>软件版本：</b>DirectStudio v1.0.0（DirectCut 同系列 C++20 AI 制片工作台）</div>
              <div><b>作者与版权：</b>Copyright (c) 2026 方知微 (Fang Zhiwei) / @superfang119</div>
              <div><b>开源协议：</b><code>GPL-3.0-or-later OR Commercial</code>（与 DirectCut 一致，见仓库根目录 <code>LICENSE</code> 与 <code>COMMERCIAL_LICENSE.md</code>）</div>
              <div style={{ marginTop: 8, color: 'var(--text-1)', fontSize: 12 }}>
                开源版遵循 GNU GPL v3.0 或更高版本；闭源商业集成或 OEM 分发须联系版权人获取商业授权。用户使用本软件创作导出的音视频成片及 <code>.dstudio</code> / <code>.room</code> 工程归创作者所有，不受 GPL 传染。
              </div>
              <div style={{ marginTop: 10, color: 'var(--text-1)', fontSize: 12 }}>
                <b>第三方合规声明：</b>核心动态链接 FFmpeg 9.1（GNU LGPL v3.0，未启用 GPL/nonfree 组件）；外部本地推理进程（Tela）与用户自备 AI 模型权重各自独立受其上游协议约束。
              </div>
            </div>
          </div>
        </div>
      )}

      {kittyModalData && (
        <div className="modal-backdrop" onClick={() => setKittyModalData(null)}>
          <div className="modal-card" data-testid="modal-kitty-preview" onClick={(e) => e.stopPropagation()}>
            <div className="panel-header">
              <span className="panel-title">🐱 Inline Kitty Graphics Protocol · {kittyModalData.title}</span>
              <button className="btn btn-xs" onClick={() => setKittyModalData(null)}>关闭</button>
            </div>
            <div className="modal-body" style={{ lineHeight: 1.7 }}>
              <div style={{ marginBottom: 8 }}>
                <b>分辨率：</b>{kittyModalData.width}×{kittyModalData.height} · <b>PNG 大小：</b>{(kittyModalData.kittyBytes / 1024).toFixed(1)} KiB · <b>4KB 分块数：</b>{kittyModalData.kittyChunks} chunks
              </div>
              <div style={{ marginBottom: 6, display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
                <b>CLI 终端内联渲染命令（Kitty / WezTerm / Ghostty）：</b>
                <button
                  className="btn btn-xs btn-accent"
                  onClick={() => {
                    void window.directStudio.copyText(kittyModalData.cliCommand)
                    notify('已复制 CLI Kitty 预览命令')
                  }}
                >
                  复制 CLI 命令
                </button>
              </div>
              <pre className="code-block" style={{ marginBottom: 10 }}>{kittyModalData.cliCommand}</pre>
              <div style={{ marginBottom: 6, display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
                <b>标准 Kitty APC 转义报文预览（<code>\x1b_G...;\x1b\\</code>）：</b>
                <button
                  className="btn btn-xs"
                  onClick={() => {
                    void window.directStudio.copyText(kittyModalData.kittySequence)
                    notify('已复制完整 Kitty Graphics 转义序列')
                  }}
                >
                  复制转义报文
                </button>
              </div>
              <pre className="code-block" style={{ maxHeight: 140, overflowY: 'auto' }}>
                {kittyModalData.kittySequence.replace(/\x1b/g, '\\x1b').slice(0, 320)}...
              </pre>
            </div>
          </div>
        </div>
      )}

      {toast && <div className={`toast ${toast.err ? 'err' : ''}`} data-testid="studio-toast">{toast.msg}</div>}
    </div>
  )
}
