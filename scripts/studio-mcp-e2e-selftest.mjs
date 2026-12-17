#!/usr/bin/env node
// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial
/**
 * DirectStudio Phase 2 E2E Selftest
 * Verifies:
 *  - Streamable HTTP MCP server (:47921 / --port 0) + DNS Rebinding 403 guard
 *  - 100% tool coverage assertion (called=44/44 missing=none)
 *  - Real Tela v0.5.21 calls: Ideogram still gen, tela serve worker, RefMod,
 *    H3 Draft 544p -> Refine LatentUpscaler 1088p, RelayVSR x2 2D upscale
 *  - Real FFmpeg/FFprobe QA: inspect frame, 3x2 contact sheet, hstack take compare,
 *    48kHz zero-drift concat rough cut, -xerror decode verification
 *  - Lossless DirectCut .room export & roundtrip verification
 *  - Stdio (--mcp) handshake & tools/list parity check
 */
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '..');
const CLI_EXE = path.join(ROOT, 'native', 'build-studio', 'studio_cli', 'Release', 'directstudio-cli.exe');
const WORKSPACE = path.join(ROOT, 'outputs', 'studio_mcp_e2e');

function rawHttpRequest({ port, method, reqPath, headers = {}, body = '' }) {
  return new Promise((resolve, reject) => {
    const req = http.request(
      { host: '127.0.0.1', port, method, path: reqPath, headers },
      (res) => {
        const chunks = [];
        res.on('data', (c) => chunks.push(c));
        res.on('end', () => resolve({ status: res.statusCode || 0, body: Buffer.concat(chunks).toString('utf8') }));
      }
    );
    req.on('error', reject);
    if (body) req.write(body);
    req.end();
  });
}

async function waitForServeReady(proc) {
  return new Promise((resolve, reject) => {
    let buf = '';
    const timer = setTimeout(() => reject(new Error(`directstudio-cli --serve startup timeout; buf=${buf}`)), 20000);
    proc.stdout.on('data', (chunk) => {
      buf += chunk.toString('utf8');
      const m = buf.match(/READY\s+url=(\S+)\s+port=(\d+)/);
      if (m) {
        clearTimeout(timer);
        resolve({ url: m[1], port: Number(m[2]) });
      }
    });
    proc.stderr.on('data', (chunk) => {
      buf += chunk.toString('utf8');
    });
    proc.once('exit', (code) => {
      clearTimeout(timer);
      reject(new Error(`directstudio-cli exited early code=${code}; out=${buf}`));
    });
  });
}

async function stdioSmokeTest() {
  return new Promise((resolve, reject) => {
    const p = spawn(CLI_EXE, ['--mcp', '--workspace', WORKSPACE], { stdio: ['pipe', 'pipe', 'pipe'] });
    let out = '';
    const timer = setTimeout(() => {
      p.kill();
      reject(new Error('Stdio MCP smoke test timed out'));
    }, 15000);

    const completeLines = [];
    p.stdout.on('data', (d) => {
      out += d.toString('utf8');
      while (true) {
        const nl = out.indexOf('\n');
        if (nl < 0) break;
        const line = out.slice(0, nl).trim();
        out = out.slice(nl + 1);
        if (line) completeLines.push(line);
      }
      if (completeLines.length >= 2) {
        clearTimeout(timer);
        p.stdin.end();
        p.kill();
        const r1 = JSON.parse(completeLines[0]);
        const r2 = JSON.parse(completeLines[1]);
        assert.equal(r1.result.serverInfo.name, 'directstudio');
        assert.equal(r2.result.tools.length, 44);
        resolve();
      }
    });
    p.on('error', reject);

    p.stdin.write(JSON.stringify({ jsonrpc: '2.0', id: 1, method: 'initialize' }) + '\n');
    p.stdin.write(JSON.stringify({ jsonrpc: '2.0', id: 2, method: 'tools/list' }) + '\n');
  });
}

async function main() {
  assert.ok(fs.existsSync(CLI_EXE), `Missing CLI binary: ${CLI_EXE}`);
  fs.rmSync(WORKSPACE, { recursive: true, force: true });
  fs.mkdirSync(WORKSPACE, { recursive: true });

  console.log(`[E2E] Launching ${CLI_EXE} --serve --port 0 --workspace ${WORKSPACE}`);
  const srvProc = spawn(CLI_EXE, ['--serve', '--port', '0', '--workspace', WORKSPACE], {
    stdio: ['ignore', 'pipe', 'pipe'],
  });

  const calledTools = new Set();
  let nextId = 1;

  try {
    const { url, port } = await waitForServeReady(srvProc);
    console.log(`[E2E] Server ready at ${url}`);

    const rpc = async (method, params = {}) => {
      const id = nextId++;
      const res = await fetch(url, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ jsonrpc: '2.0', id, method, params }),
      });
      assert.equal(res.status, 200, `RPC ${method} HTTP status ${res.status}`);
      return res.json();
    };

    const callTool = async (name, args = {}, allowError = false) => {
      calledTools.add(name);
      const t0 = performance.now();
      const j = await rpc('tools/call', { name, arguments: args });
      assert.ok(j.result, `Missing result for tool ${name}: ${JSON.stringify(j)}`);
      const isErr = Boolean(j.result.isError);
      const txt = j.result.content?.[0]?.text || '{}';
      const payload = JSON.parse(txt);
      const dt = ((performance.now() - t0) / 1000).toFixed(2);
      if (!allowError && isErr) {
        throw new Error(`Tool ${name} failed in ${dt}s: ${txt}`);
      }
      console.log(`  [${isErr ? 'ERR-OK' : 'OK'}] ${name.padEnd(28)} (${dt}s)`);
      return { isError: isErr, payload, content: j.result.content || [] };
    };

    // 1. /health + DNS Rebinding 403 Guard + initialize + tools/list
    const hOk = await rawHttpRequest({ port, method: 'GET', reqPath: '/health', headers: { Host: `127.0.0.1:${port}` } });
    assert.equal(hOk.status, 200);
    const hEvil = await rawHttpRequest({ port, method: 'GET', reqPath: '/health', headers: { Host: 'evil.attacker.com' } });
    assert.equal(hEvil.status, 403, 'DNS rebinding Host guard must return 403');
    const oEvil = await rawHttpRequest({
      port, method: 'POST', reqPath: '/mcp',
      headers: { Host: `127.0.0.1:${port}`, Origin: 'https://evil.attacker.com', 'Content-Type': 'application/json' },
      body: '{}'
    });
    assert.equal(oEvil.status, 403, 'DNS rebinding Origin guard must return 403');

    const initRes = await rpc('initialize', { clientInfo: { name: 'e2e', version: '1.0' } });
    assert.equal(initRes.result.serverInfo.name, 'directstudio');
    const listRes = await rpc('tools/list');
    const expectedTools = listRes.result.tools.map((t) => t.name);
    assert.equal(expectedTools.length, 44, `Expected 44 MCP tools, got ${expectedTools.length}`);
    console.log(`[E2E] Handshake & DNS Rebinding guard OK (${expectedTools.length} tools advertised)`);

    // 2. Project & Hardware Status
    const projectFile = path.join(WORKSPACE, 'e2e_pilot.dstudio');
    await callTool('new_studio_project', {
      name: 'DirectStudio E2E Pilot',
      width: 1920,
      height: 1088,
      fps: 24,
      workspaceDir: WORKSPACE,
      projectPath: projectFile,
    });
    const st0 = await callTool('get_studio_state');
    assert.equal(st0.payload.project.name, 'DirectStudio E2E Pilot');

    const hw = await callTool('get_hardware_and_tela_status');
    assert.ok(hw.payload.gpu.ok && hw.payload.gpu.totalVramMiB > 0, 'Tela doctor GPU must be healthy');
    console.log(`[E2E] GPU: ${hw.payload.gpu.name} (${hw.payload.gpu.totalVramMiB} MiB) -> plan=${hw.payload.executionPlan.mode}`);

    // 3. Persistent Serve Worker lifecycle (start ideogram -> list -> stop to free VRAM)
    const srvStart = await callTool('manage_tela_workers', { action: 'start', workerId: 'ideo_e2e', preset: 'ideogram', port: 18791 });
    assert.equal(srvStart.payload.ready, true);
    const srvList = await callTool('manage_tela_workers', { action: 'list' });
    assert.equal(srvList.payload.workers.length, 1);
    await callTool('manage_tela_workers', { action: 'stop', workerId: 'ideo_e2e' });

    // 4. Real Ideogram 4.6 dev Image Gen + Asset CRUD + Frame Inspect + RefMod
    const genChar = await callTool('generate_asset_image', {
      kind: 'character',
      name: 'LinZhixia_Hero',
      prompt: 'Close-up bright daylight portrait of a 27-year-old East Asian woman smiling softly in an off-white linen shirt against a sunlit warm plaster wall, 85mm lens, clear eyes, natural skin texture., skntxtr',
      width: 1024,
      height: 1024,
      steps: 8,
      seed: 20261215,
      useSkinLora: true,
    });
    const charId = genChar.payload.assetId;
    assert.ok(fs.existsSync(genChar.payload.outputPath), 'Generated character PNG missing');

    // Upscale the 1024 still to 2048 via isolated RelayVSR x2
    const upImg = await callTool('upscale_media', {
      inputPath: genChar.payload.outputPath,
      engine: 'relayvsr_x2',
    });
    assert.equal(upImg.payload.width, 2048);
    assert.equal(upImg.payload.height, 2048);
    assert.equal(upImg.payload.deloadSafe, true);

    const impUp = await callTool('import_asset', {
      path: upImg.payload.outputPath,
      kind: 'scene',
      name: 'Hero_2K_Still',
      tags: ['2k', 'relayvsr'],
    });
    const impId = impUp.payload.assetId;

    await callTool('update_asset', { assetId: charId, patch: { tags: ['hero', 'sunlit'] } });
    const listAss = await callTool('list_assets');
    assert.ok(listAss.payload.count >= 2);
    const inspAsset = await callTool('inspect_asset_frame', { assetId: charId });
    assert.ok(fs.existsSync(inspAsset.payload.outputPath));

    // Real tela refmod baking
    const rmRes = await callTool('bake_refmod', {
      refAssetId: charId,
      name: 'e2e_linzhixia',
      description: 'Smiling East Asian woman in sunlit linen shirt',
      conceptType: 'character',
    });
    const refmodId = rmRes.payload.assetId;
    assert.ok(fs.existsSync(rmRes.payload.refmodPath) && rmRes.payload.fileBytes > 10000);

    // 5. Storyboard, H3 Lint Guard & Ref Bindings
    const s1 = await callTool('add_shot', {
      title: 'Morning Turn',
      mode: 'i2va',
      preferredTier: 'balanced_latent_up',
      prompt: 'Warm morning sunlight fills the room as the smiling woman slowly turns her head toward the window, soft breeze moving loose hair strands, crisp natural room ambience.',
      width: 960,
      height: 544,
      frames: 22,
      fps: 24,
      seed: 20261215,
      spark: true,
      generateAudio: true,
      firstFrameAssetId: charId,
    });
    const s1Id = s1.payload.shotId;

    const s2 = await callTool('add_shot', {
      title: 'Still Ending Card',
      mode: 'image',
      prompt: 'Clean minimalist sunlit window curtain shadow on warm plaster wall, Kodak Portra 400 daylight.',
      width: 1024,
      height: 1024,
      steps: 8,
      seed: 20261215,
    });
    const s2Id = s2.payload.shotId;

    // Give S2 an existing take from upImg for rough cut + take test
    await callTool('manage_takes', {
      shotId: s2Id,
      action: 'add',
      take: { tier: 'draft', outputPath: upImg.payload.outputPath, width: 2048, height: 2048, durationSec: 2.0, hasAudio: false },
    });

    await callTool('list_shots');
    await callTool('update_shot', { shotId: s1Id, patch: { notes: 'Main hero opening shot' } });
    await callTool('reorder_shots', { orderedShotIds: [s2Id, s1Id] });
    await callTool('reorder_shots', { orderedShotIds: [s1Id, s2Id] });
    await callTool('bind_shot_refs', {
      shotId: s1Id,
      firstFrameAssetId: charId,
      refs: [{ assetId: refmodId, role: 'ref', sizeMode: 'match', strength: 0.7 }],
    });

    const badLint = await callTool('lint_h3_prompt', {
      prompt: 'A quiet room with no music and no crying.',
      mode: 'i2va',
      frames: 49,
      width: 480,
      height: 272,
    });
    assert.equal(badLint.payload.ok, false);
    assert.equal(badLint.payload.alignedFrames, 56);
    assert.equal(badLint.payload.alignedHeight, 288);

    const badSet = await callTool('set_shot_prompt', { shotId: s1Id, prompt: 'Silent shot with no music', strictLint: true }, true);
    assert.equal(badSet.isError, true, 'strictLint must reject negative phrases');
    await callTool('set_shot_prompt', {
      shotId: s1Id,
      prompt: 'Warm morning sunlight fills the room as the smiling woman turns gracefully toward the sunlit window, soft breeze gently lifting loose hair strands, crisp quiet room ambience.',
      strictLint: true,
    });

    // 6. Real H3 Draft (544p turbo4) -> Refine (LatentUpscaler 1088p)
    const draftRes = await callTool('render_shot_draft', { shotId: s1Id, async: false });
    const draftTakeId = draftRes.payload.activeTakeId;
    assert.ok(fs.existsSync(draftRes.payload.outputPath));
    assert.equal(draftRes.payload.take.width, 960);
    assert.equal(draftRes.payload.take.height, 544);

    // Unbind refmod for clean FL2VA/I2VA latent-upscaler comparison if needed, or keep I2VA first-frame
    await callTool('bind_shot_refs', { shotId: s1Id, firstFrameAssetId: charId, refs: [] });
    const refRes = await callTool('refine_shot', { shotId: s1Id, tier: 'balanced_latent_up', async: true });
    const refJobId = refRes.payload.jobId;
    await callTool('get_job_queue', { jobId: refJobId });
    await callTool('wait_for_jobs');

    const takesAfter = await callTool('manage_takes', { shotId: s1Id, action: 'list' });
    assert.equal(takesAfter.payload.takes.length, 2);
    const refineTakeId = takesAfter.payload.activeTakeId;
    const refineTake = takesAfter.payload.takes.find((t) => t.id === refineTakeId);
    assert.equal(refineTake.width, 1920, 'LatentUpscaler refine must output 1920px width');
    assert.equal(refineTake.height, 1088, 'LatentUpscaler refine must output 1088px height');

    // Test batch_render_shots + cancel_job path on disposable shot
    const sTmp = await callTool('add_shot', {
      title: 'Disposable', mode: 'image', prompt: 'Sunny cup on oak table', width: 512, height: 512, steps: 6,
    });
    const sTmpId = sTmp.payload.shotId;
    const bRes = await callTool('batch_render_shots', { shotIds: [sTmpId], tier: 'draft', wait: false });
    await callTool('cancel_job', { jobId: bRes.payload.jobIds[0] });
    await callTool('wait_for_jobs');
    await callTool('delete_shots', { shotIds: [sTmpId] });

    // 7. Visual QA (contact sheet + take compare + verify_media_qa) & Rough Cut & DirectCut Interop
    const cs = await callTool('get_shot_contact_sheet', {
      shotId: s1Id,
      cols: 3,
      rows: 2,
      includeImage: true,
      maxImageWidth: 640,
      outPath: path.join(WORKSPACE, 'qa_s01_contact_sheet.png'),
    });
    assert.ok(fs.existsSync(cs.payload.outputPath) && cs.payload.width > 800);
    assert.equal(cs.payload.imageAttached, true);
    assert.equal(cs.content?.[1]?.type, 'image');
    assert.ok((cs.content?.[1]?.data || '').length > 100);

    const cmp = await callTool('compare_takes', {
      shotId: s1Id,
      leftTakeId: draftTakeId,
      rightTakeId: refineTakeId,
      outPath: path.join(WORKSPACE, 'qa_s01_draft_vs_refine.png'),
    });
    assert.ok(fs.existsSync(cmp.payload.outputPath) && cmp.payload.width >= 1500);

    const qa = await callTool('verify_media_qa', { shotId: s1Id, maxAvDriftMs: 30.0 });
    assert.equal(qa.payload.pass, true);
    assert.equal(qa.payload.decodeXerrorOk, true);

    const rough = await callTool('export_rough_cut', {
      outPath: path.join(WORKSPACE, 'e2e_rough_cut_1080p.mp4'),
      width: 1920,
      height: 1088,
    });
    assert.equal(rough.payload.ok, true);
    assert.equal(rough.payload.decodeXerrorOk, true);
    assert.equal(rough.payload.audioSr, 48000);
    assert.ok(rough.payload.avDriftMs <= 30.0, `Expected avDriftMs <= 30, got ${rough.payload.avDriftMs}`);

    const roomPath = path.join(WORKSPACE, 'e2e_to_directcut.room');
    const dcExp = await callTool('export_to_directcut', { roomPath, verifyRoundtrip: true });
    assert.equal(dcExp.payload.verifiedRoundtrip, true);
    assert.equal(dcExp.payload.exportedVideoClips, 2);

    await callTool('open_in_directcut', { roomPath, mcpUrl: 'http://127.0.0.1:47920/mcp' });

    // 8. Save/Open, Atomic Batch Rollback, History, UI, Cleanup
    await callTool('save_studio_project', { path: projectFile });
    await callTool('open_studio_project', { path: projectFile });

    const batchOk = await callTool('batch_studio_ops', {
      ops: [
        { tool: 'set_studio_ui', arguments: { viewMode: 'timeline', selectedShotId: s1Id, leftTakeId: draftTakeId, rightTakeId: refineTakeId } },
        { tool: 'update_shot', arguments: { shotId: s1Id, patch: { notes: 'Updated inside atomic batch' } } },
      ],
    });
    assert.equal(batchOk.payload.executed, 2);

    const batchFail = await callTool('batch_studio_ops', {
      ops: [
        { tool: 'add_shot', arguments: { title: 'ShouldNotExistAfterRollback' } },
        { tool: 'update_shot', arguments: { shotId: 'NON_EXISTENT_ID', patch: { title: 'boom' } } },
      ],
    }, true);
    assert.equal(batchFail.isError, true);
    const shotsNow = await callTool('list_shots');
    assert.equal(shotsNow.payload.count, 2, 'Atomic batch rollback must revert partial add_shot');

    await callTool('history', { action: 'status' });
    await callTool('set_studio_ui', { viewMode: 'storyboard', selectedAssetId: charId });
    await callTool('delete_asset', { assetId: impId });

    // 8.5 BYOA Short-Drama Workflow, Canvas DAG, Voiceover, Lip-Sync, Subtitles & Burned Rough Cut
    const dramaWf = await callTool('build_drama_workflow', {
      projectName: 'E2E BYOA Short Drama',
      aspectRatio: '9:16',
      resolution: '544p',
      resetProject: false,
      characters: [{ name: 'BYOA_Det', prompt: 'Clean sunlit portrait' }],
      shots: [{
        code: 'S03',
        title: 'BYOA Dialogue Cut',
        mode: 't2va',
        durationSec: 2.0,
        speaker: 'BYOA_Det',
        dialogue: '真相就在这扇门背后。',
        prompt: 'Bright daylight hallway leading to an open wooden door with soft breeze.',
        refNames: ['BYOA_Det'],
      }],
      autoGenerateSubtitles: true,
    });
    const byoaShotId = dramaWf.payload.createdShotIds[0];
    const cg1 = await callTool('get_canvas_graph', { autoSync: true });
    assert.ok(cg1.payload.nodes.length >= 4 && cg1.payload.edges.length >= 2);
    const cgMut = await callTool('mutate_canvas_graph', {
      expectedRevision: cg1.payload.revision,
      addNodes: [{ id: 'byoa_note', kind: 'script', label: 'Agent Note', x: 80, y: 420 }],
    });
    assert.equal(cgMut.payload.revision, cg1.payload.revision + 1);

    const voRes = await callTool('synthesize_voiceover', {
      text: '真相就在这扇门背后。',
      speaker: 'BYOA_Det',
      engine: 'sapi',
      shotId: byoaShotId,
      bindToShot: true,
      updateSubtitle: true,
    });
    assert.equal(voRes.payload.ok, true);
    assert.ok(fs.existsSync(voRes.payload.outputPath));

    const lsRes = await callTool('apply_lip_sync', {
      shotId: byoaShotId,
      tier: 'draft',
      dryRun: true,
      alignFramesToAudio: true,
    });
    assert.equal(lsRes.payload.ok, true);
    assert.equal(lsRes.payload.dryRun, true);
    assert.ok(lsRes.payload.compiledTelaArgs.includes('--audio'));

    const subGen = await callTool('manage_subtitles', { action: 'auto_from_shots' });
    assert.ok(subGen.payload.cueCount >= 1);
    const srtPath = path.join(WORKSPACE, 'e2e_byoa_subs.srt');
    const subExp = await callTool('manage_subtitles', { action: 'export_srt', srtPath });
    assert.ok(fs.existsSync(srtPath) && subExp.payload.srtText.includes('真相就在这扇门背后'));

    const subRough = await callTool('export_rough_cut', {
      outPath: path.join(WORKSPACE, 'e2e_rough_cut_subtitled.mp4'),
      width: 1280,
      height: 736,
      srtPath,
      burnSubtitles: true,
      embedSubtitles: true,
      normalizeLoudness: true,
    });
    assert.equal(subRough.payload.ok, true);
    assert.equal(subRough.payload.burnedSubtitles, true);
    assert.equal(subRough.payload.embeddedSubtitles, true);

    // Restore tidy saved pilot project for downstream UI E2E tests
    await callTool('open_studio_project', { path: projectFile });

    // 9. Assert 44/44 tool coverage
    const missing = expectedTools.filter((t) => !calledTools.has(t));
    console.log(`\n[E2E COVERAGE] called=${calledTools.size}/${expectedTools.length} missing=${missing.length === 0 ? 'none' : missing.join(',')}`);
    assert.equal(missing.length, 0, `Missing MCP tools: ${missing.join(', ')}`);

    // 10. Stdio (--mcp) parity check
    await stdioSmokeTest();
    console.log('[E2E STDIO] --mcp initialize + tools/list (44 tools) OK');
    console.log('\nDIRECTSTUDIO MCP E2E PASS (44/44 tools + real Tela + FFmpeg QA + Subtitles + DirectCut .room)');
  } finally {
    srvProc.kill();
  }
}

main().catch((err) => {
  console.error('\n[E2E FAIL]', err);
  process.exit(1);
});
