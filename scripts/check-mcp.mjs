#!/usr/bin/env node
// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import { spawn } from 'node:child_process'
import { existsSync } from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const REPO_ROOT = path.resolve(__dirname, '..')

function locateCli() {
  const cands = [
    path.join(REPO_ROOT, 'native', 'build-studio', 'studio_cli', 'Release', 'directstudio-cli.exe'),
    path.join(REPO_ROOT, 'dist-studio', 'win-unpacked', 'resources', 'native', 'directstudio-cli.exe')
  ]
  for (const c of cands) {
    if (existsSync(c)) return c
  }
  throw new Error('directstudio-cli.exe not found; run pnpm build:native first')
}

async function checkHttp(url) {
  const post = async (body) => {
    const r = await fetch(url, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body)
    })
    if (!r.ok) throw new Error(`HTTP ${r.status} on ${url}`)
    return r.json()
  }

  const init = await post({ jsonrpc: '2.0', id: 1, method: 'initialize', params: { protocolVersion: '2025-03-26' } })
  const tools = await post({ jsonrpc: '2.0', id: 2, method: 'tools/list' })
  const resources = await post({ jsonrpc: '2.0', id: 3, method: 'resources/list' })
  const readDir = await post({ jsonrpc: '2.0', id: 4, method: 'resources/read', params: { uri: 'directstudio://skills/director' } })
  const readState = await post({ jsonrpc: '2.0', id: 5, method: 'resources/read', params: { uri: 'directstudio://project/current/state' } })
  const readByoa = await post({ jsonrpc: '2.0', id: 6, method: 'resources/read', params: { uri: 'directstudio://skills/drama-byoa' } })
  const readCanvas = await post({ jsonrpc: '2.0', id: 7, method: 'resources/read', params: { uri: 'directstudio://project/current/canvas' } })

  verifyPayloads(init, tools, resources, readDir, readState, readByoa, readCanvas)
}

async function checkStdio(cliExe) {
  const child = spawn(cliExe, ['--mcp'], { stdio: ['pipe', 'pipe', 'pipe'] })
  const replies = new Map()
  let buf = ''

  child.stdout.on('data', (chunk) => {
    buf += chunk.toString('utf-8')
    const lines = buf.split('\n')
    buf = lines.pop() || ''
    for (const ln of lines) {
      const t = ln.trim()
      if (!t) continue
      try {
        const j = JSON.parse(t)
        if (j && j.id !== undefined) replies.set(j.id, j)
      } catch {
        // ignore non-JSON line
      }
    }
  })

  const waitReply = (id, timeoutMs = 8000) =>
    new Promise((resolve, reject) => {
      const start = Date.now()
      const timer = setInterval(() => {
        if (replies.has(id)) {
          clearInterval(timer)
          resolve(replies.get(id))
        } else if (Date.now() - start > timeoutMs) {
          clearInterval(timer)
          reject(new Error(`Timeout waiting for stdio MCP reply id=${id}`))
        }
      }, 20)
    })

  const send = (obj) => child.stdin.write(JSON.stringify(obj) + '\n')

  try {
    send({ jsonrpc: '2.0', id: 1, method: 'initialize', params: { protocolVersion: '2025-03-26' } })
    const init = await waitReply(1)
    send({ jsonrpc: '2.0', method: 'notifications/initialized' })

    send({ jsonrpc: '2.0', id: 2, method: 'tools/list' })
    const tools = await waitReply(2)

    send({ jsonrpc: '2.0', id: 3, method: 'resources/list' })
    const resources = await waitReply(3)

    send({ jsonrpc: '2.0', id: 4, method: 'resources/read', params: { uri: 'directstudio://skills/director' } })
    const readDir = await waitReply(4)

    send({ jsonrpc: '2.0', id: 5, method: 'resources/read', params: { uri: 'directstudio://project/current/state' } })
    const readState = await waitReply(5)

    send({ jsonrpc: '2.0', id: 6, method: 'resources/read', params: { uri: 'directstudio://skills/drama-byoa' } })
    const readByoa = await waitReply(6)

    send({ jsonrpc: '2.0', id: 7, method: 'resources/read', params: { uri: 'directstudio://project/current/canvas' } })
    const readCanvas = await waitReply(7)

    verifyPayloads(init, tools, resources, readDir, readState, readByoa, readCanvas)
  } finally {
    child.stdin.end()
    child.kill()
  }
}

function verifyPayloads(init, tools, resources, readDir, readState, readByoa, readCanvas) {
  if (init?.result?.serverInfo?.name !== 'directstudio') {
    throw new Error(`Unexpected serverInfo: ${JSON.stringify(init)}`)
  }
  if (!init?.result?.capabilities?.resources) {
    throw new Error('Server initialize missing capabilities.resources')
  }
  const tCount = tools?.result?.tools?.length || 0
  if (tCount !== 44) {
    throw new Error(`Expected 44 MCP tools, got ${tCount}`)
  }
  const rList = resources?.result?.resources || []
  if (rList.length !== 7) {
    throw new Error(`Expected 7 MCP resources, got ${rList.length}`)
  }
  const dirText = readDir?.result?.contents?.[0]?.text || ''
  if (!dirText.includes('CFG=1.0')) {
    throw new Error('Unexpected content for directstudio://skills/director')
  }
  const stateText = readState?.result?.contents?.[0]?.text || ''
  const parsedState = JSON.parse(stateText)
  if (!parsedState?.audit || typeof parsedState.shotCount !== 'number') {
    throw new Error('Unexpected JSON for directstudio://project/current/state')
  }
  const byoaText = readByoa?.result?.contents?.[0]?.text || ''
  if (!byoaText.includes('build_drama_workflow')) {
    throw new Error('Unexpected content for directstudio://skills/drama-byoa')
  }
  const canvasText = readCanvas?.result?.contents?.[0]?.text || ''
  const parsedCanvas = JSON.parse(canvasText)
  if (!parsedCanvas?.canvas || typeof parsedCanvas.canvas.revision !== 'number') {
    throw new Error('Unexpected JSON for directstudio://project/current/canvas')
  }
  console.log(`DIRECTSTUDIO MCP CHECK PASS (${tCount} tools, ${rList.length} resources)`)
}

const args = process.argv.slice(2)
const httpIdx = args.indexOf('--http')
const httpUrl = httpIdx >= 0 ? (args[httpIdx + 1] || 'http://127.0.0.1:47921/mcp') : ''

if (httpUrl) {
  await checkHttp(httpUrl)
} else {
  await checkStdio(locateCli())
}
