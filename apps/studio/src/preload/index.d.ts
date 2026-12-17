// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import type {
  AgentHostSetupResult,
  AgentHostStatus,
  ByoaAgentInfo,
  ByoaStreamEvent,
  McpStatus,
  ToolCallResult
} from '../shared/studioTypes'

export interface DirectStudioApi {
  callTool<T = Record<string, unknown>>(name: string, args?: Record<string, unknown>): Promise<ToolCallResult<T>>
  getMcpStatus(): Promise<McpStatus>
  getAgentConfigs(): Promise<Record<string, string>>
  detectAgentHosts(): Promise<AgentHostStatus[]>
  setupAgentHost(host: string, transport?: 'stdio' | 'http', installSkills?: boolean): Promise<AgentHostSetupResult>
  installAgentSkills(host: string): Promise<{ ok: boolean; destDir: string; installed: string[]; error?: string }>
  discoverByoaAgents(): Promise<ByoaAgentInfo[]>
  runByoaTurn(opts: {
    agentId: string
    model?: string
    prompt: string
    projectSummary?: string
  }): Promise<{ ok: boolean; error?: string }>
  cancelByoaTurn(): Promise<boolean>
  onByoaEvent(cb: (evt: ByoaStreamEvent) => void): () => void
  pickFile(opts?: { title?: string; filters?: Array<{ name: string; extensions: string[] }> }): Promise<string | null>
  saveFile(opts?: { title?: string; defaultPath?: string; filters?: Array<{ name: string; extensions: string[] }> }): Promise<string | null>
  openPath(targetPath: string): Promise<boolean>
  saveTempMask(dataUrl: string): Promise<string | null>
  copyText(text: string): Promise<boolean>
  mediaUrl(filePath: string): string
}

declare global {
  interface Window {
    directStudio: DirectStudioApi
  }
}
