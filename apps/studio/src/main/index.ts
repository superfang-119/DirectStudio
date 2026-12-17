// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import { app, BrowserWindow, clipboard, dialog, ipcMain, net, protocol, shell } from 'electron'
import { existsSync, mkdirSync, statSync, writeFileSync } from 'fs'
import { dirname, join, resolve } from 'path'
import { pathToFileURL } from 'url'
import { buildAgentMcpConfigs } from '../shared/studioTypes'
import { configureAgentHost, detectAllAgentHosts, installHostSkills } from './mcpHosts'
import { cancelByoaDirectorTurn, discoverLocalByoaAgents, runByoaDirectorTurn } from './byoaAgents'
import { studioBridge } from './studioBridge'

protocol.registerSchemesAsPrivileged([
  {
    scheme: 'studio-media',
    privileges: {
      standard: true,
      secure: true,
      supportFetchAPI: true,
      stream: true,
      corsEnabled: true
    }
  }
])

let mainWin: BrowserWindow | null = null

function parseMcpPort(): number {
  const raw = process.env.DIRECTSTUDIO_MCP_PORT
  if (raw !== undefined && raw.trim() !== '') {
    const n = Number(raw)
    if (Number.isInteger(n) && n >= 0 && n <= 65535) return n
  }
  return 47921
}

function getWorkspaceDefault(): string {
  if (process.env.DIRECTSTUDIO_WORKSPACE && process.env.DIRECTSTUDIO_WORKSPACE.trim()) {
    return process.env.DIRECTSTUDIO_WORKSPACE.trim()
  }
  return join(app.getPath('documents'), 'DirectStudio')
}

function registerMediaProtocol(): void {
  protocol.handle('studio-media', (request) => {
    try {
      const u = new URL(request.url)
      const rawPath = u.searchParams.get('path') || ''
      if (!rawPath || !existsSync(rawPath)) {
        return new Response('Media file not found', { status: 404 })
      }
      const st = statSync(rawPath)
      if (!st.isFile()) {
        return new Response('Forbidden: non-file target', { status: 403 })
      }
      return net.fetch(pathToFileURL(rawPath).toString(), { headers: request.headers })
    } catch {
      return new Response('Bad studio-media request', { status: 400 })
    }
  })
}

function registerIpc(): void {
  ipcMain.handle('studio:callTool', async (_evt, name: string, args: Record<string, unknown>) => {
    return studioBridge.callTool(name, args || {})
  })

  ipcMain.handle('studio:getMcpStatus', () => {
    return studioBridge.getMcpStatus()
  })

  ipcMain.handle('studio:getAgentConfigs', () => {
    const st = studioBridge.getMcpStatus()
    return buildAgentMcpConfigs(st.url, studioBridge.locateCliExePath())
  })

  ipcMain.handle('studio:detectAgentHosts', () => {
    return detectAllAgentHosts()
  })

  ipcMain.handle('studio:setupAgentHost', (_evt, host: string, transport: 'stdio' | 'http' = 'stdio', installSkills = true) => {
    const st = studioBridge.getMcpStatus()
    return configureAgentHost(host, transport, studioBridge.locateCliExePath(), st.url || 'http://127.0.0.1:47921/mcp', installSkills)
  })

  ipcMain.handle('studio:installAgentSkills', (_evt, host: string) => {
    return installHostSkills(host)
  })

  ipcMain.handle('studio:discoverByoaAgents', () => {
    return discoverLocalByoaAgents()
  })

  ipcMain.handle(
    'studio:runByoaTurn',
    (_evt, opts: { agentId: string; model?: string; prompt: string; projectSummary?: string }) => {
      const st = studioBridge.getMcpStatus()
      return runByoaDirectorTurn(
        {
          agentId: opts.agentId,
          model: opts.model,
          prompt: opts.prompt,
          mcpUrl: st.url || 'http://127.0.0.1:47921/mcp',
          workspaceDir: getWorkspaceDefault(),
          projectSummary: opts.projectSummary || ''
        },
        (evt) => {
          if (mainWin && !mainWin.isDestroyed()) {
            mainWin.webContents.send('studio:byoaEvent', evt)
          }
        }
      )
    }
  )

  ipcMain.handle('studio:cancelByoaTurn', () => {
    return cancelByoaDirectorTurn()
  })

  ipcMain.handle('studio:pickFile', async (_evt, opts?: { title?: string; filters?: Array<{ name: string; extensions: string[] }> }) => {
    if (!mainWin) return null
    const r = await dialog.showOpenDialog(mainWin, {
      title: opts?.title || '选择文件',
      properties: ['openFile'],
      filters: opts?.filters
    })
    return r.canceled || r.filePaths.length === 0 ? null : r.filePaths[0]
  })

  ipcMain.handle('studio:saveFile', async (_evt, opts?: { title?: string; defaultPath?: string; filters?: Array<{ name: string; extensions: string[] }> }) => {
    if (!mainWin) return null
    const r = await dialog.showSaveDialog(mainWin, {
      title: opts?.title || '保存文件',
      defaultPath: opts?.defaultPath,
      filters: opts?.filters
    })
    return r.canceled || !r.filePath ? null : r.filePath
  })

  ipcMain.handle('studio:openPath', async (_evt, targetPath: string) => {
    if (!targetPath) return false
    if (/^https?:\/\//i.test(targetPath)) {
      await shell.openExternal(targetPath)
      return true
    }
    if (existsSync(targetPath)) {
      shell.showItemInFolder(targetPath)
      return true
    }
    return false
  })

  ipcMain.handle('studio:saveTempMask', (_evt, dataUrl: string) => {
    if (!dataUrl || typeof dataUrl !== 'string') return null
    const m = dataUrl.match(/^data:image\/\w+;base64,(.+)$/)
    const b64 = m ? m[1] : dataUrl
    const maskDir = join(getWorkspaceDefault(), 'masks')
    mkdirSync(maskDir, { recursive: true })
    const outPath = join(maskDir, `mask_${Date.now()}.png`)
    writeFileSync(outPath, Buffer.from(b64, 'base64'))
    return outPath
  })

  ipcMain.handle('studio:copyText', (_evt, text: string) => {
    clipboard.writeText(text || '')
    return true
  })
}

function resolveWindowIcon(): string | undefined {
  const cands = [
    resolve(process.resourcesPath || '', 'icon.ico'),
    join(__dirname, '../../build/icon.ico'),
    join(__dirname, '../../build/icon.png')
  ]
  for (const p of cands) {
    if (existsSync(p)) return p
  }
  return undefined
}

async function createMainWindow(): Promise<void> {
  const iconPath = resolveWindowIcon()
  mainWin = new BrowserWindow({
    width: 1480,
    height: 920,
    minWidth: 1120,
    minHeight: 720,
    backgroundColor: '#0B0C0E',
    title: 'DirectStudio',
    ...(iconPath ? { icon: iconPath } : {}),
    show: false,
    webPreferences: {
      preload: join(__dirname, '../preload/index.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false
    }
  })

  mainWin.once('ready-to-show', () => {
    mainWin?.show()
  })

  mainWin.on('closed', () => {
    mainWin = null
  })

  const devUrl = process.env['ELECTRON_RENDERER_URL']
  if (devUrl) {
    await mainWin.loadURL(devUrl)
  } else {
    await mainWin.loadFile(join(__dirname, '../renderer/index.html'))
  }

  const smokePng = process.env.DIRECTSTUDIO_SMOKE_SCREENSHOT
  if (smokePng && mainWin) {
    const outDir = dirname(resolve(smokePng))
    mkdirSync(outDir, { recursive: true })
    setTimeout(async () => {
      try {
        if (!mainWin || mainWin.isDestroyed()) return
        const img = await mainWin.webContents.capturePage()
        const fs = await import('fs')
        fs.writeFileSync(resolve(smokePng), img.toPNG())
      } finally {
        app.quit()
      }
    }, 1800)
  }
}

const allowMultiInstance = process.env.DIRECTSTUDIO_ALLOW_MULTI_INSTANCE === '1'
const gotInstanceLock = allowMultiInstance ? true : app.requestSingleInstanceLock()

if (!gotInstanceLock) {
  app.quit()
} else {
  if (!allowMultiInstance) {
    app.on('second-instance', () => {
      if (mainWin) {
        if (mainWin.isMinimized()) mainWin.restore()
        mainWin.focus()
      }
    })
  }

  app.whenReady().then(async () => {
    const ws = getWorkspaceDefault()
    mkdirSync(ws, { recursive: true })

    studioBridge.ensureLoaded(ws)
    const port = parseMcpPort()
    const mcpRes = studioBridge.startMcp(port)
    if (!mcpRes.ok) {
      // Fallback to ephemeral port if default 47921 is occupied
      studioBridge.startMcp(0)
    }

    const initProj = process.env.DIRECTSTUDIO_INITIAL_PROJECT
    if (initProj && existsSync(initProj)) {
      await studioBridge.callTool('open_studio_project', { path: initProj })
    }

    registerMediaProtocol()
    registerIpc()
    await createMainWindow()
  })
}

app.on('before-quit', () => {
  cancelByoaDirectorTurn()
  studioBridge.shutdown()
})

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') {
    app.quit()
  }
})
