#!/usr/bin/env node
// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial
/**
 * DirectStudio + DirectCut Full-Chain AI Showcase Generator
 *
 * Uses local DirectStudio (Tela v0.5.21 + 38 MCP tools) & DirectCut (83 MCP tools)
 * to produce a complete sunlit-themed AI video test suite ("Sunlit Roastery"):
 *   - 3 Card Reference Assets (Character / Prop / Scene) via Ideogram 4.6 dev
 *   - 2K RelayVSR x2 Scene Upscale + Character RefMod (<400KB .safetensors)
 *   - 4 Storyboard Shots (Draft 544p -> Refine LatentUp 1088p, 56f @ 24fps, native audio)
 *   - Per-shot FFmpeg QA + 3x2 contact sheets + Draft vs Refine comparison
 *   - Export to DirectCut (.room + .dcut), dissolve transitions, animated title, -14 LUFS 1080p export & QA
 */

import assert from 'node:assert/strict'
import { spawn } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const ROOT = path.resolve(__dirname, '..')
const STUDIO_CLI = path.join(ROOT, 'native', 'build-studio', 'studio_cli', 'Release', 'directstudio-cli.exe')
const DIRECTCUT_CLI = path.join(ROOT, 'native', 'build', 'cli', 'Release', 'directcut-cli.exe')
const WORKSPACE = path.join(ROOT, 'outputs', 'studio_ai_showcase')

function waitForReady(proc, regex, label, timeoutMs = 25000) {
  return new Promise((resolve, reject) => {
    let logs = ''
    const timer = setTimeout(() => reject(new Error(`${label} startup timeout.\nLogs:\n${logs}`)), timeoutMs)
    const onData = (chunk) => {
      logs += chunk.toString('utf8')
      const m = logs.match(regex)
      if (m) {
        clearTimeout(timer)
        resolve(m)
      }
    }
    proc.stdout.on('data', onData)
    proc.stderr.on('data', onData)
    proc.once('exit', (code) => {
      clearTimeout(timer)
      reject(new Error(`${label} exited prematurely code=${code}.\nLogs:\n${logs}`))
    })
  })
}

async function createRpcClient(url, label) {
  let nextId = 1
  const rpc = async (method, params = {}) => {
    const id = nextId++
    const res = await fetch(url, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ jsonrpc: '2.0', id, method, params })
    })
    assert.equal(res.status, 200, `[${label}] ${method} HTTP ${res.status}`)
    return res.json()
  }

  const callTool = async (name, args = {}) => {
    const t0 = performance.now()
    const j = await rpc('tools/call', { name, arguments: args })
    assert.ok(j.result, `[${label}] Missing result for ${name}: ${JSON.stringify(j)}`)
    const dt = ((performance.now() - t0) / 1000).toFixed(2)
    const content = Array.isArray(j.result.content) ? j.result.content : []
    const textPart = content.find((c) => c.type === 'text')
    const txt = textPart?.text || '{}'
    if (j.result.isError) {
      throw new Error(`[${label}] ${name} failed in ${dt}s: ${txt}`)
    }
    let payload = {}
    try {
      payload = JSON.parse(txt)
    } catch {
      payload = { text: txt }
    }
    console.log(`  [${label}] ${name.padEnd(26)} OK (${dt}s)`)
    return { payload, content }
  }

  await rpc('initialize', { protocolVersion: '2025-03-26', clientInfo: { name: 'showcase', version: '1.0' } })
  return { rpc, callTool }
}

async function main() {
  assert.ok(fs.existsSync(STUDIO_CLI), `Missing ${STUDIO_CLI}`)
  assert.ok(fs.existsSync(DIRECTCUT_CLI), `Missing ${DIRECTCUT_CLI}`)

  fs.rmSync(WORKSPACE, { recursive: true, force: true })
  fs.mkdirSync(WORKSPACE, { recursive: true })

  console.log(`[Showcase] Workspace: ${WORKSPACE}`)
  const studioProc = spawn(STUDIO_CLI, ['--serve', '--port', '0', '--workspace', WORKSPACE], {
    stdio: ['ignore', 'pipe', 'pipe']
  })

  const manifest = {
    project: 'Sunlit Roastery Showcase',
    workspace: WORKSPACE,
    assets: {},
    shots: [],
    directcut: {},
    generatedAt: new Date().toISOString()
  }

  try {
    const mStudio = await waitForReady(studioProc, /READY\s+url=(\S+)\s+port=(\d+)/, 'DirectStudio')
    const studioUrl = mStudio[1]
    console.log(`[Showcase] DirectStudio MCP at ${studioUrl}`)
    const studio = await createRpcClient(studioUrl, 'Studio')

    const projectFile = path.join(WORKSPACE, 'sunlit_roastery.dstudio')
    await studio.callTool('new_studio_project', {
      name: 'Sunlit Roastery Showcase',
      width: 1920,
      height: 1088,
      fps: 24,
      workspaceDir: WORKSPACE,
      projectPath: projectFile
    })

    const hw = await studio.callTool('get_hardware_and_tela_status')
    console.log(`[Showcase] GPU: ${hw.payload.gpu.name} (${hw.payload.gpu.totalVramMiB} MiB), mode=${hw.payload.executionPlan.mode}`)
    manifest.hardware = { gpu: hw.payload.gpu, plan: hw.payload.executionPlan }

    // 1. Generate 3-Card Assets (Sunlit Kodak Portra 400 style)
    const charRes = await studio.callTool('generate_asset_image', {
      kind: 'character',
      name: 'Barista_SuQing',
      prompt: 'Medium close-up bright morning daylight portrait of a cheerful 26-year-old East Asian female barista smiling warmly in a crisp white linen apron over a cream knit top inside a sunlit wooden specialty coffee bar, golden window light, 85mm lens, Kodak Portra 400, natural skin texture., skntxtr',
      width: 1344,
      height: 768,
      steps: 8,
      seed: 20261216,
      useSkinLora: true
    })
    manifest.assets.character = charRes.payload

    const propRes = await studio.callTool('generate_asset_image', {
      kind: 'prop',
      name: 'Copper_PourOver_Kettle',
      prompt: 'Clean sunlit studio tabletop still life of a brushed copper gooseneck pour-over coffee kettle, clear glass server, and handmade white ceramic dripper on pale oak wood, soft morning window light, bright clean shadows, Kodak Portra 400',
      width: 1024,
      height: 1024,
      steps: 8,
      seed: 20261217,
      useSkinLora: false
    })
    manifest.assets.prop = propRes.payload

    const sceneRes = await studio.callTool('generate_asset_image', {
      kind: 'scene',
      name: 'Sunlit_Cafe_Courtyard',
      prompt: 'Empty sunlit specialty coffee shop corner with floor-to-ceiling windows, sheer white curtains gently lit by golden morning sunbeams, warm oak counter, indoor green plants, airy bright natural photography, Kodak Portra 400',
      width: 1344,
      height: 768,
      steps: 8,
      seed: 20261218,
      useSkinLora: false
    })
    manifest.assets.scene = sceneRes.payload

    // 2K Upscale of Scene Card + Import
    const upScene = await studio.callTool('upscale_media', {
      inputPath: sceneRes.payload.outputPath,
      engine: 'relayvsr_x2'
    })
    const impScene2k = await studio.callTool('import_asset', {
      path: upScene.payload.outputPath,
      kind: 'scene',
      name: 'Cafe_Courtyard_2K',
      tags: ['2k', 'sunlit', 'relayvsr']
    })
    manifest.assets.scene2k = impScene2k.payload

    // RefMod Bake for Barista Character
    const refmod = await studio.callTool('bake_refmod', {
      refAssetId: charRes.payload.assetId,
      name: 'rm_suqing',
      description: 'Cheerful East Asian female barista in crisp white linen apron',
      conceptType: 'character'
    })
    manifest.assets.refmod = refmod.payload

    // 2. Define 4 Sunlit Shots (56f = 2.33s @ 24fps)
    const shotSpecs = [
      {
        title: '晨光落地窗推轨',
        mode: 'i2va',
        firstFrameAssetId: sceneRes.payload.assetId,
        seed: 20261216,
        prompt: 'Golden morning sunlight pours through the tall cafe windows as sheer white curtains sway gently in a soft breeze, floating dust motes catch the warm beam, smooth slow dolly forward, crisp peaceful morning room ambience and distant birdsong.'
      },
      {
        title: '铜壶手冲咖啡特写',
        mode: 'i2va',
        firstFrameAssetId: propRes.payload.assetId,
        seed: 20261217,
        prompt: 'A steady hand lifts the brushed copper gooseneck kettle and pours a slender clear stream of hot water in slow spirals over fresh coffee grounds in the white ceramic dripper, delicate wisps of steam rise into the golden morning light, crisp pouring water trickle and gentle ceramic resonance.'
      },
      {
        title: '咖啡师抬头微笑',
        mode: 'i2va',
        firstFrameAssetId: charRes.payload.assetId,
        seed: 20261218,
        prompt: 'Warm morning sunlight illuminates the smiling female barista as she looks up brightly toward the sunlit window, brushes a loose strand of hair behind her ear, and lifts a steaming white ceramic coffee cup with relaxed joy, crisp quiet wooden cafe ambience and soft porcelain clink.'
      },
      {
        title: '橡木桌斑驳树影',
        mode: 't2va',
        firstFrameAssetId: '',
        seed: 20261219,
        prompt: 'Overhead sunlit shot of a freshly brewed amber pour-over coffee in a clear glass cup beside an open linen sketchbook on a pale oak table, dappled green leaf shadows sway gently across the sunlit wood, bright airy Kodak Portra 400 daylight, soft breeze rustling leaves outside.'
      }
    ]

    for (let i = 0; i < shotSpecs.length; i++) {
      const sp = shotSpecs[i]
      const addRes = await studio.callTool('add_shot', {
        title: sp.title,
        mode: sp.mode,
        preferredTier: 'balanced_latent_up',
        prompt: sp.prompt,
        width: 960,
        height: 544,
        frames: 56,
        fps: 24,
        seed: sp.seed,
        spark: true,
        generateAudio: true,
        ...(sp.firstFrameAssetId ? { firstFrameAssetId: sp.firstFrameAssetId } : {})
      })
      const shotId = addRes.payload.shotId
      const code = addRes.payload.code || `S0${i + 1}`
      console.log(`\n[Showcase] Rendering ${code} (${sp.title}): Draft 544p -> Refine LatentUp 1088p`)

      const draft = await studio.callTool('render_shot_draft', { shotId, async: false })
      const refine = await studio.callTool('refine_shot', { shotId, tier: 'balanced_latent_up', async: false })
      const qa = await studio.callTool('verify_media_qa', { shotId, maxAvDriftMs: 30.0 })
      assert.equal(qa.payload.pass, true, `${code} failed QA: ${JSON.stringify(qa.payload)}`)

      let contactSheetPath = ''
      let comparePath = ''
      if (i === 1 || i === 2) {
        const cs = await studio.callTool('get_shot_contact_sheet', {
          shotId,
          cols: 3,
          rows: 2,
          outPath: path.join(WORKSPACE, `qa_${code.toLowerCase()}_contact_sheet.png`)
        })
        contactSheetPath = cs.payload.outputPath
      }
      if (i === 2) {
        const cmp = await studio.callTool('compare_takes', {
          shotId,
          leftTakeId: draft.payload.activeTakeId,
          rightTakeId: refine.payload.activeTakeId,
          outPath: path.join(WORKSPACE, 'qa_s03_draft_vs_refine.png')
        })
        comparePath = cmp.payload.outputPath
      }

      manifest.shots.push({
        shotId,
        code,
        title: sp.title,
        mode: sp.mode,
        draft: draft.payload.take,
        refine: refine.payload.take,
        qa: qa.payload,
        contactSheetPath,
        comparePath
      })
    }

    // Select S03 (Hero Barista) in UI state before saving so desktop preview opens cleanly on S03
    await studio.callTool('set_studio_ui', {
      viewMode: 'storyboard',
      selectedShotId: manifest.shots[2].shotId,
      selectedAssetId: charRes.payload.assetId,
      leftTakeId: manifest.shots[2].draft.id,
      rightTakeId: manifest.shots[2].refine.id
    })
    await studio.callTool('save_studio_project', { path: projectFile })
    manifest.projectFile = projectFile

    // 3. Export to DirectCut & Edit via Headless DirectCut 83-tool MCP
    const rawRoom = path.join(WORKSPACE, 'sunlit_roastery_raw.room')
    const dcExp = await studio.callTool('export_to_directcut', { roomPath: rawRoom, verifyRoundtrip: true })
    assert.equal(dcExp.payload.verifiedRoundtrip, true)
    manifest.directcut.rawRoom = rawRoom

    console.log('\n[Showcase] Launching DirectCut headless MCP for transitions, title & 1080p mastering...')
    const dcProc = spawn(DIRECTCUT_CLI, ['--mcp-serve', '--port', '0'], {
      cwd: path.dirname(DIRECTCUT_CLI),
      stdio: ['pipe', 'pipe', 'pipe']
    })

    try {
      const mDc = await waitForReady(dcProc, /Headless MCP server listening at (http:\/\/127\.0\.0\.1:(\d+)\/mcp)/i, 'DirectCut')
      const dcUrl = mDc[1]
      const dc = await createRpcClient(dcUrl, 'DirectCut')

      await dc.callTool('open_project', { path: rawRoom })
      const projRes = await dc.callTool('get_project', {})
      const vClips = (projRes.payload.clips || [])
        .filter((c) => c.kind === 'video')
        .sort((a, b) => a.start - b.start)
      assert.equal(vClips.length, 4, `Expected 4 video clips in DirectCut, got ${vClips.length}`)

      // Add smooth 0.35s dissolve transitions between S01->S02->S03->S04
      for (let i = 1; i < vClips.length; i++) {
        await dc.callTool('set_transition', { clip_id: vClips[i].id, kind: 'dissolve', duration: 0.35 })
      }

      // Inspect built-in text animation presets and add sunlit opening title
      const animList = await dc.callTool('set_title_style', { action: 'list_animations' })
      const presets = Array.isArray(animList.payload.animations) ? animList.payload.animations : []
      const titleAnim = presets.find((a) => a.id === 'fade_up' || a.name === 'fade_up') ? 'fade_up' : (presets[0]?.id || undefined)
      await dc.callTool('add_title', {
        text: 'SUNLIT ROASTERY · 晨光手冲',
        start: 0.15,
        duration: 2.1,
        ...(titleAnim ? { animation: titleAnim } : {})
      })

      const hc = await dc.callTool('project_health_check', { check_loudness: true })
      const editedRoom = path.join(WORKSPACE, 'sunlit_roastery_edited.room')
      const editedDcut = path.join(WORKSPACE, 'sunlit_roastery_edited.dcut')
      await dc.callTool('save_project', { path: editedRoom })
      await dc.callTool('save_project', { path: editedDcut })

      const finalMp4 = path.join(WORKSPACE, 'sunlit_roastery_final_1080p.mp4')
      const expOut = await dc.callTool('export', {
        format: 'video',
        output_path: finalMp4,
        height: 1088,
        loudness: -14.0,
        wait: true
      })

      const expQa = await dc.callTool('verify_export_qa', {
        path: finalMp4,
        expected_width: 1920,
        expected_height: 1088,
        expected_fps: 24,
        target_lufs: -14.0,
        include_cut_contact_sheet: true
      })

      const csDc = await dc.callTool('view_contact_sheet', {
        source: 'timeline',
        count: 6,
        cols: 3,
        tile_width: 480
      })
      const imgPart = csDc.content.find((c) => c.type === 'image' && c.data)
      const dcSheetJpg = path.join(WORKSPACE, 'final_cut_timeline_sheet.jpg')
      if (imgPart) {
        fs.writeFileSync(dcSheetJpg, Buffer.from(imgPart.data, 'base64'))
      }

      // Also generate PNG contact sheet directly on exported MP4 via Studio FFmpeg tool
      const finalPngSheet = await studio.callTool('get_shot_contact_sheet', {
        path: finalMp4,
        cols: 3,
        rows: 2,
        outPath: path.join(WORKSPACE, 'final_cut_contact_sheet.png')
      })

      manifest.directcut = {
        ...manifest.directcut,
        editedRoom,
        editedDcut,
        healthCheck: hc.payload,
        exportResult: expOut.payload,
        exportQa: expQa.payload,
        timelineContactSheetJpg: dcSheetJpg,
        finalContactSheetPng: finalPngSheet.payload.outputPath
      }
    } finally {
      dcProc.kill()
    }

    const manifestPath = path.join(WORKSPACE, 'showcase_manifest.json')
    fs.writeFileSync(manifestPath, JSON.stringify(manifest, null, 2), 'utf8')
    console.log(`\n[Showcase] DONE! Manifest written to ${manifestPath}`)
  } finally {
    studioProc.kill()
  }
}

main().catch((err) => {
  console.error('\n[Showcase FAILED]', err)
  process.exit(1)
})
