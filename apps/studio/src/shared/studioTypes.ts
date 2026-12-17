// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

export type AssetKind = 'character' | 'prop' | 'scene' | 'refmod' | 'audio'
export type ShotMode = 'image' | 't2va' | 'i2va' | 'fl2va' | 'ref2va' | 'motion2va' | 'upscale_only'
export type QualityTier = 'draft' | 'balanced_latent_up' | 'native_1080p' | 'refine_7b'
export type JobStatus = 'queued' | 'running' | 'completed' | 'failed' | 'cancelled'
export type WorkspaceMode = 'video' | 'canvas' | 'image' | 'upscale'
export type UpscalerEngineId =
  | 'relayvsr_x2'
  | 'relayvsr_x4'
  | 'seedvr2_3b'
  | 'seedvr2_7b'
  | 'seedvr2_7b_sharp'
export type UpscalerColorFix = 'lab' | 'wavelet' | 'adain' | 'off'
export type UpscalerQuant = 'int8' | 'bf16'

export interface UpscalerModelDescriptor {
  id: UpscalerEngineId
  label: string
  family: 'relayvsr' | 'seedvr2'
  defaultScale: number
  supportsCustomScale: boolean
  supportsQuantSwitch: boolean
  supportsColorFix: boolean
  supportsInterval: boolean
  detectedQuant?: string
  description: string
  recommendedFor?: string
  checkpointPath: string
  resolvedCheckpoint?: string
  resolvedVae?: string
  missingFiles?: string[]
  available: boolean
}
export type ImageTaskMode = 't2i' | 'edit' | 'inpaint'
export type ImageModelId =
  | 'ideogram_4_6'
  | 'h3_image'
  | 'fasth3_omniref_still'
  | 'h3_fl2va_still'
  | 'h3_ref2va_still'
  | 'custom'
export type ImageResolutionTier = '720p' | '1k' | '1.5k' | '2k' | 'custom'
export type ImageAspectRatio = '1:1' | '16:9' | '9:16' | '3:4' | '4:3' | '2:3' | '3:2' | '21:9'
export type VideoResolutionTier = '480p' | '544p' | '768p' | '1080p' | 'custom'
export type VideoAspectRatio = '16:9' | '9:16' | '1:1' | '4:3' | '3:4' | '21:9'

export interface ImageModelDescriptor {
  id: ImageModelId
  label: string
  family: string
  primary?: boolean
  repoUrl?: string
  supportedVariants?: string[]
  detectedQuant?: string
  defaultSteps: number
  supportsSkinLora: boolean
  supportsRefs: boolean
  description: string
  checkpointPath: string
  resolvedCheckpoint?: string
  resolvedTextEncoder?: string
  resolvedVae?: string
  missingFiles?: string[]
  available: boolean
}

export interface DiscoveredModelInfo {
  name: string
  path: string
  source?: string
  family?: string
  sizeMb?: number
  canImage?: boolean
  canVideo?: boolean
}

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
  inputFingerprint?: string
  engineSummary: string
  createdAt: string
}

export interface ShotCutToNext {
  kind: 'action' | 'reaction' | ''
  leadOut: string
  nextFrame: string
  match: string
}

export interface StudioShot {
  id: string
  code: string
  title: string
  mode: ShotMode
  preferredTier: QualityTier
  prompt: string
  audioPrompt: string
  speaker?: string
  dialogue?: string
  width: number
  height: number
  videoResolution?: VideoResolutionTier
  videoAspectRatio?: VideoAspectRatio
  durationSec?: number
  frames: number
  fps: number
  steps: number
  seed: number
  spark: boolean
  generateAudio: boolean
  firstFrameAssetId?: string
  lastFrameAssetId?: string
  motionVideoAssetId?: string
  motionVideoPath?: string
  motionEngine?: 'omniref_motion' | 'controlnet_canny'
  motionStrength?: number
  motionEndPct?: number
  motionAudioMode?: 'forced' | 'generate' | 'none'
  refCacheDna?: boolean
  refs: ShotRefBinding[]
  dials: string[]
  loraPath?: string
  loraStrength?: number
  takes: ShotTake[]
  activeTakeId?: string
  sceneTag?: string
  cutToNext?: ShotCutToNext
  notes: string
}

export interface StudioCanvasNode {
  id: string
  kind: 'script' | 'character' | 'prop' | 'scene' | 'shot' | 'voice' | 'subtitle' | 'export' | string
  refId: string
  label: string
  x: number
  y: number
  width: number
  height: number
  data: Record<string, unknown>
}

export interface StudioCanvasEdge {
  id: string
  fromNodeId: string
  toNodeId: string
  port: 'ref' | 'first_frame' | 'last_frame' | 'audio' | 'flow' | 'subtitle' | string
}

export interface StudioCanvasGraph {
  revision: number
  nodes: StudioCanvasNode[]
  edges: StudioCanvasEdge[]
}

export interface StudioSubtitleCue {
  id: string
  shotId: string
  speaker: string
  text: string
  startSec: number
  endSec: number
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
  canvas?: StudioCanvasGraph
  subtitles?: StudioSubtitleCue[]
}

export interface StudioUiState {
  viewMode: 'storyboard' | 'timeline'
  selectedShotId: string
  selectedAssetId: string
  leftTakeId: string
  rightTakeId: string
}

export interface PreviewConfig {
  previewMode: 'off' | 'auto' | 'on'
  previewProto: 'kitty' | 'auto' | 'off'
  previewScale: number
  terminalKittySupported: boolean
}

export interface LivePreviewState {
  active: boolean
  stage: string
  stepText: string
  vramText: string
  computeText: string
  proto: string
  kittyFrameCount: number
  frameDataUrl: string
}

export interface StudioTemplateInfo {
  id: string
  name: string
  category: string
  aspectRatio: string
  resolution: string
  shotCount: number
  description: string
  tags: string[]
}

export interface AuditIssue {
  severity: 'error' | 'warning'
  code: string
  shotId: string
  shotCode: string
  message: string
  suggestion: string
}

export interface ShotAuditRow {
  shotId: string
  shotCode: string
  title: string
  mode: string
  status: 'reuse' | 'ready' | 'warning' | 'blocked'
  inputFingerprint: string
  reusableTakeId: string
  durationSec: number
  issues: AuditIssue[]
}

export interface ProjectAuditReport {
  ok: boolean
  tier: string
  totalShots: number
  reusableShots: number
  readyShots: number
  warningShots: number
  blockedShots: number
  totalDurationSec: number
  aspectRatios: string[]
  projectIssues: AuditIssue[]
  shots: ShotAuditRow[]
}

export interface AgentHostStatus {
  host: string
  label: string
  configPath: string
  detected: boolean
  configExists: boolean
  configured: boolean
  transportMode: string
}

export interface AgentHostSetupResult {
  ok: boolean
  host: string
  label: string
  transport: string
  configPath: string
  skillsInstalled?: boolean
  error?: string
}

export interface ByoaAgentInfo {
  id: string
  label: string
  binary: string
  installed: boolean
  resolvedPath: string
  defaultModels: string[]
  mcpConfigured: boolean
  mcpTransport: string
  description: string
}

export interface ByoaStreamEvent {
  type: 'start' | 'log' | 'assistant' | 'tool' | 'done' | 'error'
  agentId: string
  model?: string
  text: string
  exitCode?: number
  timestamp: string
}

export const STUDIO_TEMPLATES: StudioTemplateInfo[] = [
  {
    id: 'tpl_short_drama_9x16',
    name: '9:16 都市悬疑竖屏短剧 (3镜连戏)',
    category: 'short-drama',
    aspectRatio: '9:16',
    resolution: '544p',
    shotCount: 3,
    description: '开篇 3 秒钩子 + 同场正反打 action/reaction 连戏，适配竖屏短剧流快速验证。',
    tags: ['9:16 竖屏', '连戏', '短剧钩子']
  },
  {
    id: 'tpl_comic_16x9',
    name: '16:9 国风动画漫剧模板 (3镜)',
    category: 'comic-drama',
    aspectRatio: '16:9',
    resolution: '544p',
    shotCount: 3,
    description: '锐利工笔墨线 + 明亮日照长街与剑气动态，适合横屏国风动画漫剧。',
    tags: ['16:9 横屏', '漫剧', '国风']
  },
  {
    id: 'tpl_mv_stage',
    name: '16:9 音乐舞台 MV 快切模板 (3镜)',
    category: 'music-mv',
    aspectRatio: '16:9',
    resolution: '768p',
    shotCount: 3,
    description: '低饱和莫兰迪舞台配独立 5000K 追光、反应切镜不断律动，1.5–3s 快切节奏。',
    tags: ['MV 舞台', '快切', '768p']
  },
  {
    id: 'tpl_product_tvc',
    name: '9:16 商业产品广告模板 (3镜)',
    category: 'commercial',
    aspectRatio: '9:16',
    resolution: '768p',
    shotCount: 3,
    description: '清透日光棚拍开箱特写 + 手持产品口播节奏 + 质感收尾定格。',
    tags: ['TVC 广告', '手持特写', '清透日光']
  },
  {
    id: 'tpl_motion2va_dance',
    name: '9:16 动作参考驱动 (Motion2VA) 模板',
    category: 'motion-ref',
    aspectRatio: '9:16',
    resolution: '544p',
    shotCount: 2,
    description: 'OmniRef 0.25mp 与 Fun ControlNet 骨骼双路线动作复刻模板，可直接绑定参考舞蹈视频。',
    tags: ['Motion2VA', '动作复刻', 'ControlNet']
  },
  {
    id: 'tpl_ab_compare',
    name: '16:9 双规格对比评测模板 (2镜)',
    category: 'ab-test',
    aspectRatio: '16:9',
    resolution: '544p',
    shotCount: 2,
    description: '同一叙事提示词对比 T2VA 与 Ref2VA / 480p 与 768p 视觉与帧率表现。',
    tags: ['A/B 对比', '评测', '16:9']
  }
]

export interface StudioStateSnapshot {
  workspaceDir: string
  projectFilePath: string
  canUndo: boolean
  canRedo: boolean
  undoDepth: number
  uiState: StudioUiState
  availableTemplates?: StudioTemplateInfo[]
  previewConfig?: PreviewConfig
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
  imageModels?: ImageModelDescriptor[]
  upscalerModels?: UpscalerModelDescriptor[]
  videoCapabilities?: {
    t2va: boolean
    i2va: boolean
    fl2va: boolean
    ref2va: boolean
    motion2vaOmniref: boolean
    motion2vaControlnet: boolean
    controlnetUnionPath?: string
  }
  discoveredCheckpoints?: DiscoveredModelInfo[]
  discoveredLoras?: DiscoveredModelInfo[]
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

/** Converts duration in seconds (at `fps`, default 24) to the aligned H3 `17k + 5` frame count. */
export function framesFromDurationSec(durationSec: number, fps = 24): number {
  const effFps = fps > 0 ? fps : 24
  const clampedSec = Math.max(0.2, Math.min(20, durationSec))
  return alignH3Frames(Math.round(clampedSec * effFps))
}

/** Aligns width/height to a positive multiple of 32. */
export function alignDim32(dim: number): number {
  const clamped = Math.max(64, Math.round(dim))
  return Math.max(64, Math.floor((clamped + 16) / 32) * 32)
}

export const VIDEO_RESOLUTION_TIERS: Array<{ id: Exclude<VideoResolutionTier, 'custom'>; label: string; hint: string }> = [
  { id: '480p', label: '480p', hint: '极速抽卡' },
  { id: '544p', label: '544p', hint: '标准流畅' },
  { id: '768p', label: '768p', hint: '0.98MP黄金' },
  { id: '1080p', label: '1080p', hint: '全高清直出' }
]

export const VIDEO_ASPECT_RATIOS: Array<{ id: VideoAspectRatio; label: string; rw: number; rh: number }> = [
  { id: '16:9', label: '16:9', rw: 16, rh: 9 },
  { id: '9:16', label: '9:16', rw: 9, rh: 16 },
  { id: '1:1', label: '1:1', rw: 1, rh: 1 },
  { id: '4:3', label: '4:3', rw: 4, rh: 3 },
  { id: '3:4', label: '3:4', rw: 3, rh: 4 },
  { id: '21:9', label: '21:9', rw: 21, rh: 9 }
]

export const VIDEO_DURATION_PRESETS: Array<{ sec: number; label: string }> = [
  { sec: 2, label: '2s' },
  { sec: 3, label: '3s' },
  { sec: 5, label: '5s' },
  { sec: 8, label: '8s' },
  { sec: 10, label: '10s' },
  { sec: 15, label: '15s' }
]

const VIDEO_PRESET_MATRIX: Record<VideoAspectRatio, Record<Exclude<VideoResolutionTier, 'custom'>, [number, number]>> = {
  '16:9': { '480p': [832, 480], '544p': [960, 544],  '768p': [1344, 768],  '1080p': [1920, 1088] },
  '9:16': { '480p': [480, 832], '544p': [544, 960],  '768p': [768, 1344],  '1080p': [1088, 1920] },
  '1:1':  { '480p': [608, 608], '544p': [736, 736],  '768p': [992, 992],   '1080p': [1440, 1440] },
  '4:3':  { '480p': [704, 544], '544p': [832, 640],  '768p': [1152, 864],  '1080p': [1664, 1248] },
  '3:4':  { '480p': [544, 704], '544p': [640, 832],  '768p': [864, 1152],  '1080p': [1248, 1664] },
  '21:9': { '480p': [960, 416], '544p': [1120, 480], '768p': [1536, 640],  '1080p': [2176, 928] }
}

/** Resolves 32px-aligned (width, height) for a video resolution tier and aspect ratio. */
export function resolveVideoDimensions(
  tier: VideoResolutionTier,
  ratio: VideoAspectRatio
): { width: number; height: number } {
  const effectiveTier: Exclude<VideoResolutionTier, 'custom'> = tier === 'custom' ? '544p' : tier
  const pair = VIDEO_PRESET_MATRIX[ratio]?.[effectiveTier] || [960, 544]
  return { width: pair[0], height: pair[1] }
}

export const IMAGE_RESOLUTION_TIERS: Array<{ id: Exclude<ImageResolutionTier, 'custom'>; label: string; hint: string }> = [
  { id: '720p', label: '720p', hint: '极速预览' },
  { id: '1k', label: '1K', hint: '标准推荐' },
  { id: '1.5k', label: '1.5K', hint: '高清精绘' },
  { id: '2k', label: '2K', hint: '大画幅' }
]

export const IMAGE_ASPECT_RATIOS: Array<{ id: ImageAspectRatio; label: string; rw: number; rh: number }> = [
  { id: '1:1', label: '1:1', rw: 1, rh: 1 },
  { id: '16:9', label: '16:9', rw: 16, rh: 9 },
  { id: '9:16', label: '9:16', rw: 9, rh: 16 },
  { id: '3:4', label: '3:4', rw: 3, rh: 4 },
  { id: '4:3', label: '4:3', rw: 4, rh: 3 },
  { id: '2:3', label: '2:3', rw: 2, rh: 3 },
  { id: '3:2', label: '3:2', rw: 3, rh: 2 },
  { id: '21:9', label: '21:9', rw: 21, rh: 9 }
]

const IMAGE_PRESET_MATRIX: Record<ImageAspectRatio, Record<Exclude<ImageResolutionTier, 'custom'>, [number, number]>> = {
  '1:1':  { '720p': [768, 768],   '1k': [1024, 1024], '1.5k': [1344, 1344], '2k': [1536, 1536] },
  '16:9': { '720p': [1024, 576],  '1k': [1344, 768],  '1.5k': [1792, 1024], '2k': [2048, 1152] },
  '9:16': { '720p': [576, 1024],  '1k': [768, 1344],  '1.5k': [1024, 1792], '2k': [1152, 2048] },
  '3:4':  { '720p': [672, 896],   '1k': [896, 1184],  '1.5k': [1152, 1536], '2k': [1344, 1792] },
  '4:3':  { '720p': [896, 672],   '1k': [1184, 896],  '1.5k': [1536, 1152], '2k': [1792, 1344] },
  '2:3':  { '720p': [640, 960],   '1k': [832, 1248],  '1.5k': [1088, 1632], '2k': [1248, 1888] },
  '3:2':  { '720p': [960, 640],   '1k': [1248, 832],  '1.5k': [1632, 1088], '2k': [1888, 1248] },
  '21:9': { '720p': [1152, 512],  '1k': [1536, 672],  '1.5k': [2048, 896],  '2k': [2304, 992] }
}

/** Resolves 32px-aligned (width, height) for the selected resolution tier and aspect ratio. */
export function resolveImageDimensions(
  tier: ImageResolutionTier,
  ratio: ImageAspectRatio
): { width: number; height: number } {
  const effectiveTier: Exclude<ImageResolutionTier, 'custom'> = tier === 'custom' ? '1k' : tier
  const pair = IMAGE_PRESET_MATRIX[ratio]?.[effectiveTier] || [1024, 1024]
  return { width: pair[0], height: pair[1] }
}

export const FALLBACK_IMAGE_MODELS: ImageModelDescriptor[] = [
  {
    id: 'ideogram_4_6',
    label: 'Ideogram 4.6 dev',
    family: 'ideogram4',
    primary: true,
    repoUrl: 'https://huggingface.co/ideogram-ai/Ideogram-4.6-dev-Comfy',
    supportedVariants: ['int8_convrot', 'bf16'],
    detectedQuant: 'INT8',
    defaultSteps: 8,
    supportsSkinLora: true,
    supportsRefs: true,
    description: '官方 9.3B 文字排版、精准局部重绘与写实人像主力模型（需 Qwen3-VL-8B + FLUX.2 VAE）',
    checkpointPath: '',
    available: true
  },
  {
    id: 'h3_image',
    label: 'MiniMax-H3-Image',
    family: 'h3',
    primary: true,
    repoUrl: 'https://huggingface.co/Comfy-Org/MiniMax-H3-Image',
    supportedVariants: ['int8_convrot', 'bf16', 'w4a8', 'nvfp4'],
    detectedQuant: 'INT8',
    defaultSteps: 8,
    supportsSkinLora: false,
    supportsRefs: true,
    description: '官方 33.1B 原生高分辨率（最高 16MP）文生图与多图编辑主力模型（需 Qwen3-VL-32B + H3 Image VAE）',
    checkpointPath: '',
    available: true
  },
  {
    id: 'fasth3_omniref_still',
    label: 'FastH3 OmniRef 8-Step',
    family: 'h3',
    primary: false,
    defaultSteps: 8,
    supportsSkinLora: false,
    supportsRefs: true,
    description: '多参考图锁脸、角色换装与三卡融合静帧（8 步极速收敛）',
    checkpointPath: '',
    available: true
  },
  {
    id: 'h3_fl2va_still',
    label: 'H3 FL2VA 视频同源首帧',
    family: 'h3',
    primary: false,
    defaultSteps: 8,
    supportsSkinLora: false,
    supportsRefs: true,
    description: '首尾帧视频同源静态渲染，确保后续 I2VA/FL2VA 零风格跳变',
    checkpointPath: '',
    available: true
  },
  {
    id: 'h3_ref2va_still',
    label: 'H3 Ref2VA 满血静帧',
    family: 'h3',
    primary: false,
    defaultSteps: 12,
    supportsSkinLora: false,
    supportsRefs: true,
    description: '高动态主体控制与复杂多参考图构图（推荐 12 步）',
    checkpointPath: '',
    available: true
  }
]

export const FALLBACK_UPSCALER_MODELS: UpscalerModelDescriptor[] = [
  {
    id: 'relayvsr_x2',
    label: 'RelayVSR 2×',
    family: 'relayvsr',
    defaultScale: 2,
    supportsCustomScale: false,
    supportsQuantSwitch: true,
    supportsColorFix: false,
    supportsInterval: true,
    detectedQuant: 'INT8',
    description: '极速光流扩散 2 倍超分（3.1–3.8s 1080p，4.4 GiB 零损流式）',
    recommendedFor: '大场景/建筑/极速预演/4-6GB低显存',
    checkpointPath: '',
    available: true
  },
  {
    id: 'relayvsr_x4',
    label: 'RelayVSR 4× (4K)',
    family: 'relayvsr',
    defaultScale: 4,
    supportsCustomScale: false,
    supportsQuantSwitch: true,
    supportsColorFix: false,
    supportsInterval: true,
    detectedQuant: 'INT8',
    description: '6.98s 一步直出 3840×2176 真 4K 高清超分（Flash VAE x4）',
    recommendedFor: '直接从 544p/720p/1K 步进至 4K 母带',
    checkpointPath: '',
    available: true
  },
  {
    id: 'seedvr2_3b',
    label: 'SeedVR2 3B',
    family: 'seedvr2',
    defaultScale: 2,
    supportsCustomScale: true,
    supportsQuantSwitch: true,
    supportsColorFix: true,
    supportsInterval: false,
    detectedQuant: 'INT8',
    description: '轻量单步扩散图像/视频细节超分（支持 1.25×–4× 与色彩锁正）',
    recommendedFor: '2D静帧锐化与快速迭代（视频特写优先 7B）',
    checkpointPath: '',
    available: true
  },
  {
    id: 'seedvr2_7b',
    label: 'SeedVR2 7B',
    family: 'seedvr2',
    defaultScale: 2,
    supportsCustomScale: true,
    supportsQuantSwitch: true,
    supportsColorFix: true,
    supportsInterval: false,
    detectedQuant: 'INT8',
    description: '旗舰级 7B 真实毛发/毛孔/皮肤纹理重构（支持 lab/wavelet 零偏色锁色）',
    recommendedFor: '人像微距/主角特写/成片精修首选',
    checkpointPath: '',
    available: true
  },
  {
    id: 'seedvr2_7b_sharp',
    label: 'SeedVR2 7B Sharp',
    family: 'seedvr2',
    defaultScale: 2,
    supportsCustomScale: true,
    supportsQuantSwitch: true,
    supportsColorFix: true,
    supportsInterval: false,
    detectedQuant: 'INT8',
    description: '7B 高频锐化增强版（需额外放置完整 7B Sharp 权重文件）',
    recommendedFor: '极限高频细节与商业广告特写',
    checkpointPath: '',
    available: false
  }
]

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
