// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import assert from 'node:assert/strict'
import { describe, it } from 'node:test'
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
})
