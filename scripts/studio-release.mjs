#!/usr/bin/env node
// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial
/**
 * DirectStudio Windows Release Preflight & Metadata Generator
 *
 * Verifies:
 *   1. Version parity across apps/studio/package.json, studio_mcp_engine.cpp, studio_mcp_transport.cpp
 *   2. Brand icons via scripts/make-studio-icon.mjs --check
 *   3. Optional SHA256SUMS.txt + latest.yml + appcast.xml generation in dist-studio/
 *
 * Usage:
 *   node scripts/studio-release.mjs --dry-run
 *   node scripts/studio-release.mjs --emit-metadata --dist-dir dist-studio
 */

import { execFileSync } from 'node:child_process'
import { createHash } from 'node:crypto'
import { existsSync, readdirSync, readFileSync, statSync, writeFileSync } from 'node:fs'
import { dirname, extname, join, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'

const __dirname = dirname(fileURLToPath(import.meta.url))
const DEFAULT_ROOT = resolve(__dirname, '..')
const ARTIFACT_EXTS = new Set(['.exe', '.msi', '.zip'])

function escapeXml(raw) {
  return String(raw ?? '')
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&apos;')
}

function extractCppVersion(cppSource) {
  const m = String(cppSource || '').match(/"version"\s*,\s*"([0-9]+\.[0-9]+\.[0-9]+(?:-[0-9A-Za-z.-]+)?)"/)
  return m ? m[1] : null
}

function checkVersionConsistency(rootDir = DEFAULT_ROOT) {
  const studioPkgPath = join(rootDir, 'apps', 'studio', 'package.json')
  const mcpEnginePath = join(rootDir, 'native', 'studio_mcp', 'src', 'studio_mcp_engine.cpp')
  const mcpTransportPath = join(rootDir, 'native', 'studio_mcp', 'src', 'studio_mcp_transport.cpp')

  const studioPkg = existsSync(studioPkgPath) ? JSON.parse(readFileSync(studioPkgPath, 'utf-8')).version ?? null : null
  const mcpEngine = existsSync(mcpEnginePath) ? extractCppVersion(readFileSync(mcpEnginePath, 'utf-8')) : null
  const mcpTransport = existsSync(mcpTransportPath) ? extractCppVersion(readFileSync(mcpTransportPath, 'utf-8')) : null

  const sources = { studioPkg, mcpEngine, mcpTransport }
  const values = Object.values(sources).filter((v) => typeof v === 'string' && v.length > 0)
  const unique = Array.from(new Set(values))
  const mismatches = []

  if (!studioPkg) mismatches.push('Missing version in apps/studio/package.json')
  if (!mcpEngine) mismatches.push('Missing version in native/studio_mcp/src/studio_mcp_engine.cpp')
  if (!mcpTransport) mismatches.push('Missing version in native/studio_mcp/src/studio_mcp_transport.cpp')
  if (unique.length > 1) {
    mismatches.push(`Version mismatch: ${JSON.stringify(sources)}`)
  }

  return {
    ok: mismatches.length === 0 && unique.length === 1,
    version: studioPkg || mcpEngine || '0.0.0',
    sources,
    mismatches
  }
}

function computeBufferDigests(buf) {
  return {
    sha256: createHash('sha256').update(buf).digest('hex'),
    sha512Base64: createHash('sha512').update(buf).digest('base64'),
    size: buf.byteLength
  }
}

function collectDistArtifacts(distDir) {
  if (!distDir || !existsSync(distDir)) return []
  const out = []
  for (const name of readdirSync(distDir).sort()) {
    const full = join(distDir, name)
    let st
    try {
      st = statSync(full)
    } catch {
      continue
    }
    if (!st.isFile() || st.size <= 0) continue
    if (!ARTIFACT_EXTS.has(extname(name.toLowerCase()))) continue
    out.push({ filename: name, ...computeBufferDigests(readFileSync(full)) })
  }
  return out
}

function buildSha256Sums(entries) {
  const sorted = [...entries].sort((a, b) => (a.filename < b.filename ? -1 : a.filename > b.filename ? 1 : 0))
  return sorted.map((e) => `${e.sha256}  ${e.filename}`).join('\n') + (sorted.length > 0 ? '\n' : '')
}

function buildLatestYml({ version, releaseDate, files }) {
  const primary = files.find((f) => f.filename.includes('setup')) || files[0] || {
    filename: `DirectStudio-${version}-win-x64-setup.exe`,
    sha512Base64: '',
    size: 0
  }
  const lines = [`version: ${version}`, 'files:']
  for (const f of files) {
    lines.push(`  - url: ${f.filename}`)
    lines.push(`    sha512: ${f.sha512Base64}`)
    lines.push(`    size: ${f.size}`)
  }
  lines.push(`path: ${primary.filename}`)
  lines.push(`sha512: ${primary.sha512Base64}`)
  lines.push(`releaseDate: '${releaseDate}'`)
  return lines.join('\n') + '\n'
}

function buildAppcastXml({ version, releaseDate, items, repoSlug = 'superfang-119/DirectStudio' }) {
  const safeVer = escapeXml(version)
  const pubDate = new Date(releaseDate).toUTCString()
  const baseUrl = `https://github.com/${repoSlug}/releases/download/v${encodeURIComponent(version)}`
  const blocks = items
    .map((it) => [
      '    <item>',
      `      <title>DirectStudio ${safeVer} (windows)</title>`,
      `      <pubDate>${escapeXml(pubDate)}</pubDate>`,
      `      <sparkle:version>${safeVer}</sparkle:version>`,
      `      <sparkle:shortVersionString>${safeVer}</sparkle:shortVersionString>`,
      `      <sparkle:os>windows</sparkle:os>`,
      `      <enclosure url="${escapeXml(`${baseUrl}/${encodeURIComponent(it.filename)}`)}" length="${Number(it.size) || 0}" type="application/octet-stream" sparkle:sha256="${escapeXml(it.sha256)}" />`,
      '    </item>'
    ].join('\n'))
    .join('\n')

  return [
    '<?xml version="1.0" encoding="utf-8"?>',
    '<rss version="2.0" xmlns:sparkle="http://www.andymatuschak.org/xml-namespaces/sparkle">',
    '  <channel>',
    '    <title>DirectStudio Updates</title>',
    `    <link>https://github.com/${escapeXml(repoSlug)}/releases</link>`,
    '    <description>Official DirectStudio Windows releases</description>',
    '    <language>en</language>',
    blocks,
    '  </channel>',
    '</rss>',
    ''
  ].join('\n')
}

function runMain() {
  const argv = process.argv.slice(2)
  const dryRun = argv.includes('--dry-run')
  const emitMetadata = argv.includes('--emit-metadata')
  const ddIdx = argv.indexOf('--dist-dir')
  const distDir = ddIdx >= 0 && argv[ddIdx + 1] ? resolve(argv[ddIdx + 1]) : join(DEFAULT_ROOT, 'dist-studio')

  console.log(`[DirectStudio studio-release.mjs] Mode: ${dryRun ? 'DRY-RUN' : emitMetadata ? 'EMIT-METADATA' : 'PREFLIGHT'}`)

  const verCheck = checkVersionConsistency(DEFAULT_ROOT)
  console.log(
    `[1/3] Version parity: ${verCheck.ok ? 'PASS' : 'FAIL'} ` +
      `(studioPkg=${verCheck.sources.studioPkg}, mcpEngine=${verCheck.sources.mcpEngine}, mcpTransport=${verCheck.sources.mcpTransport})`
  )
  if (!verCheck.ok) {
    for (const m of verCheck.mismatches) console.error(`      - ${m}`)
    process.exit(1)
  }

  const iconScript = join(DEFAULT_ROOT, 'scripts', 'make-studio-icon.mjs')
  try {
    execFileSync(process.execPath, [iconScript, '--check'], { cwd: DEFAULT_ROOT, stdio: 'pipe' })
    console.log('[2/3] Brand icons (scripts/make-studio-icon.mjs --check): PASS')
  } catch (err) {
    console.error('[2/3] Brand icons check FAILED')
    if (err?.stderr) console.error(String(err.stderr).trim())
    process.exit(1)
  }

  const releaseDate = new Date().toISOString()
  const artifacts = collectDistArtifacts(distDir)

  if (dryRun) {
    const sample = artifacts.length > 0
      ? artifacts
      : [{ filename: `DirectStudio-${verCheck.version}-win-x64-setup.exe`, ...computeBufferDigests(Buffer.from('dry-run')) }]
    const sums = buildSha256Sums(sample)
    const yml = buildLatestYml({ version: verCheck.version, releaseDate, files: sample })
    const xml = buildAppcastXml({ version: verCheck.version, releaseDate, items: sample })
    console.log(`[3/3] Metadata dry-run OK: SHA256SUMS=${sums.length}B, latest.yml=${yml.length}B, appcast.xml=${xml.length}B`)
    console.log(`DIRECTSTUDIO RELEASE DRY-RUN OK (v${verCheck.version})`)
    return
  }

  if (emitMetadata) {
    if (artifacts.length === 0) {
      console.error(`[3/3] No packaged artifacts found in ${distDir}`)
      process.exit(1)
    }
    writeFileSync(join(distDir, 'SHA256SUMS.txt'), buildSha256Sums(artifacts), 'utf-8')
    writeFileSync(join(distDir, 'latest.yml'), buildLatestYml({ version: verCheck.version, releaseDate, files: artifacts }), 'utf-8')
    writeFileSync(join(distDir, 'appcast.xml'), buildAppcastXml({ version: verCheck.version, releaseDate, items: artifacts }), 'utf-8')
    console.log(`[3/3] Emitted SHA256SUMS.txt (${artifacts.length} artifacts), latest.yml & appcast.xml in ${distDir}`)
  }
}

runMain()
