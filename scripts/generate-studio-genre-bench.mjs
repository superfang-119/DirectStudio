#!/usr/bin/env node
// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial
/**
 * DirectStudio + DirectCut 11-Genre Self-Media AI Benchmark Suite
 *
 * Generates a full 11-genre test asset library & edited showreel locally via
 * DirectStudio (Tela v0.5.21 + 38 MCP tools) and DirectCut (83 MCP tools):
 *   G01 MV (音乐录影带) | G02 Dance (舞蹈) | G03 Martial Arts (武术)
 *   G04 Digital Human (数字人) | G05 Commercial Ad (广告) | G06 Short Drama (短剧)
 *   G07 Stage Play (舞台剧) | G08 Promo Film (宣传片) | G09 Tutorial (教学视频)
 *   G10 3D Animation (动画片) | G11 Arthouse Film (文艺片)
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
const WORKSPACE = path.join(ROOT, 'outputs', 'studio_genre_bench')

const GENRE_SPECS = [
  {
    code: 'G01',
    genre: 'MV · 音乐录影带',
    assetName: 'MV_Rooftop_Singer',
    kind: 'character',
    useSkinLora: true,
    seed: 20261221,
    imagePrompt: 'Golden sunset urban rooftop medium close-up of a vibrant young East Asian female pop singer holding a chrome wireless microphone with warm backlit rim light, blurred acoustic guitarist behind her in depth, energetic live stage vibe, Kodak Portra 400., skntxtr',
    shotTitle: '01 MV · 天台主唱律动',
    videoPrompt: 'Golden sunset light bathes the rooftop as the young female singer sways energetically to the beat holding her wireless microphone, singing passionately with bright expressive eyes while the background guitarist strums softly out of focus, crisp upbeat acoustic pop guitar and live snare drum rhythm.'
  },
  {
    code: 'G02',
    genre: '舞蹈 · 现代舞独舞',
    assetName: 'Dance_Sunlit_Studio',
    kind: 'character',
    useSkinLora: true,
    seed: 20261222,
    imagePrompt: 'Full-body medium shot in a bright sunlit dance studio with tall floor-to-ceiling windows and pale maple floor, athletic young East Asian female dancer in a flowing ivory silk dress mid-turn, airy sunlight beams, crisp motion fabric, Kodak Portra 400., skntxtr',
    shotTitle: '02 舞蹈 · 阳光排练厅旋转',
    videoPrompt: 'Bright morning sunlight fills the maple dance studio as the young female dancer executes a graceful spinning pirouette and light buoyant leap, flowing ivory silk skirt catching the warm breeze, smooth tracking shot, crisp hardwood footstep taps and upbeat rhythmic percussion.'
  },
  {
    code: 'G03',
    genre: '武术 · 传统功夫演练',
    assetName: 'MartialArts_Courtyard',
    kind: 'character',
    useSkinLora: true,
    seed: 20261223,
    imagePrompt: 'Morning mist and golden dawn sunbeams in a historic bluestone martial arts courtyard, focused young East Asian martial artist in crisp light-grey linen kung fu uniform poised in a low grounded stance, natural muscle tension, Kodak Portra 400., skntxtr',
    shotTitle: '03 武术 · 古院晨练推掌',
    videoPrompt: 'Golden dawn sunlight cuts through morning courtyard mist as the young martial artist pivots sharply, snaps a crisp sweeping palm strike forward and drops cleanly into a grounded horse stance, loose linen sleeves snapping with momentum, sharp cloth whoosh and firm stone footwork.'
  },
  {
    code: 'G04',
    genre: '数字人 · 科技播客口播',
    assetName: 'DigitalHuman_TechHost',
    kind: 'character',
    useSkinLora: true,
    seed: 20261224,
    imagePrompt: 'Clean bright contemporary podcast studio with soft neutral warm-white daylight backdrop and acoustic wood slats, articulate young East Asian host wearing minimalist navy knit sweater looking warmly at camera, clear eyes, natural velvet-matte skin, 85mm lens., skntxtr',
    shotTitle: '04 数字人 · 演播室口播讲解',
    videoPrompt: 'Medium close-up in the bright clean podcast studio as the smiling host looks directly into the lens, speaks smoothly with natural lip articulation and calm assured chest-level hand gestures, steady locked-off camera, crisp close-mic studio voice and quiet room tone.'
  },
  {
    code: 'G05',
    genre: '广告 · 商业饮品TVC',
    assetName: 'Commercial_Citrus_Sparkling',
    kind: 'prop',
    useSkinLora: false,
    seed: 20261225,
    imagePrompt: 'High-end commercial daylight tabletop photography on white Carrara marble, crystal-clear chilled glass bottle of sparkling citrus soda surrounded by fresh sliced blood oranges and glistening ice water droplets, bright clean specular highlights, Kodak Portra 400',
    shotTitle: '05 广告 · 冰镇气泡特写',
    videoPrompt: 'Macro sunlit commercial shot on white marble as the chilled sparkling citrus bottle rotates slowly, fine effervescent bubbles race upward inside the amber liquid while fresh water droplets cascade down the cold glass beside orange slices, crisp fizzy soda effervescence and clinking ice.'
  },
  {
    code: 'G06',
    genre: '短剧 · 情绪微表情反转',
    assetName: 'ShortDrama_Cafe_Turn',
    kind: 'character',
    useSkinLora: true,
    seed: 20261226,
    imagePrompt: 'Afternoon sunlit glass window booth of a cozy modern cafe, expressive young East Asian woman in soft sage cardigan photographed in intimate medium close-up, soft natural window key light, delicate eye catchlights, Kodak Portra 400., skntxtr',
    shotTitle: '06 短剧 · 窗边眼神释然',
    videoPrompt: 'Intimate medium close-up in warm afternoon cafe light as the young woman pauses with a subtle startled blink, her eyes soften with recognition and her lips curve into a warm relieved smile looking off-camera, gentle handheld breathing motion, soft cafe chatter and cup clink.'
  },
  {
    code: 'G07',
    genre: '舞台剧 · 聚光灯独白',
    assetName: 'StagePlay_Theater_Monologue',
    kind: 'character',
    useSkinLora: true,
    seed: 20261227,
    imagePrompt: 'Classic hardwood theater stage illuminated by a single clean 5000K warm-white followspot on an expressive actor wearing tailored dusty-ochre linen stage coat against muted Morandi slate-blue velvet curtains, theatrical depth, Kodak Portra 400., skntxtr',
    shotTitle: '07 舞台剧 · 追光台词调度',
    videoPrompt: 'Under a clean warm-white 5000K followspot against muted slate-blue theater curtains, the actor steps forward confidently across the hardwood stage, extends one arm in an impassioned dramatic gesture and delivers a resonant monologue, rich wooden stage footsteps and airy auditorium acoustics.'
  },
  {
    code: 'G08',
    genre: '宣传片 · 城市航拍巡航',
    assetName: 'Promo_Coastal_Bridge',
    kind: 'scene',
    useSkinLora: false,
    seed: 20261228,
    imagePrompt: 'Breathtaking wide aerial morning shot of a sleek modern cable-stayed coastal bridge spanning sparkling turquoise bay waters toward a glass waterfront skyline bathed in clear golden sunrise light, expansive airy clouds, ultra-crisp photography',
    shotTitle: '08 宣传片 · 金晨跨海大桥航拍',
    videoPrompt: 'Expansive aerial drone shot glides smoothly forward above sparkling golden-morning bay waters beside the sweeping modern cable-stayed bridge toward the sunlit glass waterfront skyline, gentle sea ripples shimmering below, open coastal ocean breeze and soaring ambient swell.'
  },
  {
    code: 'G09',
    genre: '教学视频 · 俯拍装机实操',
    assetName: 'Tutorial_Desk_Assembly',
    kind: 'prop',
    useSkinLora: false,
    seed: 20261229,
    imagePrompt: 'Clean bright top-down overhead studio view of a minimalist matte-white workbench with brushed aluminum custom mechanical keyboard frame, crystal-clear mechanical switches arranged neatly beside precision screwdriver, even softbox lighting',
    shotTitle: '09 教学 · 轴体精准安装俯拍',
    videoPrompt: 'Crisp top-down overhead tutorial shot over the clean white workbench as steady fingers pick up a transparent mechanical switch and press it squarely down into the brushed aluminum keyboard socket until seated flush, crisp mechanical tactile snap sound.'
  },
  {
    code: 'G10',
    genre: '动画片 · 3D 风格化角色',
    assetName: 'Animation_Pilot_Cat_3D',
    kind: 'character',
    useSkinLora: false,
    seed: 20261230,
    imagePrompt: 'High-craft stylized 3D animated feature film still with warm global illumination and rich fur shading, cheerful chubby orange tabby cat wearing tiny brown leather aviator goggles and scarf standing on a bright sunlit green hillside meadow',
    shotTitle: '10 动画片 · 飞行猫追纸飞机',
    videoPrompt: 'Vibrant stylized 3D animated shot on a sunlit green hillside meadow as the joyful orange tabby cat in tiny leather aviator goggles bounds playfully forward chasing a white paper airplane soaring across the bright blue sky, playful grass rustle and cheerful flutter.'
  },
  {
    code: 'G11',
    genre: '文艺片 · 35mm 胶片凝视',
    assetName: 'Arthouse_Coastal_Train',
    kind: 'character',
    useSkinLora: true,
    seed: 20261231,
    imagePrompt: 'Poetic 35mm Kodak Portra 400 film frame inside a nostalgic sunlit coastal tram, side profile of a young East Asian woman in a soft blue cotton shirt gazing peacefully out the open window toward shimmering golden sea horizon, airy natural grain., skntxtr',
    shotTitle: '11 文艺片 · 海岸电车窗景',
    videoPrompt: 'Poetic 35mm film shot inside the gently swaying coastal tram as warm afternoon sunlight flickers across the quiet young woman looking peacefully out the open window at the sparkling golden sea, sea breeze lifting loose hair strands, rhythmic coastal rail clack and gentle ocean wind.'
  }
]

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
      reject(new Error(`${label} exited code=${code}.\nLogs:\n${logs}`))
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
    assert.ok(j.result, `[${label}] Missing result for ${name}`)
    const dt = ((performance.now() - t0) / 1000).toFixed(2)
    const content = Array.isArray(j.result.content) ? j.result.content : []
    const txt = content.find((c) => c.type === 'text')?.text || '{}'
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

  await rpc('initialize', { protocolVersion: '2025-03-26', clientInfo: { name: 'genre-bench', version: '1.0' } })
  return { rpc, callTool }
}

async function main() {
  assert.ok(fs.existsSync(STUDIO_CLI), `Missing ${STUDIO_CLI}`)
  assert.ok(fs.existsSync(DIRECTCUT_CLI), `Missing ${DIRECTCUT_CLI}`)

  fs.rmSync(WORKSPACE, { recursive: true, force: true })
  fs.mkdirSync(WORKSPACE, { recursive: true })

  const studioProc = spawn(STUDIO_CLI, ['--serve', '--port', '0', '--workspace', WORKSPACE], {
    stdio: ['ignore', 'pipe', 'pipe']
  })

  const manifestPath = path.join(WORKSPACE, 'genre_bench_manifest.json')
  const projectFile = path.join(WORKSPACE, 'genre_11_suite.dstudio')
  const manifest = {
    project: 'DirectStudio 11-Genre Benchmark Suite',
    workspace: WORKSPACE,
    genres: [],
    directcut: {},
    generatedAt: new Date().toISOString()
  }

  try {
    const mStudio = await waitForReady(studioProc, /READY\s+url=(\S+)\s+port=(\d+)/, 'DirectStudio')
    const studio = await createRpcClient(mStudio[1], 'Studio')

    await studio.callTool('new_studio_project', {
      name: 'DirectStudio 11-Genre Benchmark Suite',
      width: 1920,
      height: 1088,
      fps: 24,
      workspaceDir: WORKSPACE,
      projectPath: projectFile
    })

    const hw = await studio.callTool('get_hardware_and_tela_status')
    manifest.hardware = { gpu: hw.payload.gpu, plan: hw.payload.executionPlan }
    console.log(`[GenreBench] GPU=${hw.payload.gpu.name} (${hw.payload.gpu.totalVramMiB} MiB)`)

    const compareCodes = new Set(['G02', 'G03', 'G04', 'G10'])

    for (let i = 0; i < GENRE_SPECS.length; i++) {
      const sp = GENRE_SPECS[i]
      console.log(`\n=== [${sp.code}] ${sp.genre} ===`)

      const imgRes = await studio.callTool('generate_asset_image', {
        kind: sp.kind,
        name: sp.assetName,
        prompt: sp.imagePrompt,
        width: 1344,
        height: 768,
        steps: 8,
        seed: sp.seed,
        useSkinLora: sp.useSkinLora
      })

      const addRes = await studio.callTool('add_shot', {
        title: sp.shotTitle,
        mode: 'i2va',
        preferredTier: 'balanced_latent_up',
        prompt: sp.videoPrompt,
        width: 960,
        height: 544,
        frames: 56,
        fps: 24,
        seed: sp.seed,
        spark: true,
        generateAudio: true,
        firstFrameAssetId: imgRes.payload.assetId
      })
      const shotId = addRes.payload.shotId

      const draft = await studio.callTool('render_shot_draft', { shotId, async: false })
      const refine = await studio.callTool('refine_shot', { shotId, tier: 'balanced_latent_up', async: false })
      const qa = await studio.callTool('verify_media_qa', { shotId, maxAvDriftMs: 30.0 })
      assert.equal(qa.payload.pass, true, `${sp.code} QA failed: ${JSON.stringify(qa.payload)}`)

      let comparePath = ''
      if (compareCodes.has(sp.code)) {
        const cmp = await studio.callTool('compare_takes', {
          shotId,
          leftTakeId: draft.payload.activeTakeId,
          rightTakeId: refine.payload.activeTakeId,
          outPath: path.join(WORKSPACE, `qa_${sp.code.toLowerCase()}_draft_vs_refine.png`)
        })
        comparePath = cmp.payload.outputPath
      }

      manifest.genres.push({
        code: sp.code,
        genre: sp.genre,
        shotId,
        assetId: imgRes.payload.assetId,
        assetImage: imgRes.payload.outputPath,
        assetWallSec: imgRes.payload.wallSec,
        draft: draft.payload.take,
        refine: refine.payload.take,
        qa: qa.payload,
        comparePath
      })

      fs.writeFileSync(manifestPath, JSON.stringify(manifest, null, 2), 'utf8')
      if ((i + 1) % 3 === 0 || i === GENRE_SPECS.length - 1) {
        await studio.callTool('save_studio_project', { path: projectFile })
      }
    }

    // Select G03 Martial Arts or G10 Cat in UI snapshot before final project save
    await studio.callTool('set_studio_ui', {
      viewMode: 'storyboard',
      selectedShotId: manifest.genres[2].shotId,
      selectedAssetId: manifest.genres[2].assetId
    })
    await studio.callTool('save_studio_project', { path: projectFile })
    manifest.projectFile = projectFile

    // Export to DirectCut & create 11-Genre Showreel
    const rawRoom = path.join(WORKSPACE, 'genre_11_raw.room')
    const dcExp = await studio.callTool('export_to_directcut', { roomPath: rawRoom, verifyRoundtrip: true })
    assert.equal(dcExp.payload.verifiedRoundtrip, true)

    console.log('\n[GenreBench] Editing 11-Genre Showreel via DirectCut headless MCP...')
    const dcProc = spawn(DIRECTCUT_CLI, ['--mcp-serve', '--port', '0'], {
      cwd: path.dirname(DIRECTCUT_CLI),
      stdio: ['pipe', 'pipe', 'pipe']
    })

    try {
      const mDc = await waitForReady(dcProc, /Headless MCP server listening at (http:\/\/127\.0\.0\.1:(\d+)\/mcp)/i, 'DirectCut')
      const dc = await createRpcClient(mDc[1], 'DirectCut')

      await dc.callTool('open_project', { path: rawRoom })
      const projRes = await dc.callTool('get_project', {})
      const vClips = (projRes.payload.clips || [])
        .filter((c) => c.kind === 'video')
        .sort((a, b) => a.start - b.start)
      assert.equal(vClips.length, 11, `Expected 11 video clips, got ${vClips.length}`)

      for (let i = 1; i < vClips.length; i++) {
        await dc.callTool('set_transition', { clip_id: vClips[i].id, kind: 'dissolve', duration: 0.25 })
      }

      const animList = await dc.callTool('set_title_style', { action: 'list_animations' })
      const presets = Array.isArray(animList.payload.animations) ? animList.payload.animations : []
      const titleAnim = presets.find((a) => a.id === 'fade_up' || a.name === 'fade_up') ? 'fade_up' : (presets[0]?.id || undefined)

      for (let i = 0; i < vClips.length; i++) {
        const c = vClips[i]
        const sp = GENRE_SPECS[i]
        const dur = Math.min(1.65, Math.max(0.8, (c.duration || 2.33) - 0.5))
        await dc.callTool('add_title', {
          text: `${sp.code} ${sp.genre}`,
          start: Number((c.start + 0.12).toFixed(3)),
          duration: Number(dur.toFixed(3)),
          ...(titleAnim ? { animation: titleAnim } : {})
        })
      }

      const hc = await dc.callTool('project_health_check', { check_loudness: true })
      const editedRoom = path.join(WORKSPACE, 'genre_11_showreel.room')
      const editedDcut = path.join(WORKSPACE, 'genre_11_showreel.dcut')
      await dc.callTool('save_project', { path: editedRoom })
      await dc.callTool('save_project', { path: editedDcut })

      const finalMp4 = path.join(WORKSPACE, 'genre_11_showreel_1080p.mp4')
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
        count: 12,
        cols: 4,
        tile_width: 420
      })
      const imgPart = csDc.content.find((c) => c.type === 'image' && c.data)
      const sheetJpg = path.join(WORKSPACE, 'genre_11_showreel_sheet.jpg')
      if (imgPart) {
        fs.writeFileSync(sheetJpg, Buffer.from(imgPart.data, 'base64'))
      }

      const finalPngSheet = await studio.callTool('get_shot_contact_sheet', {
        path: finalMp4,
        cols: 4,
        rows: 3,
        outPath: path.join(WORKSPACE, 'genre_11_final_sheet.png')
      })

      manifest.directcut = {
        rawRoom,
        editedRoom,
        editedDcut,
        healthCheck: hc.payload,
        exportResult: expOut.payload,
        exportQa: expQa.payload,
        showreelSheetJpg: sheetJpg,
        finalSheetPng: finalPngSheet.payload.outputPath
      }
    } finally {
      dcProc.kill()
    }

    fs.writeFileSync(manifestPath, JSON.stringify(manifest, null, 2), 'utf8')
    console.log(`\n[GenreBench] ALL 11 GENRES COMPLETE -> ${manifestPath}`)
  } finally {
    studioProc.kill()
  }
}

main().catch((err) => {
  console.error('\n[GenreBench FAILED]', err)
  process.exit(1)
})
