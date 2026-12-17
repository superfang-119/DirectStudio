// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import { app } from 'electron'
import { existsSync } from 'fs'
import { createRequire } from 'module'
import { dirname, resolve } from 'path'
import type { McpStatus, ToolCallResult } from '../shared/studioTypes'

interface StudioAddonModule {
  initEngine(workspaceDir?: string): { ok: boolean; workspaceDir: string }
  startMcpServer(port?: number): McpStatus & { ok: boolean }
  stopMcpServer(): boolean
  getMcpStatus(): McpStatus
  listToolsJson(): string
  callToolAsync(name: string, argsJson?: string): Promise<string>
  shutdownEngine(): boolean
}

const require = createRequire(import.meta.url)

function locateAddonPath(): string {
  const appPath = app?.getAppPath?.() || process.cwd()
  const cands = [
    process.env.DIRECTSTUDIO_ADDON_PATH || '',
    resolve(process.resourcesPath || '', 'native', 'directstudio_core.node'),
    resolve(appPath, '..', '..', 'native', 'build-studio-addon', 'Release', 'directstudio_core.node'),
    resolve(appPath, '..', 'native', 'build-studio-addon', 'Release', 'directstudio_core.node'),
    resolve(process.cwd(), 'native', 'build-studio-addon', 'Release', 'directstudio_core.node'),
    resolve(dirname(process.execPath), 'resources', 'native', 'directstudio_core.node')
  ].filter(Boolean)

  for (const p of cands) {
    if (existsSync(p)) return p
  }
  throw new Error(`Cannot locate directstudio_core.node. Searched:\n${cands.join('\n')}`)
}

export class StudioBridge {
  private addon: StudioAddonModule | null = null
  private addonPath = ''

  private configureBundledFfmpeg(): void {
    const appPath = app?.getAppPath?.() || process.cwd()
    const searchDirs = [
      resolve(process.resourcesPath || '', 'native'),
      resolve(appPath, '..', '..', 'third_party', 'ffmpeg', 'bin'),
      resolve(process.cwd(), 'third_party', 'ffmpeg', 'bin')
    ]
    if (!process.env.DIRECTCUT_FFMPEG) {
      for (const dir of searchDirs) {
        const cand = resolve(dir, 'ffmpeg.exe')
        if (existsSync(cand)) {
          process.env.DIRECTCUT_FFMPEG = cand
          break
        }
      }
    }
    if (!process.env.DIRECTCUT_FFPROBE) {
      for (const dir of searchDirs) {
        const cand = resolve(dir, 'ffprobe.exe')
        if (existsSync(cand)) {
          process.env.DIRECTCUT_FFPROBE = cand
          break
        }
      }
    }
  }

  ensureLoaded(workspaceDir?: string): StudioAddonModule {
    if (this.addon) return this.addon
    this.configureBundledFfmpeg()
    this.addonPath = locateAddonPath()
    const mod = require(this.addonPath) as StudioAddonModule
    mod.initEngine(workspaceDir || '')
    this.addon = mod
    return mod
  }

  startMcp(port = 47921): McpStatus & { ok: boolean } {
    const mod = this.ensureLoaded()
    return mod.startMcpServer(port)
  }

  getMcpStatus(): McpStatus {
    if (!this.addon) {
      return { running: false, port: 0, url: '', toolCount: 44 }
    }
    return this.addon.getMcpStatus()
  }

  async callTool<T = Record<string, unknown>>(name: string, args: Record<string, unknown> = {}): Promise<ToolCallResult<T>> {
    try {
      const mod = this.ensureLoaded()
      const raw = await mod.callToolAsync(name, JSON.stringify(args))
      const parsed = JSON.parse(raw) as { isError?: boolean; content?: Array<{ type: string; text?: string }> }
      const txt = parsed.content?.[0]?.text || '{}'
      let dataObj: unknown = {}
      try {
        dataObj = JSON.parse(txt)
      } catch {
        dataObj = { text: txt }
      }
      if (parsed.isError) {
        const errMsg = typeof (dataObj as { error?: unknown }).error === 'string'
          ? String((dataObj as { error: string }).error)
          : txt
        return { ok: false, error: errMsg }
      }
      return { ok: true, data: dataObj as T }
    } catch (err) {
      return { ok: false, error: err instanceof Error ? err.message : String(err) }
    }
  }

  locateCliExePath(): string {
    const appPath = app?.getAppPath?.() || process.cwd()
    const cands = [
      resolve(process.resourcesPath || '', 'native', 'directstudio-cli.exe'),
      resolve(appPath, '..', '..', 'native', 'build-studio', 'studio_cli', 'Release', 'directstudio-cli.exe'),
      resolve(process.cwd(), 'native', 'build-studio', 'studio_cli', 'Release', 'directstudio-cli.exe')
    ]
    for (const p of cands) {
      if (existsSync(p)) return p
    }
    return cands[1]
  }

  shutdown(): void {
    if (!this.addon) return
    try {
      this.addon.shutdownEngine()
    } catch {
      // Ignore during exit
    }
  }
}

export const studioBridge = new StudioBridge()
