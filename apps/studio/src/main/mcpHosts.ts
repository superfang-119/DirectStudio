// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import { existsSync, mkdirSync, readFileSync, renameSync, writeFileSync } from 'fs'
import os from 'os'
import { dirname, join, resolve } from 'path'
import type { AgentHostSetupResult, AgentHostStatus } from '../shared/studioTypes'

const MCP_SERVER_NAME = 'directstudio'

interface HostMeta {
  id: 'agy' | 'claude' | 'claude-desktop' | 'codex' | 'cursor' | 'opencode'
  label: string
  key: 'mcpServers' | 'mcp_servers' | 'mcp'
  format: 'json' | 'toml'
}

const HOSTS: HostMeta[] = [
  { id: 'agy', label: 'Antigravity', key: 'mcpServers', format: 'json' },
  { id: 'claude', label: 'Claude Code', key: 'mcpServers', format: 'json' },
  { id: 'claude-desktop', label: 'Claude Desktop', key: 'mcpServers', format: 'json' },
  { id: 'codex', label: 'Codex CLI', key: 'mcp_servers', format: 'toml' },
  { id: 'cursor', label: 'Cursor', key: 'mcpServers', format: 'json' },
  { id: 'opencode', label: 'OpenCode', key: 'mcp', format: 'json' }
]

function defaultConfigPath(host: HostMeta['id']): string {
  const home = os.homedir()
  const appData = process.env.APPDATA || join(home, 'AppData', 'Roaming')
  switch (host) {
    case 'agy':
      return join(home, '.gemini', 'antigravity', 'mcp_config.json')
    case 'claude':
      return join(home, '.claude.json')
    case 'claude-desktop':
      return process.platform === 'darwin'
        ? join(home, 'Library', 'Application Support', 'Claude', 'claude_desktop_config.json')
        : join(appData, 'Claude', 'claude_desktop_config.json')
    case 'codex':
      return join(home, '.codex', 'config.toml')
    case 'cursor':
      return join(home, '.cursor', 'mcp.json')
    case 'opencode':
      return join(home, '.config', 'opencode', 'opencode.json')
  }
}

function escapeTomlString(s: string): string {
  return s.replace(/\\/g, '\\\\').replace(/"/g, '\\"')
}

function patchJsonMcp(raw: string, rootKey: string, entry: Record<string, unknown>): string {
  const obj: Record<string, unknown> = raw.trim() ? (JSON.parse(raw) as Record<string, unknown>) : {}
  const prev = obj[rootKey]
  const map: Record<string, unknown> =
    prev && typeof prev === 'object' && !Array.isArray(prev) ? { ...(prev as Record<string, unknown>) } : {}
  map[MCP_SERVER_NAME] = entry
  obj[rootKey] = map
  return JSON.stringify(obj, null, 2) + '\n'
}

function patchCodexToml(raw: string, cliExe: string, httpUrl: string, transport: 'stdio' | 'http'): string {
  const lines = raw.replace(/\r\n/g, '\n').split('\n')
  const kept: string[] = []
  let skipping = false
  for (const line of lines) {
    const t = line.trim()
    if (t.startsWith('[') && t.endsWith(']')) {
      if (t === `[mcp_servers.${MCP_SERVER_NAME}]` || t.startsWith(`[mcp_servers.${MCP_SERVER_NAME}.`)) {
        skipping = true
        continue
      }
      skipping = false
    }
    if (!skipping) kept.push(line)
  }
  while (kept.length > 0 && kept[kept.length - 1].trim() === '') kept.pop()
  if (kept.length > 0) kept.push('')
  kept.push(`[mcp_servers.${MCP_SERVER_NAME}]`)
  if (transport === 'http') {
    kept.push(`url = "${escapeTomlString(httpUrl)}"`)
  } else {
    kept.push(`command = "${escapeTomlString(cliExe)}"`)
    kept.push('args = ["--mcp"]')
  }
  kept.push('tool_timeout_sec = 1200')
  return kept.join('\n') + '\n'
}

export function detectAllAgentHosts(): AgentHostStatus[] {
  return HOSTS.map((meta) => {
    const configPath = defaultConfigPath(meta.id)
    const configExists = existsSync(configPath)
    const detected = configExists || existsSync(dirname(configPath))
    let configured = false
    let transportMode = ''
    if (configExists) {
      try {
        const raw = readFileSync(configPath, 'utf-8')
        if (meta.format === 'toml') {
          if (raw.includes(`[mcp_servers.${MCP_SERVER_NAME}]`)) {
            configured = true
            const sec = raw.split(`[mcp_servers.${MCP_SERVER_NAME}]`)[1]?.split('\n[')[0] || ''
            transportMode = sec.includes('url =') ? 'http' : 'stdio'
          }
        } else {
          const parsed = JSON.parse(raw) as Record<string, Record<string, Record<string, unknown>>>
          const entry = parsed?.[meta.key]?.[MCP_SERVER_NAME]
          if (entry && typeof entry === 'object') {
            configured = true
            transportMode = entry.url || entry.type === 'remote' ? 'http' : 'stdio'
          }
        }
      } catch {
        configured = false
      }
    }
    return {
      host: meta.id,
      label: meta.label,
      configPath,
      detected,
      configExists,
      configured,
      transportMode
    }
  })
}

export function configureAgentHost(
  hostId: string,
  transport: 'stdio' | 'http',
  cliExePath: string,
  httpUrl: string
): AgentHostSetupResult {
  const meta = HOSTS.find((h) => h.id === hostId)
  if (!meta) {
    return { ok: false, host: hostId, label: hostId, transport, configPath: '', error: `Unsupported host: ${hostId}` }
  }
  try {
    const configPath = resolve(defaultConfigPath(meta.id))
    const raw = existsSync(configPath) ? readFileSync(configPath, 'utf-8') : ''
    let next = ''
    if (meta.format === 'toml') {
      next = patchCodexToml(raw, cliExePath, httpUrl || 'http://127.0.0.1:47921/mcp', transport)
    } else if (meta.id === 'opencode') {
      const entry =
        transport === 'http'
          ? { type: 'remote', url: httpUrl || 'http://127.0.0.1:47921/mcp', enabled: true }
          : { type: 'local', command: [cliExePath, '--mcp'], enabled: true }
      next = patchJsonMcp(raw, meta.key, entry)
    } else {
      const entry =
        transport === 'http'
          ? { url: httpUrl || 'http://127.0.0.1:47921/mcp' }
          : { command: cliExePath, args: ['--mcp'] }
      next = patchJsonMcp(raw, meta.key, entry)
    }
    mkdirSync(dirname(configPath), { recursive: true })
    const tmp = `${configPath}.tmp_${process.pid}_${Date.now()}`
    writeFileSync(tmp, next, 'utf-8')
    renameSync(tmp, configPath)
    return { ok: true, host: meta.id, label: meta.label, transport, configPath }
  } catch (err) {
    return {
      ok: false,
      host: hostId,
      label: meta.label,
      transport,
      configPath: defaultConfigPath(meta.id),
      error: err instanceof Error ? err.message : String(err)
    }
  }
}
