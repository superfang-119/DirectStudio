// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import { contextBridge, ipcRenderer } from 'electron'
import {
  buildMediaUrl,
  type AgentHostSetupResult,
  type AgentHostStatus,
  type ByoaAgentInfo,
  type ByoaStreamEvent,
  type McpStatus,
  type ToolCallResult
} from '../shared/studioTypes'

const api = {
  callTool: <T = Record<string, unknown>>(name: string, args: Record<string, unknown> = {}): Promise<ToolCallResult<T>> =>
    ipcRenderer.invoke('studio:callTool', name, args),
  getMcpStatus: (): Promise<McpStatus> => ipcRenderer.invoke('studio:getMcpStatus'),
  getAgentConfigs: (): Promise<Record<string, string>> => ipcRenderer.invoke('studio:getAgentConfigs'),
  detectAgentHosts: (): Promise<AgentHostStatus[]> => ipcRenderer.invoke('studio:detectAgentHosts'),
  setupAgentHost: (
    host: string,
    transport: 'stdio' | 'http' = 'stdio',
    installSkills = true
  ): Promise<AgentHostSetupResult> => ipcRenderer.invoke('studio:setupAgentHost', host, transport, installSkills),
  installAgentSkills: (host: string): Promise<{ ok: boolean; destDir: string; installed: string[]; error?: string }> =>
    ipcRenderer.invoke('studio:installAgentSkills', host),
  discoverByoaAgents: (): Promise<ByoaAgentInfo[]> => ipcRenderer.invoke('studio:discoverByoaAgents'),
  runByoaTurn: (opts: {
    agentId: string
    model?: string
    prompt: string
    projectSummary?: string
  }): Promise<{ ok: boolean; error?: string }> => ipcRenderer.invoke('studio:runByoaTurn', opts),
  cancelByoaTurn: (): Promise<boolean> => ipcRenderer.invoke('studio:cancelByoaTurn'),
  onByoaEvent: (cb: (evt: ByoaStreamEvent) => void): (() => void) => {
    const handler = (_evt: Electron.IpcRendererEvent, payload: ByoaStreamEvent) => cb(payload)
    ipcRenderer.on('studio:byoaEvent', handler)
    return () => ipcRenderer.removeListener('studio:byoaEvent', handler)
  },
  pickFile: (opts?: { title?: string; filters?: Array<{ name: string; extensions: string[] }> }): Promise<string | null> =>
    ipcRenderer.invoke('studio:pickFile', opts),
  saveFile: (opts?: { title?: string; defaultPath?: string; filters?: Array<{ name: string; extensions: string[] }> }): Promise<string | null> =>
    ipcRenderer.invoke('studio:saveFile', opts),
  openPath: (targetPath: string): Promise<boolean> => ipcRenderer.invoke('studio:openPath', targetPath),
  saveTempMask: (dataUrl: string): Promise<string | null> => ipcRenderer.invoke('studio:saveTempMask', dataUrl),
  copyText: (text: string): Promise<boolean> => ipcRenderer.invoke('studio:copyText', text),
  mediaUrl: (filePath: string): string => buildMediaUrl(filePath)
}

contextBridge.exposeInMainWorld('directStudio', api)
