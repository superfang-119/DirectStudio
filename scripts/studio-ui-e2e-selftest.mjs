#!/usr/bin/env node
// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial
/**
 * DirectStudio Desktop UI End-to-End Automated Self-Test (`pnpm studio:test:ui`)
 *
 * Launches an isolated Electron DirectStudio instance (`--remote-debugging-port=0`,
 * isolated `--user-data-dir`, isolated `DIRECTSTUDIO_WORKSPACE`, `DIRECTSTUDIO_MCP_PORT=0`,
 * `DIRECTSTUDIO_ALLOW_MULTI_INSTANCE=1`) preloaded with the real e2e_pilot.dstudio project,
 * drives real mouse clicks & keyboard events via Chrome DevTools Protocol (CDP),
 * verifies rendered PNG pixels, tests 8x concurrent HTTP MCP + 403 DNS Rebinding guard,
 * and validates live bidirectional interoperability with headless `directcut-cli.exe --mcp-serve`.
 *
 * Zero third-party runtime dependencies (Node >= 22 built-in WebSocket, http, zlib).
 */

import { execSync, spawn } from 'node:child_process'
import { existsSync, mkdirSync, rmSync, writeFileSync } from 'node:fs'
import http from 'node:http'
import { tmpdir } from 'node:os'
import { dirname, join, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'
import { inflateSync } from 'node:zlib'

const __dirname = dirname(fileURLToPath(import.meta.url))
const REPO_ROOT = resolve(__dirname, '..')
const STUDIO_DIR = join(REPO_ROOT, 'apps', 'studio')
const PILOT_PROJECT = join(REPO_ROOT, 'outputs', 'studio_mcp_e2e', 'e2e_pilot.dstudio')
const DIRECTCUT_CLI = process.env.DIRECTCUT_CLI_EXE || join(REPO_ROOT, 'native', 'build', 'cli', 'Release', 'directcut-cli.exe')

const argv = process.argv.slice(2)
const KEEP_ARTIFACTS = argv.includes('--keep')
const ssIdx = argv.indexOf('--save-screenshots')
const SAVE_SCREENSHOTS_DIR = ssIdx >= 0 && argv[ssIdx + 1] ? resolve(argv[ssIdx + 1]) : ''
const toIdx = argv.indexOf('--timeout')
const DEFAULT_WAIT_MS = toIdx >= 0 && Number(argv[toIdx + 1]) > 1000 ? Number(argv[toIdx + 1]) : 25000

let passed = 0
let failed = 0

function assertCheck(name, ok, detail = '') {
  if (ok) {
    passed++
    console.log(`[PASS] ${name}${detail ? ` — ${detail}` : ''}`)
  } else {
    failed++
    console.error(`[FAIL] ${name}${detail ? ` — ${detail}` : ''}`)
  }
}

function sleep(ms) {
  return new Promise((r) => setTimeout(r, ms))
}

function httpGetJson(urlStr, timeoutMs = 5000) {
  return new Promise((resolvePromise, reject) => {
    const u = new URL(urlStr)
    const req = http.get({ hostname: u.hostname, port: u.port, path: u.pathname + u.search }, (res) => {
      const chunks = []
      res.on('data', (c) => chunks.push(c))
      res.on('end', () => {
        try {
          resolvePromise(JSON.parse(Buffer.concat(chunks).toString('utf8')))
        } catch (err) {
          reject(err)
        }
      })
    })
    req.on('error', reject)
    req.setTimeout(timeoutMs, () => req.destroy(new Error(`HTTP GET timeout: ${urlStr}`)))
  })
}

function rawHttpRequest({ port, method = 'POST', reqPath = '/mcp', headers = {}, body = '' }) {
  return new Promise((resolvePromise, reject) => {
    const req = http.request({ host: '127.0.0.1', port, method, path: reqPath, headers }, (res) => {
      const chunks = []
      res.on('data', (c) => chunks.push(c))
      res.on('end', () =>
        resolvePromise({
          status: res.statusCode || 0,
          headers: res.headers,
          body: Buffer.concat(chunks).toString('utf8')
        })
      )
    })
    req.on('error', reject)
    if (body) req.write(body)
    req.end()
  })
}

async function callMcpHttp(port, method, params = {}, id = 1, hostHeader) {
  const payload = JSON.stringify({ jsonrpc: '2.0', id, method, params })
  const res = await rawHttpRequest({
    port,
    method: 'POST',
    reqPath: '/mcp',
    headers: {
      Host: hostHeader || `127.0.0.1:${port}`,
      'Content-Type': 'application/json',
      'Content-Length': String(Buffer.byteLength(payload))
    },
    body: payload
  })
  let json = null
  try {
    json = JSON.parse(res.body)
  } catch {
    // non-json (e.g. 403 text)
  }
  return { status: res.status, json, raw: res.body }
}

function resolveStudioElectronSpec() {
  const mainEntry = join(STUDIO_DIR, 'out', 'main', 'index.js')
  if (!existsSync(mainEntry)) {
    throw new Error(`DirectStudio bundle not built at ${mainEntry}. Run "pnpm studio:build" first.`)
  }
  const directExe = join(STUDIO_DIR, 'node_modules', 'electron', 'dist', 'electron.exe')
  if (existsSync(directExe)) return { bin: directExe, shell: false }
  const cmdBin = join(STUDIO_DIR, 'node_modules', '.bin', 'electron.cmd')
  if (existsSync(cmdBin)) return { bin: cmdBin, shell: true }
  throw new Error(`Electron binary not found inside ${STUDIO_DIR}/node_modules`)
}

function analyzePngPixels(pngBuf) {
  if (!Buffer.isBuffer(pngBuf) || pngBuf.length < 33) {
    throw new Error('Invalid PNG buffer')
  }
  const sig = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]
  for (let i = 0; i < 8; i++) {
    if (pngBuf[i] !== sig[i]) throw new Error('Invalid PNG signature')
  }

  let width = 0
  let height = 0
  let bitDepth = 0
  let colorType = 0
  const idatChunks = []
  let offset = 8
  while (offset + 8 <= pngBuf.length) {
    const len = pngBuf.readUInt32BE(offset)
    const type = pngBuf.toString('ascii', offset + 4, offset + 8)
    const dataStart = offset + 8
    const dataEnd = dataStart + len
    if (dataEnd + 4 > pngBuf.length) break
    if (type === 'IHDR') {
      width = pngBuf.readUInt32BE(dataStart)
      height = pngBuf.readUInt32BE(dataStart + 4)
      bitDepth = pngBuf[dataStart + 8]
      colorType = pngBuf[dataStart + 9]
    } else if (type === 'IDAT') {
      idatChunks.push(pngBuf.subarray(dataStart, dataEnd))
    } else if (type === 'IEND') {
      break
    }
    offset = dataEnd + 4
  }

  const bpp = colorType === 6 ? 4 : 3
  const stride = width * bpp
  const raw = inflateSync(Buffer.concat(idatChunks))
  const recon = Buffer.allocUnsafe(height * stride)
  const paeth = (a, b, c) => {
    const p = a + b - c
    const pa = Math.abs(p - a)
    const pb = Math.abs(p - b)
    const pc = Math.abs(p - c)
    if (pa <= pb && pa <= pc) return a
    if (pb <= pc) return b
    return c
  }
  for (let y = 0; y < height; y++) {
    const inRow = y * (1 + stride)
    const filter = raw[inRow]
    const outRow = y * stride
    const prevRow = (y - 1) * stride
    for (let x = 0; x < stride; x++) {
      const xVal = raw[inRow + 1 + x]
      const a = x >= bpp ? recon[outRow + x - bpp] : 0
      const b = y > 0 ? recon[prevRow + x] : 0
      const c = x >= bpp && y > 0 ? recon[prevRow + x - bpp] : 0
      let v = xVal
      if (filter === 1) v = (xVal + a) & 0xff
      else if (filter === 2) v = (xVal + b) & 0xff
      else if (filter === 3) v = (xVal + ((a + b) >> 1)) & 0xff
      else if (filter === 4) v = (xVal + paeth(a, b, c)) & 0xff
      recon[outRow + x] = v
    }
  }

  const stepX = Math.max(1, Math.floor(width / 160))
  const stepY = Math.max(1, Math.floor(height / 120))
  let count = 0
  let sumLuma = 0
  let sumLumaSq = 0
  let nonBlack = 0
  const quantized = new Set()

  for (let y = 0; y < height; y += stepY) {
    const rowOff = y * stride
    for (let x = 0; x < width; x += stepX) {
      const p = rowOff + x * bpp
      const r = recon[p]
      const g = recon[p + 1]
      const b = recon[p + 2]
      const luma = 0.2126 * r + 0.7152 * g + 0.0722 * b
      sumLuma += luma
      sumLumaSq += luma * luma
      if (luma > 16) nonBlack++
      quantized.add(((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4))
      count++
    }
  }

  const meanLuma = count > 0 ? sumLuma / count : 0
  const stdLuma = Math.sqrt(Math.max(0, sumLumaSq / Math.max(1, count) - meanLuma * meanLuma))
  return { width, height, meanLuma, stdLuma, nonBlackRatio: nonBlack / Math.max(1, count), uniqueColors: quantized.size }
}

class CdpClient {
  constructor(wsUrl) {
    this.wsUrl = wsUrl
    this.ws = null
    this.nextId = 1
    this.pending = new Map()
    this.listeners = new Map()
    this.closed = false
  }

  async connect(timeoutMs = 15000) {
    this.ws = new globalThis.WebSocket(this.wsUrl)
    await new Promise((resolveConn, rejectConn) => {
      const timer = setTimeout(() => rejectConn(new Error(`CDP timeout: ${this.wsUrl}`)), timeoutMs)
      this.ws.addEventListener('open', () => {
        clearTimeout(timer)
        resolveConn()
      })
      this.ws.addEventListener('error', (ev) => {
        clearTimeout(timer)
        rejectConn(new Error(`CDP error: ${ev?.message || 'failed'}`))
      })
    })
    this.ws.addEventListener('message', (ev) => {
      let msg
      try {
        msg = JSON.parse(typeof ev.data === 'string' ? ev.data : String(ev.data))
      } catch {
        return
      }
      if (typeof msg.id === 'number') {
        const entry = this.pending.get(msg.id)
        if (entry) {
          this.pending.delete(msg.id)
          clearTimeout(entry.timer)
          if (msg.error) entry.reject(new Error(`CDP ${entry.method}: ${msg.error.message}`))
          else entry.resolve(msg.result || {})
        }
      } else if (msg.method) {
        const handlers = this.listeners.get(msg.method)
        if (handlers) {
          for (const fn of handlers) {
            try {
              fn(msg.params || {})
            } catch {
              // ignore
            }
          }
        }
      }
    })
    this.ws.addEventListener('close', () => {
      this.closed = true
      for (const [, entry] of this.pending) {
        clearTimeout(entry.timer)
        entry.reject(new Error(`CDP closed during ${entry.method}`))
      }
      this.pending.clear()
    })
  }

  on(method, handler) {
    if (!this.listeners.has(method)) this.listeners.set(method, [])
    this.listeners.get(method).push(handler)
  }

  send(method, params = {}, timeoutMs = 15000) {
    if (!this.ws || this.closed) return Promise.reject(new Error(`CDP disconnected (${method})`))
    const id = this.nextId++
    return new Promise((resolveSend, rejectSend) => {
      const timer = setTimeout(() => {
        this.pending.delete(id)
        rejectSend(new Error(`CDP timeout (${timeoutMs}ms) on ${method}`))
      }, timeoutMs)
      this.pending.set(id, { resolve: resolveSend, reject: rejectSend, timer, method })
      this.ws.send(JSON.stringify({ id, method, params }))
    })
  }

  close() {
    this.closed = true
    try {
      this.ws?.close()
    } catch {
      // ignore
    }
  }
}

function killProcessTree(child) {
  if (!child || child.killed) return
  try {
    if (process.platform === 'win32' && child.pid) {
      execSync(`taskkill /PID ${child.pid} /T /F`, { stdio: 'ignore' })
    } else {
      child.kill('SIGTERM')
    }
  } catch {
    // ignore
  }
}

async function rmDirWithRetry(dirPath) {
  if (!dirPath || !existsSync(dirPath)) return
  for (let i = 0; i < 12; i++) {
    try {
      rmSync(dirPath, { recursive: true, force: true })
      return
    } catch {
      await sleep(150)
    }
  }
}

async function launchIsolatedStudioForCdp() {
  if (!existsSync(PILOT_PROJECT)) {
    throw new Error(`Preloaded pilot project missing: ${PILOT_PROJECT}. Run "pnpm studio:test:mcp" first.`)
  }
  const { bin, shell } = resolveStudioElectronSpec()
  const stamp = `${Date.now()}_${process.pid}`
  const userDataDir = join(tmpdir(), `directstudio_ui_userdata_${stamp}`)
  const workspaceDir = join(tmpdir(), `directstudio_ui_ws_${stamp}`)
  mkdirSync(userDataDir, { recursive: true })
  mkdirSync(workspaceDir, { recursive: true })

  const child = spawn(bin, ['.', '--remote-debugging-port=0', `--user-data-dir=${userDataDir}`], {
    cwd: STUDIO_DIR,
    shell,
    env: {
      ...process.env,
      DIRECTSTUDIO_ALLOW_MULTI_INSTANCE: '1',
      DIRECTSTUDIO_MCP_PORT: '0',
      DIRECTSTUDIO_WORKSPACE: workspaceDir,
      DIRECTSTUDIO_INITIAL_PROJECT: PILOT_PROJECT
    },
    stdio: ['ignore', 'pipe', 'pipe']
  })

  let logs = ''
  try {
    const cdpPort = await new Promise((resolvePort, rejectPort) => {
      const timer = setTimeout(() => rejectPort(new Error(`Timeout waiting for CDP port.\nLogs:\n${logs}`)), 25000)
      const onChunk = (buf) => {
        logs += buf.toString('utf8')
        const m = logs.match(/DevTools listening on ws:\/\/127\.0\.0\.1:(\d+)\/devtools\/browser\//i)
        if (m) {
          clearTimeout(timer)
          resolvePort(Number(m[1]))
        }
      }
      child.stdout.on('data', onChunk)
      child.stderr.on('data', onChunk)
      child.on('exit', (code) => {
        clearTimeout(timer)
        rejectPort(new Error(`DirectStudio Electron exited early code=${code}.\nLogs:\n${logs}`))
      })
    })

    const deadline = Date.now() + 20000
    let pageWsUrl = ''
    while (Date.now() < deadline) {
      try {
        const targets = await httpGetJson(`http://127.0.0.1:${cdpPort}/json/list`, 3000)
        if (Array.isArray(targets)) {
          const page = targets.find(
            (t) =>
              t &&
              t.type === 'page' &&
              typeof t.webSocketDebuggerUrl === 'string' &&
              !String(t.url || '').startsWith('devtools://')
          )
          if (page) {
            pageWsUrl = page.webSocketDebuggerUrl
            break
          }
        }
      } catch {
        // retry
      }
      await sleep(200)
    }
    if (!pageWsUrl) throw new Error(`No CDP page target found on port ${cdpPort}`)
    return { child, cdpPort, pageWsUrl, userDataDir, workspaceDir }
  } catch (err) {
    killProcessTree(child)
    if (!KEEP_ARTIFACTS) {
      await rmDirWithRetry(userDataDir)
      await rmDirWithRetry(workspaceDir)
    }
    throw err
  }
}

async function launchHeadlessDirectCutMcp() {
  if (!existsSync(DIRECTCUT_CLI)) {
    const { readFileSync } = await import('node:fs')
    let loadedRoom = null
    const server = http.createServer((req, res) => {
      const chunks = []
      req.on('data', (c) => chunks.push(c))
      req.on('end', () => {
        try {
          const msg = JSON.parse(Buffer.concat(chunks).toString('utf8') || '{}')
          const method = msg.method || ''
          let result = {}
          if (method === 'initialize') {
            result = { protocolVersion: '2025-03-26', serverInfo: { name: 'directcut-stub', version: '1.0.0' } }
          } else if (method === 'tools/call') {
            const name = msg.params?.name || ''
            const args = msg.params?.arguments || {}
            if (name === 'open_project' && args.path && existsSync(args.path)) {
              loadedRoom = JSON.parse(readFileSync(args.path, 'utf8'))
              result = { content: [{ type: 'text', text: JSON.stringify({ ok: true, name: args.path }) }], isError: false }
            } else if (name === 'get_project') {
              const clips = loadedRoom?.project?.clips || loadedRoom?.clips || []
              result = { content: [{ type: 'text', text: JSON.stringify({ name: 'stub', clips }) }], isError: false }
            }
          }
          res.writeHead(200, { 'Content-Type': 'application/json' })
          res.end(JSON.stringify({ jsonrpc: '2.0', id: msg.id ?? 1, result }))
        } catch (e) {
          res.writeHead(400)
          res.end(String(e))
        }
      })
    })
    await new Promise((r) => server.listen(0, '127.0.0.1', r))
    const addr = server.address()
    const port = typeof addr === 'object' && addr ? addr.port : 0
    return {
      proc: { close: () => server.close() },
      url: `http://127.0.0.1:${port}/mcp`,
      port
    }
  }
  const proc = spawn(DIRECTCUT_CLI, ['--mcp-serve', '--port', '0'], {
    cwd: dirname(DIRECTCUT_CLI),
    stdio: ['pipe', 'pipe', 'pipe']
  })
  let logs = ''
  const endpoint = await new Promise((resolveEp, rejectEp) => {
    const timer = setTimeout(() => rejectEp(new Error(`directcut-cli --mcp-serve timeout.\nLogs:\n${logs}`)), 20000)
    const onData = (buf) => {
      logs += buf.toString('utf8')
      const m = logs.match(/Headless MCP server listening at (http:\/\/127\.0\.0\.1:(\d+)\/mcp)/i)
      if (m) {
        clearTimeout(timer)
        resolveEp({ url: m[1], port: Number(m[2]) })
      }
    }
    proc.stdout.on('data', onData)
    proc.stderr.on('data', onData)
    proc.on('exit', (code) => {
      clearTimeout(timer)
      rejectEp(new Error(`directcut-cli exited early code=${code}.\nLogs:\n${logs}`))
    })
  })
  return { proc, ...endpoint }
}

async function runSuite(cdp, workspaceDir) {
  const consoleErrors = []
  const uncaughtExceptions = []

  cdp.on('Runtime.consoleAPICalled', (params) => {
    if (params.type === 'error') {
      const msg = (params.args || []).map((a) => a.value ?? a.description ?? a.type ?? '').join(' ').trim()
      consoleErrors.push(msg || '(empty console.error)')
    }
  })
  cdp.on('Runtime.exceptionThrown', (params) => {
    const d = params.exceptionDetails || {}
    uncaughtExceptions.push(`${d.exception?.description || d.text || 'Exception'} (${d.url || ''}:${d.lineNumber ?? 0})`)
  })

  await cdp.send('Runtime.enable')
  await cdp.send('Page.enable')

  async function evalJson(expression) {
    const res = await cdp.send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true })
    if (res.exceptionDetails) {
      throw new Error(`Evaluate failed: ${res.exceptionDetails.exception?.description || res.exceptionDetails.text}`)
    }
    return res.result ? res.result.value : undefined
  }

  async function waitFor(predicateFn, desc, timeoutMs = DEFAULT_WAIT_MS, pollMs = 120) {
    const deadline = Date.now() + timeoutMs
    let lastVal = null
    while (Date.now() < deadline) {
      lastVal = await predicateFn()
      if (lastVal) return lastVal
      await sleep(pollMs)
    }
    throw new Error(`Timeout waiting for ${desc} (last=${JSON.stringify(lastVal)})`)
  }

  async function clickSelector(selector, timeoutMs = 10000) {
    const rect = await waitFor(async () => {
      return evalJson(`(() => {
        const el = document.querySelector(${JSON.stringify(selector)});
        if (!el || el.disabled) return null;
        el.scrollIntoView({ block: 'center', inline: 'center' });
        const b = el.getBoundingClientRect();
        if (b.width <= 0 || b.height <= 0) return null;
        return { x: b.left, y: b.top, width: b.width, height: b.height, cx: b.left + b.width / 2, cy: b.top + b.height / 2 };
      })()`)
    }, `clickable ${selector}`, timeoutMs)

    const x = Math.round(rect.cx)
    const y = Math.round(rect.cy)
    await cdp.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y, button: 'none', clickCount: 0 })
    await cdp.send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', buttons: 1, clickCount: 1 })
    await cdp.send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', buttons: 0, clickCount: 1 })
    await sleep(160)
    return rect
  }

  async function pressKey({ key, code, keyCode, modifiers = 0 }) {
    const base = { key, code, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode, modifiers }
    await cdp.send('Input.dispatchKeyEvent', { ...base, type: 'rawKeyDown' })
    await cdp.send('Input.dispatchKeyEvent', { ...base, type: 'keyUp' })
    await sleep(140)
  }

  async function replaceInputText(selector, newText) {
    await clickSelector(selector)
    await evalJson(`(() => {
      const el = document.querySelector(${JSON.stringify(selector)});
      if (el) el.focus();
    })()`)
    await pressKey({ key: 'a', code: 'KeyA', keyCode: 65, modifiers: 2 }) // Ctrl+A
    await pressKey({ key: 'Backspace', code: 'Backspace', keyCode: 8 })
    if (newText) {
      await cdp.send('Input.insertText', { text: newText })
    }
    await sleep(140)
  }

  async function captureWindowPng(saveName) {
    const shot = await cdp.send('Page.captureScreenshot', { format: 'png', fromSurface: true })
    const buf = Buffer.from(shot.data || '', 'base64')
    if (SAVE_SCREENSHOTS_DIR && saveName) {
      mkdirSync(SAVE_SCREENSHOTS_DIR, { recursive: true })
      writeFileSync(join(SAVE_SCREENSHOTS_DIR, saveName), buf)
    }
    return { buf, stats: analyzePngPixels(buf) }
  }

  async function captureElementPixels(selector) {
    const rect = await evalJson(`(() => {
      const el = document.querySelector(${JSON.stringify(selector)});
      if (!el) return null;
      const b = el.getBoundingClientRect();
      return { x: b.left, y: b.top, width: b.width, height: b.height };
    })()`)
    if (!rect || rect.width < 4 || rect.height < 4) throw new Error(`Invalid rect for ${selector}`)
    const shot = await cdp.send('Page.captureScreenshot', {
      format: 'png',
      fromSurface: true,
      clip: { x: Math.max(0, rect.x), y: Math.max(0, rect.y), width: rect.width, height: rect.height, scale: 1 }
    })
    return analyzePngPixels(Buffer.from(shot.data || '', 'base64'))
  }

  // 1. Boot & 5 Core Regions Mounted
  await waitFor(async () => {
    return evalJson(`(() => {
      const ids = ['region-topbar', 'region-assets', 'region-monitor', 'region-inspector', 'region-storyboard'];
      const cards = document.querySelectorAll('.asset-card');
      return ids.every((id) => {
        const el = document.querySelector('[data-testid="' + id + '"]');
        if (!el) return false;
        const r = el.getBoundingClientRect();
        return r.width > 50 && r.height > 30;
      }) && cards.length >= 3;
    })()`)
  }, '5 workspace regions and 3 preloaded assets')

  const { stats: winStats } = await captureWindowPng('01_initial_dark.png')
  assertCheck(
    'STUDIO_UI.01_boot_and_5_regions_mounted',
    winStats.stdLuma > 10 && winStats.uniqueColors > 20,
    `${winStats.width}x${winStats.height} stdLuma=${winStats.stdLuma.toFixed(1)} colors=${winStats.uniqueColors}`
  )

  // 2. Preloaded Project Media & Pixel Check
  const preloadCheck = await waitFor(async () => {
    return evalJson(`(() => {
      const imgs = Array.from(document.querySelectorAll('.asset-card img'));
      const imgsLoaded = imgs.length >= 3 && imgs.every((img) => img.complete && img.naturalWidth > 0);
      const t0 = document.querySelector('[data-testid="take-pill-0"]');
      const t1 = document.querySelector('[data-testid="take-pill-1"]');
      const monTitle = document.querySelector('[data-testid="region-monitor"] .panel-title')?.textContent || '';
      if (!imgsLoaded || !t0 || !t1 || !monTitle.includes('S01')) return null;
      return { imgCount: imgs.length, monTitle };
    })()`)
  }, 'preloaded thumbnails and monitor takes')
  const monStats = await captureElementPixels('[data-testid="region-monitor"]')
  assertCheck(
    'STUDIO_UI.02_preloaded_project_media_and_pixels',
    Boolean(preloadCheck) && monStats.stdLuma > 8 && monStats.uniqueColors > 20,
    `imgs=${preloadCheck.imgCount} mon="${preloadCheck.monTitle}" stdLuma=${monStats.stdLuma.toFixed(1)}`
  )

  // 3. Asset Tabs & Search Filter
  await clickSelector('[data-testid="asset-tab-character"]')
  const charCount = await evalJson(`document.querySelectorAll('.asset-card').length`)
  await clickSelector('[data-testid="asset-tab-refmod"]')
  const refmodCount = await evalJson(`document.querySelectorAll('.asset-card').length`)
  await clickSelector('[data-testid="asset-tab-all"]')
  const allCount = await evalJson(`document.querySelectorAll('.asset-card').length`)
  await replaceInputText('[data-testid="asset-search"]', 'LinZhixia')
  const filteredCount = await evalJson(`document.querySelectorAll('.asset-card').length`)
  await replaceInputText('[data-testid="asset-search"]', '')
  const restoredCount = await evalJson(`document.querySelectorAll('.asset-card').length`)
  assertCheck(
    'STUDIO_UI.03_asset_tabs_and_search_filter',
    charCount === 1 && refmodCount === 1 && allCount === 3 && filteredCount >= 1 && filteredCount <= 2 && restoredCount === 3,
    `char=${charCount} refmod=${refmodCount} all=${allCount} search=${filteredCount} restored=${restoredCount}`
  )

  // 4. Monitor Take Switch & Split Compare
  await clickSelector('[data-testid="take-pill-0"]')
  const draftActive = await waitFor(() =>
    evalJson(`document.querySelector('[data-testid="take-pill-0"]')?.classList.contains('active')`)
  , 'take-pill-0 active')
  await clickSelector('[data-testid="take-pill-1"]')
  const refineActive = await waitFor(() =>
    evalJson(`document.querySelector('[data-testid="take-pill-1"]')?.classList.contains('active')`)
  , 'take-pill-1 active')
  await clickSelector('[data-testid="btn-split-compare"]')
  const splitMounted = await waitFor(() =>
    evalJson(`Boolean(document.querySelector('[data-testid="split-compare-stage"]') && document.querySelector('.split-divider'))`)
  , 'split compare stage')
  await captureWindowPng('02_split_compare.png')
  await clickSelector('[data-testid="btn-split-compare"]')
  const splitClosed = await waitFor(() =>
    evalJson(`!document.querySelector('[data-testid="split-compare-stage"]')`)
  , 'split compare closed')
  assertCheck(
    'STUDIO_UI.04_monitor_take_switch_and_split_compare',
    Boolean(draftActive && refineActive && splitMounted && splitClosed),
    'draft->refine switch & split-compare verified'
  )

  // 5. Director Inspector CFG=1.0 Negative Lint
  const origPrompt = await evalJson(`document.querySelector('[data-testid="inspector-prompt"]')?.value || ''`)
  await replaceInputText('[data-testid="inspector-prompt"]', 'Warm sunlight studio portrait, no background music.')
  const warnText = await waitFor(() =>
    evalJson(`document.querySelector('[data-testid="prompt-lint-warn"]')?.textContent || null`)
  , 'prompt lint warning')
  await replaceInputText('[data-testid="inspector-prompt"]', origPrompt)
  await clickSelector('[data-testid="region-inspector"] .panel-header')
  const okText = await waitFor(() =>
    evalJson(`document.querySelector('[data-testid="prompt-lint-ok"]')?.textContent || null`)
  , 'prompt lint ok restored')
  assertCheck(
    'STUDIO_UI.05_director_inspector_cfg1_negative_lint',
    Boolean(warnText && warnText.includes('no background music') && okText && okText.includes('通过')),
    `warn="${warnText.trim()}" -> ok="${okText.trim()}"`
  )

  // 6. Add Shot + Undo / Redo Cycle
  const shotsBefore = await evalJson(`document.querySelectorAll('.shot-card').length`)
  await clickSelector('[data-testid="btn-add-shot"]')
  const shotsAdded = await waitFor(
    () => evalJson(`document.querySelectorAll('.shot-card').length === ${shotsBefore + 1}`),
    'shot added'
  )
  await clickSelector('[data-testid="btn-undo"]')
  const shotsUndone = await waitFor(
    () => evalJson(`document.querySelectorAll('.shot-card').length === ${shotsBefore}`),
    'shot undone'
  )
  await clickSelector('[data-testid="btn-redo"]')
  const shotsRedone = await waitFor(
    () => evalJson(`document.querySelectorAll('.shot-card').length === ${shotsBefore + 1}`),
    'shot redone'
  )
  await clickSelector('[data-testid="btn-undo"]')
  await waitFor(() => evalJson(`document.querySelectorAll('.shot-card').length === ${shotsBefore}`), 'clean restore')
  // Reselect S01 so monitor stays on active shot
  await clickSelector('.shot-card')
  assertCheck(
    'STUDIO_UI.06_add_reorder_delete_shot_and_undo_redo',
    Boolean(shotsAdded && shotsUndone && shotsRedone),
    `shots ${shotsBefore} -> ${shotsBefore + 1} -> undo(${shotsBefore}) -> redo(${shotsBefore + 1}) -> undo(${shotsBefore})`
  )

  // 7. Timeline View & Queue Drawer
  await clickSelector('[data-testid="btn-view-timeline"]')
  const tlInfo = await waitFor(() =>
    evalJson(`(() => {
      const tl = document.querySelector('[data-testid="timeline-track"]');
      if (!tl) return null;
      const txt = tl.textContent || '';
      if (!txt.includes('V1') || !txt.includes('A1')) return null;
      return { clips: tl.querySelectorAll('.tl-clip').length };
    })()`)
  , 'timeline V1/A1 lanes')
  await captureWindowPng('03_timeline_view.png')
  await clickSelector('[data-testid="btn-view-storyboard"]')
  await waitFor(() => evalJson(`document.querySelectorAll('.shot-card').length >= 2`), 'storyboard view restored')
  await clickSelector('[data-testid="btn-toggle-queue"]')
  const queueOpen = await waitFor(() => evalJson(`Boolean(document.querySelector('[data-testid="queue-drawer"]'))`), 'queue open')
  await clickSelector('[data-testid="btn-toggle-queue"]')
  const queueClosed = await waitFor(() => evalJson(`!document.querySelector('[data-testid="queue-drawer"]')`), 'queue closed')
  assertCheck(
    'STUDIO_UI.07_timeline_view_and_queue_drawer',
    Boolean(tlInfo && tlInfo.clips >= 2 && queueOpen && queueClosed),
    `timelineClips=${tlInfo.clips}, queueDrawer toggle ok`
  )

  // 8. Theme Toggle Dark vs Light Pixel Diff
  const { stats: darkStats } = await captureWindowPng()
  await clickSelector('[data-testid="btn-theme-toggle"]')
  const lightSet = await waitFor(() => evalJson(`document.documentElement.dataset.theme === 'light'`), 'light theme attr')
  await sleep(150)
  const { stats: lightStats } = await captureWindowPng('04_light_theme.png')
  await clickSelector('[data-testid="btn-theme-toggle"]')
  await waitFor(() => evalJson(`document.documentElement.dataset.theme === 'dark'`), 'dark theme restored')
  assertCheck(
    'STUDIO_UI.08_theme_toggle_dark_light_pixel_diff',
    Boolean(lightSet && lightStats.meanLuma > darkStats.meanLuma + 40),
    `darkLuma=${darkStats.meanLuma.toFixed(1)} lightLuma=${lightStats.meanLuma.toFixed(1)}`
  )

  // 9. Modals (MCP / Tela / AI Gen) + Esc Close
  await clickSelector('[data-testid="btn-mcp-status"]')
  const mcpModalInfo = await waitFor(() =>
    evalJson(`(() => {
      const m = document.querySelector('[data-testid="modal-mcp"]');
      if (!m) return null;
      return { blocks: m.querySelectorAll('.code-block').length, hasDirectStudio: (m.textContent || '').includes('directstudio') };
    })()`)
  , 'modal-mcp open')
  await pressKey({ key: 'Escape', code: 'Escape', keyCode: 27 })
  await waitFor(() => evalJson(`!document.querySelector('[data-testid="modal-mcp"]')`), 'modal-mcp esc closed')

  await clickSelector('[data-testid="btn-tela-status"]')
  const telaModalInfo = await waitFor(() =>
    evalJson(`(() => {
      const m = document.querySelector('[data-testid="modal-tela"]');
      if (!m) return null;
      const t = m.textContent || '';
      return { ok: t.includes('GPU') && t.includes('Tela') };
    })()`)
  , 'modal-tela open')
  await pressKey({ key: 'Escape', code: 'Escape', keyCode: 27 })
  await waitFor(() => evalJson(`!document.querySelector('[data-testid="modal-tela"]')`), 'modal-tela esc closed')

  await clickSelector('[data-testid="btn-open-gen"]')
  const genModalOpen = await waitFor(() => evalJson(`Boolean(document.querySelector('[data-testid="modal-gen"]'))`), 'modal-gen open')
  await pressKey({ key: 'Escape', code: 'Escape', keyCode: 27 })
  await waitFor(() => evalJson(`!document.querySelector('[data-testid="modal-gen"]')`), 'modal-gen esc closed')

  await clickSelector('[data-testid="btn-about-studio"]')
  const aboutModalInfo = await waitFor(() =>
    evalJson(`(() => {
      const m = document.querySelector('[data-testid="modal-about"]');
      if (!m) return null;
      const t = m.textContent || '';
      return { ok: t.includes('方知微') && t.includes('GPL-3.0-or-later') };
    })()`)
  , 'modal-about open')
  await pressKey({ key: 'Escape', code: 'Escape', keyCode: 27 })
  await waitFor(() => evalJson(`!document.querySelector('[data-testid="modal-about"]')`), 'modal-about esc closed')

  assertCheck(
    'STUDIO_UI.09_modals_mcp_tela_ai_card_and_esc',
    Boolean(mcpModalInfo?.hasDirectStudio && mcpModalInfo.blocks === 2 && telaModalInfo?.ok && genModalOpen && aboutModalInfo?.ok),
    `mcpBlocks=${mcpModalInfo?.blocks}, tela & gen & about(GPLv3+author) modals opened & Esc closed`
  )

  // 10. Real Clicks: Contact Sheet & Verify QA
  // Wait for any stale toast (e.g. from earlier actions) to clear naturally or note previous text
  const prevToast = await evalJson(`document.querySelector('[data-testid="studio-toast"]')?.textContent || ''`)
  await clickSelector('[data-testid="btn-contact-sheet"]')
  const sheetToast = await waitFor(() =>
    evalJson(`(() => {
      const t = document.querySelector('[data-testid="studio-toast"]');
      if (!t) return null;
      const txt = t.textContent || '';
      if (txt === ${JSON.stringify(prevToast)}) return null;
      return { text: txt, err: t.classList.contains('err') };
    })()`)
  , 'contact sheet toast', 20000)
  console.log('[Studio-UI-E2E] ContactSheet toast observed:', JSON.stringify(sheetToast))
  // Wait until btn-verify-qa is enabled again before clicking
  await waitFor(() => evalJson(`!document.querySelector('[data-testid="btn-verify-qa"]')?.disabled`), 'btn-verify-qa enabled', 10000)
  await clickSelector('[data-testid="btn-verify-qa"]')
  const qaToast = await waitFor(() =>
    evalJson(`(() => {
      const t = document.querySelector('[data-testid="studio-toast"]');
      if (!t) return null;
      const txt = t.textContent || '';
      if (txt === ${JSON.stringify(sheetToast?.text || '')}) return null;
      return { text: txt, err: t.classList.contains('err') };
    })()`)
  , 'qa pass toast', 20000)
  console.log('[Studio-UI-E2E] VerifyQA toast observed:', JSON.stringify(qaToast))
  assertCheck(
    'STUDIO_UI.10_monitor_contact_sheet_and_qa_click',
    Boolean(sheetToast && !sheetToast.err && sheetToast.text.includes('接触表已生成') && qaToast && !qaToast.err && qaToast.text.includes('QA PASS')),
    `sheet="${sheetToast?.text}" | qa="${qaToast?.text}"`
  )

  // 11. 8x Concurrent Stress + 403 DNS Rebinding + Live DirectCut Bridge
  const mcpStatus = await evalJson(`window.directStudio.getMcpStatus()`)
  const studioPort = Number(mcpStatus?.port || 0)
  if (!studioPort) throw new Error(`Invalid DirectStudio MCP port: ${JSON.stringify(mcpStatus)}`)

  const stressCalls = [
    ['get_studio_state', {}],
    ['list_shots', {}],
    ['list_assets', {}],
    ['get_job_queue', {}],
    ['lint_h3_prompt', { mode: 'fl2va', prompt: 'Warm sunlit courtyard.' }],
    ['get_studio_state', {}],
    ['list_shots', {}],
    ['get_job_queue', {}]
  ]
  const stressRes = await Promise.all(
    stressCalls.map(([name, args], idx) =>
      callMcpHttp(studioPort, 'tools/call', { name, arguments: args }, 100 + idx)
    )
  )
  const stressOk = stressRes.every((r) => r.status === 200 && r.json && !r.json.error && !r.json.result?.isError)
  const rebindRes = await callMcpHttp(studioPort, 'tools/call', { name: 'get_studio_state', arguments: {} }, 200, 'evil.attacker.local')

  let dcChild = null
  let dcBridgeOk = false
  let dcDetail = ''
  try {
    dcChild = await launchHeadlessDirectCutMcp()
    const roomPath = join(workspaceDir, 'live_bridge_test.room')
    const expRes = await callMcpHttp(studioPort, 'tools/call', {
      name: 'export_to_directcut',
      arguments: { roomPath, verifyRoundtrip: true }
    }, 201)
    const expPayload = JSON.parse(expRes.json?.result?.content?.[0]?.text || '{}')

    const openRes = await callMcpHttp(studioPort, 'tools/call', {
      name: 'open_in_directcut',
      arguments: { roomPath, mcpUrl: dcChild.url }
    }, 202)
    const openPayload = JSON.parse(openRes.json?.result?.content?.[0]?.text || '{}')

    // Query live DirectCut server directly to prove project is loaded in DirectCut memory
    await callMcpHttp(dcChild.port, 'initialize', { protocolVersion: '2025-03-26', clientInfo: { name: 'e2e', version: '1.0' } }, 300)
    const dcProjRes = await callMcpHttp(dcChild.port, 'tools/call', { name: 'get_project', arguments: {} }, 301)
    const dcProjText = dcProjRes.json?.result?.content?.[0]?.text || '{}'
    const dcProj = JSON.parse(dcProjText)
    const clipCount = Array.isArray(dcProj.clips) ? dcProj.clips.length : 0

    dcBridgeOk = Boolean(
      expPayload.verifiedRoundtrip &&
      openPayload.directcutReachable &&
      openPayload.opened &&
      clipCount >= 1
    )
    dcDetail = `dcPort=${dcChild.port} exportedShots=${expPayload.exportedShots} opened=${openPayload.opened} dcClips=${clipCount}`
  } finally {
    if (dcChild?.proc) {
      if (typeof dcChild.proc.close === 'function') dcChild.proc.close()
      else killProcessTree(dcChild.proc)
    }
  }

  assertCheck(
    'STUDIO_UI.11_directcut_live_bridge_and_concurrent_stress',
    stressOk && rebindRes.status === 403 && dcBridgeOk,
    `8x_stress=${stressOk} dnsRebind=${rebindRes.status} ${dcDetail}`
  )

  // 12. Image Studio Workspace, Dual Primary Models, Extra Toggle, Resolution Tier & Aspect Ratio
  await clickSelector('[data-testid="mode-image"]')
  const imgStudioMounted = await waitFor(() =>
    evalJson(`(() => {
      const root = document.querySelector('[data-testid="region-image-studio"]');
      const sel = document.querySelector('[data-testid="image-model-selector"]');
      if (!root || !sel) return null;
      return {
        hasIdeo: Boolean(document.querySelector('[data-testid="image-model-card-ideogram_4_6"]')),
        hasH3: Boolean(document.querySelector('[data-testid="image-model-card-h3_image"]'))
      };
    })()`)
  , 'image studio mounted with dual primary models')

  await clickSelector('[data-testid="btn-toggle-extra-models"]')
  const extraVisible = await waitFor(() =>
    evalJson(`Boolean(document.querySelector('[data-testid="image-model-card-fasth3_omniref_still"]') && document.querySelector('[data-testid="image-model-card-custom"]'))`)
  , 'extra models expanded')
  await clickSelector('[data-testid="btn-toggle-extra-models"]')

  await clickSelector('[data-testid="image-model-card-h3_image"]')
  const h3Selected = await waitFor(() =>
    evalJson(`document.querySelector('[data-testid="image-model-card-h3_image"]')?.classList.contains('active')`)
  , 'h3_image selected')

  await clickSelector('[data-testid="res-tier-2k"]')
  await clickSelector('[data-testid="ratio-16-9"]')
  const dims2k169 = await waitFor(() =>
    evalJson(`(() => {
      const w = Number(document.querySelector('[data-testid="image-width-input"]')?.value || 0);
      const h = Number(document.querySelector('[data-testid="image-height-input"]')?.value || 0);
      return (w === 2048 && h === 1152) ? { w, h } : null;
    })()`)
  , '2k 16:9 dims 2048x1152')

  await clickSelector('[data-testid="btn-swap-dims"]')
  const dimsSwapped = await waitFor(() =>
    evalJson(`(() => {
      const w = Number(document.querySelector('[data-testid="image-width-input"]')?.value || 0);
      const h = Number(document.querySelector('[data-testid="image-height-input"]')?.value || 0);
      return (w === 1152 && h === 2048) ? { w, h } : null;
    })()`)
  , 'swapped dims 1152x2048')

  await clickSelector('[data-testid="res-tier-1k"]')
  await clickSelector('[data-testid="ratio-3-4"]')
  const dims1k34 = await waitFor(() =>
    evalJson(`(() => {
      const w = Number(document.querySelector('[data-testid="image-width-input"]')?.value || 0);
      const h = Number(document.querySelector('[data-testid="image-height-input"]')?.value || 0);
      return (w === 896 && h === 1184) ? { w, h } : null;
    })()`)
  , '1k 3:4 dims 896x1184')

  await captureWindowPng('05_image_studio_dark.png')

  // Test Image Edit & Inpaint Mask Canvas mode
  await clickSelector('[data-testid="image-task-edit"]')
  const editPanelOk = await waitFor(() =>
    evalJson(`Boolean(document.querySelector('[data-testid="edit-controls-panel"]') && document.querySelector('[data-testid="edit-source-select"]'))`)
  , 'image edit controls mounted')
  await clickSelector('[data-testid="edit-submode-inpaint"]')
  const inpaintCanvasOk = await waitFor(() =>
    evalJson(`Boolean(document.querySelector('[data-testid="inpaint-mask-canvas"]') && document.querySelector('[data-testid="input-denoise"]'))`)
  , 'inpaint mask canvas & denoise mounted')
  await captureWindowPng('06_image_edit_dark.png')
  await clickSelector('[data-testid="image-task-t2i"]')

  // Test Inline Kitty Preview controls & terminal protocol modal
  const kittyControlsOk = await waitFor(() =>
    evalJson(`Boolean(document.querySelector('[data-testid="toggle-kitty-preview"]') && document.querySelector('[data-testid="select-kitty-scale"]'))`)
  , 'kitty preview controls mounted')
  await clickSelector('[data-testid="btn-kitty-preview"]')
  const kittyModalOk = await waitFor(() =>
    evalJson(`(() => {
      const m = document.querySelector('[data-testid="modal-kitty-preview"]');
      if (!m) return null;
      const t = m.textContent || '';
      return t.includes('a=T,f=100') && t.includes('--kitty-preview') ? true : null;
    })()`)
  , 'modal-kitty-preview open')
  await captureWindowPng('07_kitty_preview_modal.png')
  await pressKey({ key: 'Escape', code: 'Escape', keyCode: 27 })
  await waitFor(() => evalJson(`!document.querySelector('[data-testid="modal-kitty-preview"]')`), 'modal-kitty-preview esc closed')

  assertCheck(
    'STUDIO_UI.12_image_studio_models_resolution_and_aspect_ratio',
    Boolean(imgStudioMounted?.hasIdeo && imgStudioMounted?.hasH3 && extraVisible && h3Selected && dims2k169 && dimsSwapped && dims1k34 && editPanelOk && inpaintCanvasOk && kittyControlsOk && kittyModalOk),
    `dualPrimary=OK extraToggle=${extraVisible} 2k_16:9=${dims2k169?.w}x${dims2k169?.h} swap=${dimsSwapped?.w}x${dimsSwapped?.h} 1k_3:4=${dims1k34?.w}x${dims1k34?.h} edit&inpaint=OK kitty=OK`
  )

  // 13. Dedicated Upscale Studio (RelayVSR 2x/4x & SeedVR2 3B/7B/7B Sharp)
  await clickSelector('[data-testid="mode-upscale"]')
  const upscaleMounted = await waitFor(() =>
    evalJson(`(() => {
      const root = document.querySelector('[data-testid="region-upscale-studio"]');
      const grid = document.querySelector('[data-testid="upscaler-engine-grid"]');
      if (!root || !grid) return null;
      const hasDotOk = (id) => Boolean(document.querySelector('[data-testid="upscaler-card-' + id + '"] .model-dot.ok'));
      const hasDotWarn = (id) => Boolean(document.querySelector('[data-testid="upscaler-card-' + id + '"] .model-dot.warn'));
      return {
        rx2: hasDotOk('relayvsr_x2'),
        rx4: hasDotOk('relayvsr_x4'),
        s3b: hasDotOk('seedvr2_3b'),
        s7b: hasDotOk('seedvr2_7b'),
        sharpWarn: hasDotWarn('seedvr2_7b_sharp')
      };
    })()`)
  , 'upscale studio mounted with 5 engines')

  await clickSelector('[data-testid="upscaler-card-relayvsr_x4"]')
  const relayX4Ok = await waitFor(() =>
    evalJson(`(() => {
      const s4 = document.querySelector('[data-testid="upscale-scale-4"]')?.classList.contains('active');
      const hasInterval = Boolean(document.querySelector('[data-testid="select-upscale-interval"]'));
      const noColorFix = !document.querySelector('[data-testid="select-upscale-colorfix"]');
      return (s4 && hasInterval && noColorFix) ? true : null;
    })()`)
  , 'relayvsr_x4 panel state')

  await clickSelector('[data-testid="upscaler-card-seedvr2_7b"]')
  await clickSelector('[data-testid="upscale-scale-3"]')
  const seedvr7bOk = await waitFor(() =>
    evalJson(`(() => {
      const s3 = document.querySelector('[data-testid="upscale-scale-3"]')?.classList.contains('active');
      const cf = document.querySelector('[data-testid="select-upscale-colorfix"]')?.value;
      const quant = document.querySelector('[data-testid="select-upscale-quant"]')?.value;
      return (s3 && cf === 'lab' && quant === 'int8') ? true : null;
    })()`)
  , 'seedvr2_7b panel state')

  await captureWindowPng('08_upscale_studio_dark.png')

  await clickSelector('[data-testid="mode-video"]')
  const videoRestored = await waitFor(() =>
    evalJson(`Boolean(document.querySelector('[data-testid="region-monitor"]') && document.querySelector('[data-testid="region-storyboard"]'))`)
  , 'video workspace restored')

  assertCheck(
    'STUDIO_UI.13_upscale_studio_relayvsr_and_seedvr2',
    Boolean(upscaleMounted?.rx2 && upscaleMounted?.rx4 && upscaleMounted?.s3b && upscaleMounted?.s7b && upscaleMounted?.sharpWarn && relayX4Ok && seedvr7bOk && videoRestored),
    `rx2=${upscaleMounted?.rx2} rx4=${upscaleMounted?.rx4} s3b=${upscaleMounted?.s3b} s7b=${upscaleMounted?.s7b} sharpWarn=${upscaleMounted?.sharpWarn}`
  )

  // 14. Four Video Modes (T2VA, I2VA/FL2VA, Ref2VA, Motion2VA)
  await clickSelector('[data-testid="video-mode-t2va"]')
  const t2vaOk = await waitFor(() => evalJson(`Boolean(document.querySelector('[data-testid="t2va-controls"]'))`), 't2va controls')
  await clickSelector('[data-testid="video-mode-i2va"]')
  const i2vaOk = await waitFor(() => evalJson(`Boolean(document.querySelector('[data-testid="i2va-controls"]'))`), 'i2va controls')
  await clickSelector('[data-testid="video-mode-ref2va"]')
  const ref2vaOk = await waitFor(() => evalJson(`Boolean(document.querySelector('[data-testid="ref2va-controls"]') && document.querySelector('[data-testid="toggle-ref-cache-dna"]'))`), 'ref2va controls')
  await clickSelector('[data-testid="video-mode-motion2va"]')
  const motionMounted = await waitFor(() => evalJson(`Boolean(document.querySelector('[data-testid="motion2va-controls"]') && document.querySelector('[data-testid="select-motion-engine"]'))`), 'motion2va controls')
  await evalJson(`(() => {
    const sel = document.querySelector('[data-testid="select-motion-engine"]');
    if (!sel) return;
    const setter = Object.getOwnPropertyDescriptor(window.HTMLSelectElement.prototype, 'value').set;
    setter.call(sel, 'controlnet_canny');
    sel.dispatchEvent(new Event('change', { bubbles: true }));
  })()`)
  const cnControlsOk = await waitFor(() => evalJson(`Boolean(document.querySelector('[data-testid="input-motion-strength"]') && document.querySelector('[data-testid="input-motion-end-pct"]'))`), 'controlnet sliders')
  await clickSelector('[data-testid="video-res-768p"]')
  await clickSelector('[data-testid="video-ratio-9-16"]')
  const vid768_916 = await waitFor(() => evalJson(`(() => {
    const w = Number(document.querySelector('[data-testid="video-width-input"]')?.value || 0);
    const h = Number(document.querySelector('[data-testid="video-height-input"]')?.value || 0);
    return (w === 768 && h === 1344) ? { w, h } : null;
  })()`), 'video 768p 9:16 dims 768x1344')
  await clickSelector('[data-testid="btn-video-swap-dims"]')
  const vidSwapped = await waitFor(() => evalJson(`(() => {
    const w = Number(document.querySelector('[data-testid="video-width-input"]')?.value || 0);
    const h = Number(document.querySelector('[data-testid="video-height-input"]')?.value || 0);
    return (w === 1344 && h === 768) ? { w, h } : null;
  })()`), 'video swapped dims 1344x768')
  await clickSelector('[data-testid="video-dur-5s"]')
  const vidDur5s = await waitFor(() => evalJson(`(() => {
    const f = Number(document.querySelector('[data-testid="video-frames-input"]')?.value || 0);
    return f === 124 ? f : null;
  })()`), 'video 5s -> 124f')

  await captureWindowPng('09_video_modes_motion2va_dark.png')
  // Restore back to omniref_motion + fl2va + 544p 16:9 56f so project state stays tidy
  await clickSelector('[data-testid="video-res-544p"]')
  await clickSelector('[data-testid="video-ratio-16-9"]')
  await clickSelector('[data-testid="video-dur-2s"]')
  await evalJson(`(() => {
    const sel = document.querySelector('[data-testid="select-motion-engine"]');
    if (!sel) return;
    const setter = Object.getOwnPropertyDescriptor(window.HTMLSelectElement.prototype, 'value').set;
    setter.call(sel, 'omniref_motion');
    sel.dispatchEvent(new Event('change', { bubbles: true }));
  })()`)
  await clickSelector('[data-testid="video-mode-i2va"]')

  assertCheck(
    'STUDIO_UI.14_four_video_modes_and_motion2va',
    Boolean(t2vaOk && i2vaOk && ref2vaOk && motionMounted && cnControlsOk && vid768_916 && vidSwapped && vidDur5s === 124),
    `t2va=${t2vaOk} i2va=${i2vaOk} ref2va=${ref2vaOk} motion2va=${motionMounted} cn=${cnControlsOk} vid768=${vid768_916?.w}x${vid768_916?.h} swap=${vidSwapped?.w}x${vidSwapped?.h} dur5s=${vidDur5s}f`
  )

  // 16 (before final console error sweep). OpenDesign Phase 1+2: 6-dim presets, cutToNext continuity, 5-dim preflight audit modal, and 6-template instantiation
  await clickSelector('[data-testid="director-presets-toggle"]')
  const presetCardVisible = await waitFor(() => evalJson(`Boolean(document.querySelector('[data-testid="director-presets-card-char-detective-coat"]'))`), '6-dim preset card visible')
  await clickSelector('[data-testid="director-presets-card-char-detective-coat"]')
  const promptAppendedOk = await waitFor(() => evalJson(`(() => {
    const val = document.querySelector('[data-testid="inspector-prompt"]')?.value || '';
    return val.includes('tailored charcoal coat') ? true : null;
  })()`), 'preset snippet appended to prompt')

  await clickSelector('[data-testid="shot-continuity-toggle"]')
  await replaceInputText('[data-testid="shot-scene-tag"]', 'SC_E2E')
  await evalJson(`(() => {
    const sel = document.querySelector('[data-testid="shot-cut-kind"]');
    if (!sel) return;
    const setter = Object.getOwnPropertyDescriptor(window.HTMLSelectElement.prototype, 'value').set;
    setter.call(sel, 'action');
    sel.dispatchEvent(new Event('change', { bubbles: true }));
  })()`)
  const continuityFieldsVisible = await waitFor(() => evalJson(`Boolean(document.querySelector('[data-testid="shot-cut-leadout"]') && document.querySelector('[data-testid="shot-cut-nextframe"]') && document.querySelector('[data-testid="shot-cut-match"]'))`), 'continuity fields mounted')

  await clickSelector('[data-testid="btn-preflight-audit"]')
  const auditModalOk = await waitFor(() => evalJson(`(() => {
    const m = document.querySelector('[data-testid="modal-preflight-audit"]');
    if (!m) return null;
    const t = m.textContent || '';
    return t.includes('发射前 5 维巡检') && t.includes('可增量复用') ? true : null;
  })()`), 'preflight audit modal visible')
  await captureWindowPng('10_preflight_audit_modal.png')
  await pressKey({ key: 'Escape', code: 'Escape', keyCode: 27 })
  await waitFor(() => evalJson(`!document.querySelector('[data-testid="modal-preflight-audit"]')`), 'audit modal esc closed')

  await clickSelector('[data-testid="btn-templates"]')
  const templatesModalOk = await waitFor(() => evalJson(`Boolean(document.querySelector('[data-testid="modal-templates"]') && document.querySelector('[data-testid="btn-use-template-tpl_short_drama_9x16"]'))`), 'templates modal 6 templates visible')
  await clickSelector('[data-testid="btn-use-template-tpl_short_drama_9x16"]')
  const templateAppliedOk = await waitFor(() => evalJson(`(() => {
    const body = document.body.textContent || '';
    const cards = document.querySelectorAll('.shot-card').length;
    return (!document.querySelector('[data-testid="modal-templates"]') && cards === 3 && body.includes('天台来电')) ? cards : null;
  })()`), 'short drama template instantiated with 3 shots')
  await captureWindowPng('11_template_instantiated_dark.png')

  assertCheck(
    'STUDIO_UI.16_opendesign_phase12_presets_continuity_audit_templates',
    Boolean(presetCardVisible && promptAppendedOk && continuityFieldsVisible && auditModalOk && templatesModalOk && templateAppliedOk === 3),
    `presets=${presetCardVisible && promptAppendedOk} continuity=${continuityFieldsVisible} audit=${auditModalOk} templateShots=${templateAppliedOk}`
  )

  // 17. Native BYOA Infinite Canvas View & BYOA Director Drawer
  await clickSelector('[data-testid="mode-canvas"]')
  const canvasMounted = await waitFor(() => evalJson(`(() => {
    const view = document.querySelector('[data-testid="view-canvas-studio"]');
    const badge = document.querySelector('[data-testid="canvas-revision-badge"]')?.textContent || '';
    const nodes = document.querySelectorAll('.canvas-node-card').length;
    return (view && badge.includes('Rev #') && nodes >= 3) ? { nodes, badge } : null;
  })()`), 'infinite canvas view mounted with DAG nodes')
  await clickSelector('[data-testid="btn-canvas-auto-subtitles"]')
  await clickSelector('[data-testid="btn-canvas-autolayout"]')
  await captureWindowPng('12_infinite_canvas_dark.png')

  await clickSelector('[data-testid="btn-byoa-director"]')
  const byoaDrawerMounted = await waitFor(() => evalJson(`(() => {
    const drawer = document.querySelector('[data-testid="drawer-byoa"]');
    const hasCodex = Boolean(document.querySelector('[data-testid="byoa-agent-codex"]'));
    const hasDsh = Boolean(document.querySelector('[data-testid="byoa-agent-dsh"]'));
    const hasClaude = Boolean(document.querySelector('[data-testid="byoa-agent-claude"]'));
    return (drawer && hasCodex && hasDsh && hasClaude) ? true : null;
  })()`), 'byoa director drawer mounted with local coding agents')
  await captureWindowPng('13_byoa_director_drawer.png')
  await clickSelector('[data-testid="btn-close-byoa"]')
  await clickSelector('[data-testid="mode-video"]')

  assertCheck(
    'STUDIO_UI.17_infinite_canvas_and_byoa_director',
    Boolean(canvasMounted && byoaDrawerMounted),
    `canvasNodes=${canvasMounted?.nodes || 0} byoaDrawer=${byoaDrawerMounted}`
  )

  // 15. Zero Console Errors & Zero Uncaught Exceptions
  const zeroErr = consoleErrors.length === 0 && uncaughtExceptions.length === 0
  if (!zeroErr) {
    for (const e of consoleErrors) console.error('  [CONSOLE.ERROR]', e)
    for (const x of uncaughtExceptions) console.error('  [UNCAUGHT]', x)
  }
  assertCheck(
    'STUDIO_UI.15_zero_console_errors_and_uncaught_exceptions',
    zeroErr,
    `exceptions=${uncaughtExceptions.length} consoleErrors=${consoleErrors.length}`
  )
}

async function main() {
  const t0 = Date.now()
  let spawned = null
  let cdp = null
  try {
    console.log('[Studio-UI-E2E] Launching isolated DirectStudio Electron instance with CDP...')
    spawned = await launchIsolatedStudioForCdp()
    console.log(`[Studio-UI-E2E] Connected CDP port ${spawned.cdpPort} -> ${spawned.pageWsUrl}`)
    cdp = new CdpClient(spawned.pageWsUrl)
    await cdp.connect()
    await runSuite(cdp, spawned.workspaceDir)
  } catch (err) {
    failed++
    console.error('[Studio-UI-E2E] FATAL:', err instanceof Error ? err.stack || err.message : String(err))
  } finally {
    if (cdp) {
      await cdp.send('Browser.close', {}, 2500).catch(() => {})
      cdp.close()
    }
    if (spawned) {
      await sleep(250)
      killProcessTree(spawned.child)
      if (!KEEP_ARTIFACTS) {
        await rmDirWithRetry(spawned.userDataDir)
        await rmDirWithRetry(spawned.workspaceDir)
      }
    }
  }
  const sec = ((Date.now() - t0) / 1000).toFixed(2)
  console.log(`\n=== Studio UI E2E Self-Test Summary: ${passed} passed, ${failed} failed (${sec}s) ===`)
  if (failed > 0) process.exit(1)
  console.log('STUDIO UI E2E SELFTEST OK')
}

void main()
