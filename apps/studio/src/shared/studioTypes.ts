// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

export type AssetKind = 'character' | 'prop' | 'scene' | 'refmod' | 'audio'
export type ShotMode = 'image' | 't2va' | 'i2va' | 'fl2va' | 'ref2va' | 'upscale_only'
export type QualityTier = 'draft' | 'balanced_latent_up' | 'native_1080p' | 'refine_7b'
export type JobStatus = 'queued' | 'running' | 'completed' | 'failed' | 'cancelled'

export interface StudioAsset {
  id: string
  kind: AssetKind
  name: string
  filePath: string
  relativePath?: string
  refmodPath?: string
  prompt: string
  tags: string[]
  width: number
  height: number
  duration: number
  hasAudio: boolean
}

export interface ShotRefBinding {
  assetId: string
  role: 'ref' | 'first_frame' | 'last_frame' | 'audio' | string
  sizeMode: 'match' | 'max' | 'prompt' | 'raw' | string
  strength: number
}

export interface ShotTake {
  id: string
  tier: QualityTier
  outputPath: string
  audioPath?: string
  seed: number
  width: number
  height: number
  frames: number
  durationSec: number
  wallSec: number
  peakVramGib: number
  hasAudio: boolean
  engineSummary: string
  createdAt: string
}

export interface StudioShot {
  id: string
  code: string
  title: string
  mode: ShotMode
  preferredTier: QualityTier
  prompt: string
  audioPrompt: string
  width: number
  height: number
  frames: number
  fps: number
  steps: number
  seed: number
  spark: boolean
  generateAudio: boolean
  firstFrameAssetId?: string
  lastFrameAssetId?: string
  refs: ShotRefBinding[]
  dials: string[]
  takes: ShotTake[]
  activeTakeId?: string
  notes: string
}

export interface StudioProject {
  version: number
  id: string
  name: string
  targetWidth: number
  targetHeight: number
  targetFps: number
  assets: StudioAsset[]
  shots: StudioShot[]
}

export interface StudioUiState {
  viewMode: 'storyboard' | 'timeline'
  selectedShotId: string
  selectedAssetId: string
  leftTakeId: string
  rightTakeId: string
}

export interface StudioStateSnapshot {
  workspaceDir: string
  projectFilePath: string
  canUndo: boolean
  canRedo: boolean
  undoDepth: number
  uiState: StudioUiState
  jobSummary: { running: number; queued: number; completed: number; failed: number }
  project: StudioProject
}

export interface RenderJob {
  jobId: string
  shotId: string
  label: string
  tier: QualityTier
  status: JobStatus
  outputPath: string
  logPath: string
  wallSec: number
  error: string
  perf?: {
    load?: string
    enc?: string
    dit?: string
    vae?: string
    total?: string
    peakVram?: string
    deloadDetected?: boolean
  }
}

export interface TelaWorkerInfo {
  workerId: string
  modelLabel: string
  port: number
  running: boolean
  ready: boolean
  logPath: string
}

export interface TelaHardwareStatus {
  telaExe: string
  telaVersion: string
  gpu: {
    ok: boolean
    name: string
    totalVramMiB: number
    freeVramMiB: number
    smArch: number
  }
  missingComponents: string[]
  executionPlan: {
    mode: string
    recommendedVramBudget: string
    allowConcurrentServeAndUpscale: boolean
    allowPixelUpscalerInServe: boolean
    rationale: string
  }
  workers: TelaWorkerInfo[]
  error: string
}

export interface McpStatus {
  running: boolean
  port: number
  url: string
  toolCount: number
}

export interface ToolCallResult<T = Record<string, unknown>> {
  ok: boolean
  data?: T
  error?: string
}

/** Aligns H3 frames to `17k + 5` inside [5, 362]. */
export function alignH3Frames(frames: number): number {
  const clamped = Math.max(5, Math.min(362, Math.round(frames)))
  const k = Math.max(0, Math.round((clamped - 5) / 17))
  return Math.max(5, Math.min(362, 17 * k + 5))
}

/** Aligns width/height to a positive multiple of 32. */
export function alignDim32(dim: number): number {
  const clamped = Math.max(64, Math.round(dim))
  return Math.max(64, Math.floor((clamped + 16) / 32) * 32)
}

const BANNED_CFG1_NEGATIVES = [
  'no music',
  'no background music',
  'no crying',
  'no text',
  'no subtitle',
  'without music',
  'without blur',
  'no crowd'
]

export function detectPromptWarnings(prompt: string, mode: ShotMode): string[] {
  const warnings: string[] = []
  const trimmed = prompt.trim()
  if (!trimmed) {
    warnings.push('提示词为空')
    return warnings
  }
  if (mode !== 'image') {
    const low = trimmed.toLowerCase()
    for (const phrase of BANNED_CFG1_NEGATIVES) {
      if (low.includes(phrase)) {
        warnings.push(`CFG=1.0 禁用负向词: "${phrase}"（请改写为正向现场声/画面描述）`)
      }
    }
    if (low.includes('...') && (trimmed.includes('"') || trimmed.includes('“'))) {
      warnings.push('16:9 下引号内含省略号易诱导底部烧录字幕，建议改为干净语句')
    }
  }
  return warnings
}

export function buildMediaUrl(filePath: string): string {
  if (!filePath) return ''
  return `studio-media://local?path=${encodeURIComponent(filePath)}`
}

export function isVideoPath(filePath: string): boolean {
  return /\.(mp4|mov|mkv|webm|avi)$/i.test(filePath)
}

export function buildAgentMcpConfigs(mcpUrl: string, cliExePath: string): Record<string, string> {
  const url = mcpUrl || 'http://127.0.0.1:47921/mcp'
  const httpConfig = {
    mcpServers: {
      directstudio: { url }
    }
  }
  const stdioConfig = {
    mcpServers: {
      directstudio: {
        command: cliExePath || 'directstudio-cli.exe',
        args: ['--mcp']
      }
    }
  }
  return {
    'Streamable HTTP (联动当前桌面界面 · 推荐)': JSON.stringify(httpConfig, null, 2),
    '无头 Stdio (Claude Code / Codex / Cursor / Antigravity)': JSON.stringify(stdioConfig, null, 2)
  }
}
