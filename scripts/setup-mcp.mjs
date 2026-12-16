#!/usr/bin/env node
// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import { existsSync, mkdirSync, readFileSync, renameSync, writeFileSync } from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
export const REPO_ROOT = path.resolve(__dirname, '..')
export const DEFAULT_HTTP_ENDPOINT = 'http://127.0.0.1:47921/mcp'
export const MCP_SERVER_NAME = 'directstudio'

export const SUPPORTED_HOSTS = [
  { id: 'agy', label: 'Antigravity', key: 'mcpServers', format: 'json' },
  { id: 'claude', label: 'Claude Code', key: 'mcpServers', format: 'json' },
  { id: 'claude-desktop', label: 'Claude Desktop', key: 'mcpServers', format: 'json' },
  { id: 'codex', label: 'Codex CLI', key: 'mcp_servers', format: 'toml' },
  { id: 'cursor', label: 'Cursor', key: 'mcpServers', format: 'json' },
  { id: 'opencode', label: 'OpenCode', key: 'mcp', format: 'json' }
]

export function normalizeHost(raw = '') {
  const k = String(raw).trim().toLowerCase()
  if (k === 'antigravity') return 'agy'
  if (k === 'claude-code' || k === 'claudecode') return 'claude'
  if (k === 'claudedesktop' || k === 'claude_desktop') return 'claude-desktop'
  return k
}

export function locateCliExe(customCliPath) {
  if (customCliPath && existsSync(customCliPath)) return path.resolve(customCliPath)
  const cands = [
    path.join(REPO_ROOT, 'native', 'build-studio', 'studio_cli', 'Release', 'directstudio-cli.exe'),
    path.join(REPO_ROOT, 'dist-studio', 'win-unpacked', 'resources', 'native', 'directstudio-cli.exe')
  ]
  for (const c of cands) {
    if (existsSync(c)) return c
  }
  return cands[0]
}

export function defaultHostConfigPath(host, homeDir = os.homedir(), appDataDir = process.env.APPDATA || path.join(homeDir, 'AppData', 'Roaming')) {
  const h = normalizeHost(host)
  switch (h) {
    case 'agy':
      return path.join(homeDir, '.gemini', 'antigravity', 'mcp_config.json')
    case 'claude':
      return path.join(homeDir, '.claude.json')
    case 'claude-desktop':
      return process.platform === 'darwin'
        ? path.join(homeDir, 'Library', 'Application Support', 'Claude', 'claude_desktop_config.json')
        : path.join(appDataDir, 'Claude', 'claude_desktop_config.json')
    case 'codex':
      return path.join(homeDir, '.codex', 'config.toml')
    case 'cursor':
      return path.join(homeDir, '.cursor', 'mcp.json')
    case 'opencode':
      return path.join(homeDir, '.config', 'opencode', 'opencode.json')
    default:
      throw new Error(`Unsupported host "${host}". Supported: agy, claude, claude-desktop, codex, cursor, opencode`)
  }
}

export function buildDirectStudioEntry(host, transport = 'stdio', opts = {}) {
  const h = normalizeHost(host)
  const endpoint = opts.endpoint || DEFAULT_HTTP_ENDPOINT
  const cliExe = locateCliExe(opts.cliExe)
  if (h === 'opencode') {
    return transport === 'http'
      ? { type: 'remote', url: endpoint, enabled: true }
      : { type: 'local', command: [cliExe, '--mcp'], enabled: true }
  }
  if (transport === 'http') {
    return { url: endpoint }
  }
  return { command: cliExe, args: ['--mcp'] }
}

export function patchJsonMcpFile(rawText, rootKey, serverName, entry, uninstall = false) {
  let obj = {}
  const trimmed = String(rawText || '').trim()
  if (trimmed.length > 0) {
    obj = JSON.parse(trimmed)
    if (!obj || typeof obj !== 'object' || Array.isArray(obj)) {
      throw new Error('Existing JSON config root must be an object')
    }
  }
  if (!obj[rootKey] || typeof obj[rootKey] !== 'object' || Array.isArray(obj[rootKey])) {
    if (uninstall) {
      return JSON.stringify(obj, null, 2) + '\n'
    }
    obj[rootKey] = {}
  }
  if (uninstall) {
    delete obj[rootKey][serverName]
  } else {
    obj[rootKey][serverName] = entry
  }
  return JSON.stringify(obj, null, 2) + '\n'
}

function escapeTomlString(s) {
  return String(s).replace(/\\/g, '\\\\').replace(/"/g, '\\"')
}

export function patchCodexToml(rawText, serverName, entry, uninstall = false) {
  const lines = String(rawText || '').replace(/\r\n/g, '\n').split('\n')
  const sectionPrefix = `[mcp_servers.${serverName}`
  const kept = []
  let skipping = false
  for (const line of lines) {
    const t = line.trim()
    if (t.startsWith('[') && t.endsWith(']')) {
      if (t === `[mcp_servers.${serverName}]` || t.startsWith(`${sectionPrefix}.`)) {
        skipping = true
        continue
      }
      skipping = false
    }
    if (!skipping) kept.push(line)
  }

  while (kept.length > 0 && kept[kept.length - 1].trim() === '') {
    kept.pop()
  }

  if (!uninstall) {
    if (kept.length > 0) kept.push('')
    kept.push(`[mcp_servers.${serverName}]`)
    if (entry.url) {
      kept.push(`url = "${escapeTomlString(entry.url)}"`)
    } else {
      kept.push(`command = "${escapeTomlString(entry.command)}"`)
      const argsList = (entry.args || []).map((a) => `"${escapeTomlString(a)}"`).join(', ')
      kept.push(`args = [${argsList}]`)
    }
    kept.push('tool_timeout_sec = 1200')
  }

  return kept.join('\n') + (kept.length > 0 ? '\n' : '')
}

export function atomicWriteFile(filePath, content) {
  const dir = path.dirname(filePath)
  mkdirSync(dir, { recursive: true })
  const tmp = `${filePath}.tmp_${process.pid}_${Date.now()}`
  writeFileSync(tmp, content, 'utf-8')
  renameSync(tmp, filePath)
}

export function hasConfiguredEntry(rawText, host, serverName = MCP_SERVER_NAME) {
  const h = normalizeHost(host)
  const meta = SUPPORTED_HOSTS.find((x) => x.id === h)
  if (!meta || !rawText) return { configured: false, mode: '' }
  if (meta.format === 'toml') {
    const has = rawText.includes(`[mcp_servers.${serverName}]`)
    if (!has) return { configured: false, mode: '' }
    const section = rawText.split(`[mcp_servers.${serverName}]`)[1]?.split('\n[')[0] || ''
    return { configured: true, mode: section.includes('url =') ? 'http' : 'stdio' }
  }
  try {
    const parsed = JSON.parse(rawText)
    const entry = parsed?.[meta.key]?.[serverName]
    if (!entry || typeof entry !== 'object') return { configured: false, mode: '' }
    return { configured: true, mode: entry.url || entry.type === 'remote' ? 'http' : 'stdio' }
  } catch {
    return { configured: false, mode: '' }
  }
}

export function detectAgentHosts(opts = {}) {
  const homeDir = opts.homeDir || os.homedir()
  const appDataDir = opts.appDataDir || process.env.APPDATA || path.join(homeDir, 'AppData', 'Roaming')
  return SUPPORTED_HOSTS.map((meta) => {
    const configPath = defaultHostConfigPath(meta.id, homeDir, appDataDir)
    const exists = existsSync(configPath)
    const dirExists = existsSync(path.dirname(configPath))
    let status = { configured: false, mode: '' }
    if (exists) {
      try {
        status = hasConfiguredEntry(readFileSync(configPath, 'utf-8'), meta.id)
      } catch {
        status = { configured: false, mode: '' }
      }
    }
    return {
      host: meta.id,
      label: meta.label,
      configPath,
      detected: exists || dirExists,
      configExists: exists,
      configured: status.configured,
      transportMode: status.mode
    }
  })
}

export function setupAgentHost(rawHost, opts = {}) {
  const host = normalizeHost(rawHost)
  const meta = SUPPORTED_HOSTS.find((x) => x.id === host)
  if (!meta) {
    throw new Error(`Unsupported host "${rawHost}"`)
  }
  const transport = opts.transport === 'http' ? 'http' : 'stdio'
  const uninstall = Boolean(opts.uninstall)
  const dryRun = Boolean(opts.dryRun)
  const configPath = opts.configFile
    ? path.resolve(opts.configFile)
    : defaultHostConfigPath(host, opts.homeDir, opts.appDataDir)

  const existing = existsSync(configPath) ? readFileSync(configPath, 'utf-8') : ''
  const entry = buildDirectStudioEntry(host, transport, opts)
  const updated = meta.format === 'toml'
    ? patchCodexToml(existing, MCP_SERVER_NAME, entry, uninstall)
    : patchJsonMcpFile(existing, meta.key, MCP_SERVER_NAME, entry, uninstall)

  if (!dryRun) {
    atomicWriteFile(configPath, updated)
  }

  return {
    ok: true,
    host,
    label: meta.label,
    action: uninstall ? 'uninstalled' : 'configured',
    transport: uninstall ? '' : transport,
    configPath,
    dryRun,
    preview: updated
  }
}

function parseCliArgs(argv) {
  const out = {
    host: '',
    transport: 'stdio',
    endpoint: DEFAULT_HTTP_ENDPOINT,
    cliExe: '',
    configFile: '',
    auto: false,
    detect: false,
    dryRun: false,
    uninstall: false,
    json: false,
    help: false
  }
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i]
    const eq = a.startsWith('--') ? a.indexOf('=') : -1
    const flag = eq >= 0 ? a.slice(0, eq) : a
    const val = () => (eq >= 0 ? a.slice(eq + 1) : argv[++i] || '')
    switch (flag) {
      case '-h':
      case '--help':
        out.help = true
        break
      case '--host':
        out.host = val()
        break
      case '--transport':
        out.transport = val() === 'http' ? 'http' : 'stdio'
        break
      case '--endpoint':
        out.endpoint = val()
        break
      case '--cli':
        out.cliExe = val()
        break
      case '--config-file':
        out.configFile = val()
        break
      case '--auto':
        out.auto = true
        break
      case '--detect':
        out.detect = true
        break
      case '--dry-run':
        out.dryRun = true
        break
      case '--uninstall':
        out.uninstall = true
        break
      case '--json':
        out.json = true
        break
      default:
        break
    }
  }
  return out
}

function isMainScript() {
  if (!process.argv[1]) return false
  try {
    return pathToFileURL(path.resolve(process.argv[1])).href === import.meta.url
  } catch {
    return false
  }
}

if (isMainScript()) {
  const opts = parseCliArgs(process.argv.slice(2))
  if (opts.help) {
    console.log([
      'DirectStudio One-Click MCP Host Configurator',
      'Usage: pnpm setup:mcp -- --host <agy|claude|claude-desktop|codex|cursor|opencode> [--transport stdio|http] [--dry-run] [--uninstall]',
      '       pnpm setup:mcp -- --detect [--json]',
      '       pnpm setup:mcp -- --auto [--transport stdio|http] [--dry-run]'
    ].join('\n'))
    process.exit(0)
  }

  if (opts.detect || (!opts.host && !opts.auto)) {
    const hosts = detectAgentHosts()
    if (opts.json) {
      console.log(JSON.stringify({ ok: true, hosts }, null, 2))
    } else {
      for (const h of hosts) {
        console.log(`[${h.configured ? `CONFIGURED:${h.transportMode}` : h.detected ? 'DETECTED' : 'NOT_FOUND'}] ${h.host} (${h.label}) -> ${h.configPath}`)
      }
    }
    process.exit(0)
  }

  if (opts.auto) {
    const detected = detectAgentHosts().filter((h) => h.detected || h.configured)
    const results = detected.map((h) => setupAgentHost(h.host, opts))
    console.log(JSON.stringify({ ok: true, count: results.length, results }, null, 2))
    process.exit(0)
  }

  const res = setupAgentHost(opts.host, opts)
  if (opts.json) {
    console.log(JSON.stringify(res, null, 2))
  } else {
    console.log(`[OK] ${res.action} DirectStudio MCP (${res.transport || 'removed'}) for ${res.label} -> ${res.configPath}`)
  }
}
