// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import assert from 'node:assert/strict'
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import { describe, it } from 'node:test'
import { DIRECTOR_PRESET_CARDS, DIRECTOR_PRESET_TABS, appendPresetSnippet } from '../../../shared/directorPresets.ts'
import { detectAgentHosts, setupAgentHost } from '../../../../../../scripts/setup-mcp.mjs'
import {
  IMAGE_ASPECT_RATIOS,
  IMAGE_RESOLUTION_TIERS,
  VIDEO_ASPECT_RATIOS,
  VIDEO_RESOLUTION_TIERS,
  alignDim32,
  alignH3Frames,
  buildAgentMcpConfigs,
  buildMediaUrl,
  detectPromptWarnings,
  framesFromDurationSec,
  isVideoPath,
  resolveImageDimensions,
  resolveVideoDimensions
} from '../../../shared/studioTypes.ts'

describe('DirectStudio Renderer Helpers', () => {
  it('aligns H3 frame counts to 17k+5 grid within [5, 362]', () => {
    assert.equal(alignH3Frames(49), 56)
    assert.equal(alignH3Frames(56), 56)
    assert.equal(alignH3Frames(90), 90)
    assert.equal(alignH3Frames(500), 362)
    assert.equal(alignH3Frames(1), 5)
  })

  it('aligns dimensions to positive multiples of 32', () => {
    assert.equal(alignDim32(480), 480)
    assert.equal(alignDim32(272), 288)
    assert.equal(alignDim32(1080), 1088)
    assert.equal(alignDim32(544), 544)
  })

  it('detects CFG=1.0 negative phrases only on video modes', () => {
    const bad = detectPromptWarnings('A quiet room with no music and no crying.', 'fl2va')
    assert.equal(bad.length, 2)
    const okImg = detectPromptWarnings('Poster with no text clutter', 'image')
    assert.equal(okImg.length, 0)
    const okVid = detectPromptWarnings('Warm morning sunlight on smiling woman turning softly.', 'i2va')
    assert.equal(okVid.length, 0)
  })

  it('builds safe studio-media URLs and MCP client configs', () => {
    const url = buildMediaUrl('E:\\中文目录\\test shot.mp4')
    assert.match(url, /^studio-media:\/\/local\?path=/)
    assert.equal(isVideoPath('clip.mp4'), true)
    assert.equal(isVideoPath('frame.png'), false)

    const cfgs = buildAgentMcpConfigs('http://127.0.0.1:47921/mcp', 'directstudio-cli.exe')
    const values = Object.values(cfgs)
    assert.equal(values.length, 2)
    assert.ok(values[0].includes('47921/mcp'))
    assert.ok(values[1].includes('--mcp'))
  })

  it('resolves 32px-aligned image dimensions across all resolution tiers and aspect ratios', () => {
    assert.deepEqual(resolveImageDimensions('2k', '16:9'), { width: 2048, height: 1152 })
    assert.deepEqual(resolveImageDimensions('1k', '9:16'), { width: 768, height: 1344 })
    assert.deepEqual(resolveImageDimensions('1.5k', '3:4'), { width: 1152, height: 1536 })
    assert.deepEqual(resolveImageDimensions('720p', '21:9'), { width: 1152, height: 512 })
    for (const tier of IMAGE_RESOLUTION_TIERS) {
      for (const ratio of IMAGE_ASPECT_RATIOS) {
        const d = resolveImageDimensions(tier.id, ratio.id)
        assert.equal(d.width % 32, 0)
        assert.equal(d.height % 32, 0)
      }
    }
  })

  it('resolves 32px-aligned video dimensions and duration-to-frame mappings', () => {
    assert.equal(framesFromDurationSec(2, 24), 56)
    assert.equal(framesFromDurationSec(3, 24), 73)
    assert.equal(framesFromDurationSec(5, 24), 124)
    assert.equal(framesFromDurationSec(8, 24), 192)
    assert.equal(framesFromDurationSec(10, 24), 243)
    assert.equal(framesFromDurationSec(15, 24), 362)

    assert.deepEqual(resolveVideoDimensions('480p', '9:16'), { width: 480, height: 832 })
    assert.deepEqual(resolveVideoDimensions('544p', '21:9'), { width: 1120, height: 480 })
    assert.deepEqual(resolveVideoDimensions('768p', '4:3'), { width: 1152, height: 864 })
    assert.deepEqual(resolveVideoDimensions('1080p', '16:9'), { width: 1920, height: 1088 })
    for (const tier of VIDEO_RESOLUTION_TIERS) {
      for (const ratio of VIDEO_ASPECT_RATIOS) {
        const d = resolveVideoDimensions(tier.id, ratio.id)
        assert.equal(d.width % 32, 0)
        assert.equal(d.height % 32, 0)
      }
    }
  })

  it('validates 6-dimension director presets have zero forbidden terms or H3 poison words', () => {
    assert.equal(DIRECTOR_PRESET_TABS.length, 6)
    assert.equal(DIRECTOR_PRESET_CARDS.length, 24)
    const forbidden = /(seedream|dreamina|jimeng|即梦|no music|no background music|without music|dewy|glossy|perspiration sheen|dramatic teal and orange)/i
    for (const c of DIRECTOR_PRESET_CARDS) {
      assert.ok(c.promptSnippet.trim().length > 20, `Preset ${c.id} snippet too short`)
      assert.equal(forbidden.test(c.promptSnippet), false, `Forbidden term in ${c.id}`)
      assert.equal(forbidden.test(c.description), false, `Forbidden term in ${c.id} desc`)
    }
    const once = appendPresetSnippet('Warm morning room', DIRECTOR_PRESET_CARDS[0].promptSnippet)
    const twice = appendPresetSnippet(once, DIRECTOR_PRESET_CARDS[0].promptSnippet)
    assert.equal(once, twice)
  })

  it('safely configures and uninstalls DirectStudio MCP entries in JSON and Codex TOML without clobbering existing servers', () => {
    const tmpRoot = mkdtempSync(path.join(os.tmpdir(), 'directstudio_mcp_setup_'))
    try {
      const jsonCfg = path.join(tmpRoot, 'claude.json')
      writeFileSync(jsonCfg, JSON.stringify({ mcpServers: { existing_tool: { command: 'foo' } }, theme: 'dark' }, null, 2))
      setupAgentHost('claude', { configFile: jsonCfg, transport: 'http', endpoint: 'http://127.0.0.1:47921/mcp' })
      const parsedAfterAdd = JSON.parse(readFileSync(jsonCfg, 'utf-8'))
      assert.deepEqual(parsedAfterAdd.mcpServers.existing_tool, { command: 'foo' })
      assert.equal(parsedAfterAdd.theme, 'dark')
      assert.deepEqual(parsedAfterAdd.mcpServers.directstudio, { url: 'http://127.0.0.1:47921/mcp' })

      setupAgentHost('claude', { configFile: jsonCfg, uninstall: true })
      const parsedAfterDel = JSON.parse(readFileSync(jsonCfg, 'utf-8'))
      assert.deepEqual(parsedAfterDel.mcpServers.existing_tool, { command: 'foo' })
      assert.equal(parsedAfterDel.mcpServers.directstudio, undefined)

      const tomlCfg = path.join(tmpRoot, 'codex_config.toml')
      writeFileSync(tomlCfg, 'model = "gpt-5"\n\n[mcp_servers.other]\ncommand = "bar"\n')
      setupAgentHost('codex', { configFile: tomlCfg, transport: 'stdio', cliExe: 'C:\\DirectStudio\\directstudio-cli.exe' })
      const tomlAdd = readFileSync(tomlCfg, 'utf-8')
      assert.ok(tomlAdd.includes('model = "gpt-5"'))
      assert.ok(tomlAdd.includes('[mcp_servers.other]'))
      assert.ok(tomlAdd.includes('[mcp_servers.directstudio]'))
      assert.ok(tomlAdd.includes('args = ["--mcp"]'))

      setupAgentHost('codex', { configFile: tomlCfg, uninstall: true })
      const tomlDel = readFileSync(tomlCfg, 'utf-8')
      assert.ok(tomlDel.includes('[mcp_servers.other]'))
      assert.equal(tomlDel.includes('[mcp_servers.directstudio]'), false)

      const hosts = detectAgentHosts({ homeDir: tmpRoot, appDataDir: tmpRoot })
      assert.equal(hosts.length, 12)
      assert.ok(hosts.some((h) => h.host === 'dsh'))
      assert.ok(hosts.some((h) => h.host === 'workbuddy'))

      const dshCfg = path.join(tmpRoot, 'dsh_mcp.json')
      const resDsh = setupAgentHost('dsh', { configFile: dshCfg, transport: 'http', homeDir: tmpRoot, installSkills: true })
      assert.equal(resDsh.ok, true)
      assert.equal(resDsh.skillsInstalled, true)
      assert.ok(JSON.parse(readFileSync(dshCfg, 'utf-8')).mcpServers.directstudio.url.includes('47921'))
    } finally {
      rmSync(tmpRoot, { recursive: true, force: true })
    }
  })
})
