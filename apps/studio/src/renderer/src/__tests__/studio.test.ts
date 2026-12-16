// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import assert from 'node:assert/strict'
import { describe, it } from 'node:test'
import {
  alignDim32,
  alignH3Frames,
  buildAgentMcpConfigs,
  buildMediaUrl,
  detectPromptWarnings,
  isVideoPath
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
})
