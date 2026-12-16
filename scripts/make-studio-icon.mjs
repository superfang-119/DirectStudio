#!/usr/bin/env node
// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial
/**
 * DirectStudio Windows & Cross-Platform Brand Icon Generator (Zero External Dependencies)
 *
 * Procedurally renders a 1024x1024 anti-aliased DirectStudio brand mark in the same
 * obsidian-darkroom + signal-orange (#ff4a1c) design family as DirectCut:
 *   - Obsidian rounded tile with machined top-lit bezel
 *   - Director's viewfinder corner brackets (signal-orange lower-right accent)
 *   - Brushed-silver & signal-orange geometric "S" monogram sliced cleanly at center inflection
 *
 * Outputs:
 *   - apps/studio/build/icon.png  (1024x1024 RGBA PNG)
 *   - apps/studio/build/icon.ico  (16/32/48/64/128/256 multi-size PNG-in-ICO)
 *
 * Usage:
 *   node scripts/make-studio-icon.mjs          # Generate icon assets
 *   node scripts/make-studio-icon.mjs --check  # Verify existing icon assets & headers
 */

import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { dirname, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'
import { deflateSync } from 'node:zlib'

const __dirname = dirname(fileURLToPath(import.meta.url))
const BUILD_DIR = resolve(__dirname, '..', 'apps', 'studio', 'build')
const PNG_PATH = resolve(BUILD_DIR, 'icon.png')
const ICO_PATH = resolve(BUILD_DIR, 'icon.ico')

const CRC_TABLE = new Uint32Array(256)
for (let i = 0; i < 256; i++) {
  let c = i
  for (let k = 0; k < 8; k++) {
    c = (c & 1) !== 0 ? 0xedb88320 ^ (c >>> 1) : c >>> 1
  }
  CRC_TABLE[i] = c >>> 0
}

function crc32(buf) {
  let c = 0xffffffff
  for (let i = 0; i < buf.length; i++) {
    c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8)
  }
  return (c ^ 0xffffffff) >>> 0
}

function makePngChunk(type, data) {
  const typeBuf = Buffer.from(type, 'ascii')
  const lenBuf = Buffer.alloc(4)
  lenBuf.writeUInt32BE(data.length, 0)
  const body = Buffer.concat([typeBuf, data])
  const crcBuf = Buffer.alloc(4)
  crcBuf.writeUInt32BE(crc32(body), 0)
  return Buffer.concat([lenBuf, body, crcBuf])
}

function encodePngRgba(width, height, rgba) {
  const sig = Buffer.from([137, 80, 78, 71, 13, 10, 26, 10])
  const ihdr = Buffer.alloc(13)
  ihdr.writeUInt32BE(width, 0)
  ihdr.writeUInt32BE(height, 4)
  ihdr[8] = 8
  ihdr[9] = 6
  const stride = width * 4
  const raw = Buffer.alloc((stride + 1) * height)
  for (let y = 0; y < height; y++) {
    const rowOff = y * (stride + 1)
    raw[rowOff] = 0
    rgba.copy(raw, rowOff + 1, y * stride, (y + 1) * stride)
  }
  const compressed = deflateSync(raw, { level: 9 })
  return Buffer.concat([
    sig,
    makePngChunk('IHDR', ihdr),
    makePngChunk('IDAT', compressed),
    makePngChunk('IEND', Buffer.alloc(0))
  ])
}

function clamp01(v) {
  return v < 0 ? 0 : v > 1 ? 1 : v
}

function smoothstep(edge0, edge1, x) {
  const t = clamp01((x - edge0) / (edge1 - edge0))
  return t * t * (3 - 2 * t)
}

function sdRoundedBox(px, py, cx, cy, hw, hh, r) {
  const qx = Math.abs(px - cx) - hw + r
  const qy = Math.abs(py - cy) - hh + r
  return Math.hypot(Math.max(qx, 0), Math.max(qy, 0)) + Math.min(Math.max(qx, qy), 0) - r
}

function sdSegment(px, py, ax, ay, bx, by) {
  const pax = px - ax
  const pay = py - ay
  const bax = bx - ax
  const bay = by - ay
  const denom = bax * bax + bay * bay
  const h = denom > 1e-12 ? clamp01((pax * bax + pay * bay) / denom) : 0
  return Math.hypot(pax - bax * h, pay - bay * h)
}

/**
 * Signed distance to the upper and lower C1-tangent arcs of geometric "S".
 * Upper arc center: (cx, cy1), radius R, open gap in ang in (-0.18*pi, +0.5*pi).
 * Lower arc center: (cx, cy2), radius R, active arc in ang in [-0.5*pi, +0.82*pi].
 */
function sdMonogramS(px, py, cx, cy, R, halfStroke) {
  const cy1 = cy - R
  const cy2 = cy + R

  // Upper arc
  const dx1 = px - cx
  const dy1 = py - cy1
  const ang1 = Math.atan2(dy1, dx1)
  const topOpenAng = -0.18 * Math.PI
  let d1
  if (ang1 > topOpenAng && ang1 < 0.5 * Math.PI) {
    const ex = cx + R * Math.cos(topOpenAng)
    const ey = cy1 + R * Math.sin(topOpenAng)
    const dEnd = Math.hypot(px - ex, py - ey)
    const dMid = Math.hypot(px - cx, py - cy)
    d1 = Math.min(dEnd, dMid)
  } else {
    d1 = Math.abs(Math.hypot(dx1, dy1) - R)
  }

  // Lower arc
  const dx2 = px - cx
  const dy2 = py - cy2
  const ang2 = Math.atan2(dy2, dx2)
  const botOpenAng = 0.82 * Math.PI
  let d2
  if (ang2 >= -0.5 * Math.PI && ang2 <= botOpenAng) {
    d2 = Math.abs(Math.hypot(dx2, dy2) - R)
  } else {
    const ex = cx + R * Math.cos(botOpenAng)
    const ey = cy2 + R * Math.sin(botOpenAng)
    const dEnd = Math.hypot(px - ex, py - ey)
    const dMid = Math.hypot(px - cx, py - cy)
    d2 = Math.min(dEnd, dMid)
  }

  return Math.min(d1, d2) - halfStroke
}

function blendOver(dst, r, g, b, a) {
  const sa = clamp01(a)
  if (sa <= 0) return
  const da = dst[3]
  const outA = sa + da * (1 - sa)
  if (outA <= 1e-6) return
  dst[0] = (r * sa + dst[0] * da * (1 - sa)) / outA
  dst[1] = (g * sa + dst[1] * da * (1 - sa)) / outA
  dst[2] = (b * sa + dst[2] * da * (1 - sa)) / outA
  dst[3] = outA
}

function sampleStudioIcon(u, v) {
  const col = [0, 0, 0, 0]
  const px = 1 / 1024

  // 1. Obsidian rounded tile
  const dOuter = sdRoundedBox(u, v, 0.5, 0.5, 0.432, 0.432, 0.195)
  const outerMask = 1 - smoothstep(-1.5 * px, 1.5 * px, dOuter)
  if (outerMask <= 0) return col

  const diagT = clamp01(u * 0.35 + v * 0.65)
  const topSheen = Math.max(0, 1 - Math.hypot((u - 0.34) * 1.1, (v - 0.22) * 1.35) / 0.72) ** 2.4
  const orangeGlow = Math.max(0, 1 - Math.hypot((u - 0.56) * 1.1, (v - 0.56) * 1.1) / 0.62) ** 2.1
  blendOver(
    col,
    10 + (1 - diagT) * 14 + topSheen * 18 + orangeGlow * 54,
    11 + (1 - diagT) * 14 + topSheen * 20 + orangeGlow * 16,
    14 + (1 - diagT) * 17 + topSheen * 26 + orangeGlow * 8,
    outerMask
  )

  const dRim = Math.abs(dOuter + 0.008) - 0.0038
  const rimLight = 0.15 + (1 - v) * 0.28 + orangeGlow * 0.18
  blendOver(col, 244, 246, 250, (1 - smoothstep(-1.2 * px, 1.2 * px, dRim)) * outerMask * rimLight)

  // 2. Director viewfinder brackets (upper 3 cool silver, lower-right signal orange)
  const vfMin = 0.182
  const vfMax = 0.818
  const vfArm = 0.068
  const vfThick = 0.0078
  const silverBrackets = [
    [vfMin, vfMin, vfMin + vfArm, vfMin],
    [vfMin, vfMin, vfMin, vfMin + vfArm],
    [vfMax, vfMin, vfMax - vfArm, vfMin],
    [vfMax, vfMin, vfMax, vfMin + vfArm],
    [vfMin, vfMax, vfMin + vfArm, vfMax],
    [vfMin, vfMax, vfMin, vfMax - vfArm]
  ]
  let dSilverB = 10
  for (const [ax, ay, bx, by] of silverBrackets) {
    dSilverB = Math.min(dSilverB, sdSegment(u, v, ax, ay, bx, by) - vfThick)
  }
  blendOver(col, 224, 232, 244, (1 - smoothstep(-1.4 * px, 1.4 * px, dSilverB)) * outerMask * 0.26)

  const orangeBrackets = [
    [vfMax, vfMax, vfMax - vfArm, vfMax],
    [vfMax, vfMax, vfMax, vfMax - vfArm]
  ]
  let dOrangeB = 10
  for (const [ax, ay, bx, by] of orangeBrackets) {
    dOrangeB = Math.min(dOrangeB, sdSegment(u, v, ax, ay, bx, by) - vfThick * 1.15)
  }
  blendOver(col, 255, 74, 28, (1 - smoothstep(-1.4 * px, 1.4 * px, dOrangeB)) * outerMask * 0.92)

  // 3. Geometric "S" sculpted with diagonal signal-orange energy accent
  const dMono = sdMonogramS(u, v, 0.5, 0.5, 0.124, 0.044)
  const dShadow = sdMonogramS(u - 0.008, v - 0.014, 0.5, 0.5, 0.124, 0.046)
  blendOver(col, 0, 0, 0, (1 - smoothstep(-0.008, 0.032, dShadow)) * outerMask * 0.52)

  // Diagonal signal-orange studio badge backing pill behind the inflection core
  const dBadge = sdRoundedBox(u, v, 0.5, 0.5, 0.235, 0.235, 0.09)
  const dBadgeRing = Math.abs(dBadge) - 0.0045
  blendOver(col, 255, 74, 28, (1 - smoothstep(-1.4 * px, 1.4 * px, dBadgeRing)) * outerMask * 0.35)

  const monoMask = (1 - smoothstep(-1.5 * px, 1.5 * px, dMono)) * outerMask
  if (monoMask > 0) {
    // Upper half brushed titanium silver -> lower half signal-orange cinema blade gradient
    const gradT = clamp01((v - 0.32) / 0.36)
    const mr = 248 + gradT * 7
    const mg = 249 - gradT * 170
    const mb = 252 - gradT * 218
    blendOver(col, mr, mg, mb, monoMask)

    const edgeBand = (1 - smoothstep(0, 0.013, -dMono)) * monoMask
    const specDir = clamp01(1 - (u * 0.4 + v * 0.6))
    blendOver(col, 255, 255, 255, edgeBand * (0.24 + specDir * 0.34))
  }

  return col
}

function renderMasterRgba(size) {
  const buf = Buffer.alloc(size * size * 4)
  const offsets = [0.25, 0.75]
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      let r = 0
      let g = 0
      let b = 0
      let a = 0
      for (let sy = 0; sy < 2; sy++) {
        for (let sx = 0; sx < 2; sx++) {
          const s = sampleStudioIcon((x + offsets[sx]) / size, (y + offsets[sy]) / size)
          r += s[0] * s[3]
          g += s[1] * s[3]
          b += s[2] * s[3]
          a += s[3]
        }
      }
      const off = (y * size + x) * 4
      const avgA = a * 0.25
      if (avgA > 1e-6) {
        buf[off] = Math.round(Math.min(255, r / a))
        buf[off + 1] = Math.round(Math.min(255, g / a))
        buf[off + 2] = Math.round(Math.min(255, b / a))
        buf[off + 3] = Math.round(Math.min(255, avgA * 255))
      }
    }
  }
  return buf
}

function downsampleRgba(src, srcSize, dstSize) {
  if (srcSize === dstSize) return src
  const out = Buffer.alloc(dstSize * dstSize * 4)
  const scale = srcSize / dstSize
  for (let dy = 0; dy < dstSize; dy++) {
    const sy0 = Math.floor(dy * scale)
    const sy1 = Math.max(sy0 + 1, Math.min(srcSize, Math.round((dy + 1) * scale)))
    for (let dx = 0; dx < dstSize; dx++) {
      const sx0 = Math.floor(dx * scale)
      const sx1 = Math.max(sx0 + 1, Math.min(srcSize, Math.round((dx + 1) * scale)))
      let pr = 0
      let pg = 0
      let pb = 0
      let pa = 0
      let count = 0
      for (let sy = sy0; sy < sy1; sy++) {
        for (let sx = sx0; sx < sx1; sx++) {
          const idx = (sy * srcSize + sx) * 4
          const a = src[idx + 3] / 255
          pr += src[idx] * a
          pg += src[idx + 1] * a
          pb += src[idx + 2] * a
          pa += a
          count += 1
        }
      }
      const o = (dy * dstSize + dx) * 4
      const avgA = pa / Math.max(1, count)
      if (avgA > 1e-6) {
        out[o] = Math.round(Math.min(255, pr / pa))
        out[o + 1] = Math.round(Math.min(255, pg / pa))
        out[o + 2] = Math.round(Math.min(255, pb / pa))
        out[o + 3] = Math.round(Math.min(255, avgA * 255))
      }
    }
  }
  return out
}

function encodeIco(entries) {
  const header = Buffer.alloc(6)
  header.writeUInt16LE(0, 0)
  header.writeUInt16LE(1, 2)
  header.writeUInt16LE(entries.length, 4)

  const dirBuf = Buffer.alloc(entries.length * 16)
  let offset = 6 + dirBuf.length
  entries.forEach((entry, i) => {
    const base = i * 16
    dirBuf[base] = entry.size >= 256 ? 0 : entry.size
    dirBuf[base + 1] = entry.size >= 256 ? 0 : entry.size
    dirBuf[base + 2] = 0
    dirBuf[base + 3] = 0
    dirBuf.writeUInt16LE(1, base + 4)
    dirBuf.writeUInt16LE(32, base + 6)
    dirBuf.writeUInt32LE(entry.png.length, base + 8)
    dirBuf.writeUInt32LE(offset, base + 12)
    offset += entry.png.length
  })

  return Buffer.concat([header, dirBuf, ...entries.map((e) => e.png)])
}

function checkIcons() {
  const required = [
    {
      path: PNG_PATH,
      label: 'icon.png',
      check: (b) =>
        b.length > 1000 &&
        b.subarray(0, 8).equals(Buffer.from([137, 80, 78, 71, 13, 10, 26, 10])) &&
        b.readUInt32BE(16) === 1024 &&
        b.readUInt32BE(20) === 1024
    },
    {
      path: ICO_PATH,
      label: 'icon.ico',
      check: (b) =>
        b.length > 1000 &&
        b.readUInt16LE(0) === 0 &&
        b.readUInt16LE(2) === 1 &&
        b.readUInt16LE(4) >= 6
    }
  ]
  let failed = false
  for (const item of required) {
    if (!existsSync(item.path)) {
      console.error(`[make-studio-icon] MISSING: ${item.path}`)
      failed = true
      continue
    }
    const buf = readFileSync(item.path)
    if (!item.check(buf)) {
      console.error(`[make-studio-icon] INVALID HEADER/SIZE: ${item.label} (${buf.length} B)`)
      failed = true
      continue
    }
    console.log(`[make-studio-icon] OK ${item.label} (${buf.length} bytes)`)
  }
  if (failed) process.exit(1)
}

function main() {
  if (process.argv.includes('--check')) {
    checkIcons()
    return
  }

  mkdirSync(BUILD_DIR, { recursive: true })
  const master1024 = renderMasterRgba(1024)
  const pngBySize = new Map()
  for (const sz of [16, 32, 48, 64, 128, 256, 1024]) {
    const rgba = downsampleRgba(master1024, 1024, sz)
    pngBySize.set(sz, encodePngRgba(sz, sz, rgba))
  }

  const png1024 = pngBySize.get(1024)
  writeFileSync(PNG_PATH, png1024)

  const icoBuf = encodeIco([16, 32, 48, 64, 128, 256].map((size) => ({ size, png: pngBySize.get(size) })))
  writeFileSync(ICO_PATH, icoBuf)

  console.log('[make-studio-icon] Generated:')
  console.log(`  - ${PNG_PATH} (${png1024.length} bytes, 1024x1024)`)
  console.log(`  - ${ICO_PATH} (${icoBuf.length} bytes, 6 sizes: 16..256)`)
}

main()
