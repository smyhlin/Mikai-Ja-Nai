"use strict";
// Real native processing proof. Inputs, runtime/config and byte accounting are
// isolated fixtures; no API response or media response is mocked here.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const {spawnSync} = require("node:child_process");
const {chromium} = require("playwright-core");
const verifyPlaybackRestarts = require("./playback.cjs");
const {verifyServedAssets, clickPlayer, openPlayerPanel, closePlayerDrawer} = require("./player.cjs");

const [origin, output, executablePath, upstream, reportPath, selectedCase] = process.argv.slice(2);
const report = JSON.parse(fs.readFileSync(reportPath));
const matrix = report.processingMatrix;
assert.equal(process.platform, "linux", "The per-job descendant proof uses Linux /proc");
assert.ok(Number.isInteger(report.fixturePid) && report.fixturePid > 1);
assert.ok(Array.isArray(matrix) && matrix.length >= 15, "The native fixture must publish its complete matrix");
assert.ok(matrix.some(row => row.name === "rife-4.25-full"), "The matrix must include the installed RIFE 4.25 Full selection");
fs.mkdirSync(output, {recursive: true});
const completionOnly = selectedCase === "fractional-rife-5-to-2-completion";
const coldOnly = selectedCase === "cold-cancellation-retry";
const seekOnly = selectedCase === "seek-restart";
const selectedMatrix = completionOnly || coldOnly ? [] : seekOnly ? matrix.filter(row => row.name === "builtin1001") :
  selectedCase ? matrix.filter(row => row.name === selectedCase) : matrix;
assert.ok(!selectedCase || completionOnly || coldOnly || selectedMatrix.length === 1, "Unknown native smoke case: " + selectedCase);
const scope = {mode: seekOnly ? "native-seek-restart-smoke" : coldOnly ? "cold-cancellation-smoke" : completionOnly ? "single-completion-smoke" :
    selectedCase ? "single-case-smoke" : "full-matrix",
  selectedCase: selectedCase || null,
  omittedMatrixCases: selectedCase ? matrix.filter(row => !selectedMatrix.includes(row)).map(row => row.name) : [],
  omittedChecks: selectedCase ? [...(seekOnly ? [] : ["native-seek-restart-and-paused-reload"]),
    ...(completionOnly ? [] : ["fractional-rife-completion-and-av-sync"]),
    ...(coldOnly ? [] : ["cold-builder-cancellation-and-retry"])] : []};
fs.writeFileSync(path.join(output, "scope.json"), JSON.stringify(scope, null, 2));
if (selectedCase) console.log("SKIP GPU: " + scope.mode + " omits " +
  scope.omittedMatrixCases.join(", ") + "; " + scope.omittedChecks.join(", "));
const results = [], pageErrors = [];
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));
let current = null, activeId = "", lastState = null, coldCancellation = null;
let nextStateWrite = 0;

function processTable() {
  const rows = new Map();
  for (const name of fs.readdirSync("/proc")) {
    if (!/^\d+$/.test(name)) continue;
    try {
      const text = fs.readFileSync("/proc/" + name + "/stat", "utf8");
      const fields = text.slice(text.lastIndexOf(")") + 2).trim().split(/\s+/);
      rows.set(Number(name), {pid: Number(name), state: fields[0], parent: Number(fields[1]),
        group: Number(fields[2]), session: Number(fields[3]), start: fields[19]});
    } catch (error) { if (!["ENOENT", "ESRCH", "EACCES"].includes(error.code)) throw error; }
  }
  return rows;
}

function nativeProcesses() {
  const table = processTable();
  const descendants = new Set([report.fixturePid]);
  let changed;
  do {
    changed = false;
    for (const row of table.values()) if (descendants.has(row.parent) && !descendants.has(row.pid)) {
      descendants.add(row.pid); changed = true;
    }
  } while (changed);
  const groups = new Set();
  const helpers = [];
  for (const pid of descendants) {
    if (pid === report.fixturePid) continue;
    try {
      const argv = fs.readFileSync("/proc/" + pid + "/cmdline", "utf8").split("\0");
      if (argv.includes("--mikai-internal-hls-encoder")) {
        const row = table.get(pid);
        groups.add(row.group);
        helpers.push({...row, role: "native-hls-encoder"});
      }
    } catch (error) { if (!["ENOENT", "ESRCH", "EACCES"].includes(error.code)) throw error; }
  }
  const helperDescendants = new Set(helpers.map(row => row.pid));
  do {
    changed = false;
    for (const row of table.values()) if (helperDescendants.has(row.parent) && !helperDescendants.has(row.pid)) {
      helperDescendants.add(row.pid); groups.add(row.group); changed = true;
    }
  } while (changed);
  const owned = [...table.values()].filter(row => groups.has(row.group)).map(row => {
    let role = helpers.some(helper => helper.pid === row.pid) ? "native-hls-encoder" : "descendant";
    if (role === "descendant" && helperDescendants.has(row.pid)) {
      try {
        const executable = fs.readFileSync("/proc/" + row.pid + "/cmdline", "utf8").split("\0")[0];
        if (/^trtexec(?:\.exe)?$/i.test(path.basename(executable))) role = "trtexec";
      } catch (error) { if (!["ENOENT", "ESRCH", "EACCES"].includes(error.code)) throw error; }
    }
    return {...row, role};
  });
  return {helpers, groups: [...groups], owned};
}

async function assertReaped(before, includeCurrent = true) {
  const deadline = Date.now() + 30000;
  let remaining;
  do {
    const table = processTable();
    const related = [...table.values()].filter(row => before.groups.includes(row.group) ||
      before.owned.some(known => known.pid === row.pid && known.start === row.start));
    if (includeCurrent) {
      const fresh = nativeProcesses();
      for (const row of fresh.owned) if (!related.some(item => item.pid === row.pid)) related.push(row);
    }
    // Orphaned zombies own no execution, GPU context or open files. Only their
    // parent/PID1 can reap them; preserve them as evidence without calling them
    // a surviving native worker (the isolated launcher uses the same rule).
    const zombies = related.filter(row => ["Z", "X"].includes(row.state));
    remaining = related.filter(row => !["Z", "X"].includes(row.state));
    if (!remaining.length) return {retired: before.owned, remaining: [], retiredZombies: zombies};
    await delay(100);
  } while (Date.now() < deadline);
  assert.deepEqual(remaining, [], "Stop must retire the actual helper process and every owned native descendant");
}

function rate(text) {
  if (typeof text !== "string") return 0;
  const [numerator, denominator] = text.split("/").map(Number);
  return denominator > 0 ? numerator / denominator : 0;
}

function probe(file, packets = false) {
  const entries = "stream=index,codec_type,codec_name,width,height,r_frame_rate,avg_frame_rate" +
    (packets ? ":packet=stream_index,pts_time,duration_time" : "") + ":format=duration";
  const args = ["-v", "error", "-show_entries", entries, "-of", "json"];
  if (packets) args.push("-show_packets");
  args.push(file);
  const result = spawnSync("ffprobe", args, {encoding: "utf8", timeout: 20000, maxBuffer: 16 * 1024 * 1024});
  assert.equal(result.error, undefined, "FFprobe must complete within its own bounded verification deadline");
  assert.equal(result.status, 0, "FFprobe failed: " + (result.stderr || "").slice(-2000));
  return JSON.parse(result.stdout);
}

function expectedOutput(row) {
  const expected = row.expect;
  return {width: expected.sourceWidth * expected.scale, height: expected.sourceHeight * expected.scale,
    fps: expected.sourceFpsNumerator / expected.sourceFpsDenominator *
      expected.fpsFactorNumerator / expected.fpsFactorDenominator};
}

function verifyStreams(metadata, expected) {
  const video = metadata.streams.find(stream => stream.codec_type === "video");
  const audio = metadata.streams.find(stream => stream.codec_type === "audio");
  assert.ok(video && audio, "The produced media must carry both video and audio");
  assert.equal(video.codec_name, "h264");
  assert.equal(audio.codec_name, "aac");
  assert.equal(video.width, expected.width);
  assert.equal(video.height, expected.height);
  const fps = rate(video.avg_frame_rate) || rate(video.r_frame_rate);
  assert.ok(Math.abs(fps - expected.fps) < 0.001, "Encoded FPS " + fps + " must equal requested native FPS " + expected.fps);
  return {video, audio, fps};
}

function timing(metadata, streamIndex) {
  const packets = metadata.packets.filter(packet => packet.stream_index === streamIndex && Number.isFinite(Number(packet.pts_time)));
  assert.ok(packets.length > 0, "The completed media must contain timestamped packets");
  return {first: Math.min(...packets.map(packet => Number(packet.pts_time))),
    end: Math.max(...packets.map(packet => Number(packet.pts_time) + (Number(packet.duration_time) || 0))),
    packets: packets.length};
}

(async () => {
  const browser = await chromium.launch({executablePath, headless: true,
    args: ["--autoplay-policy=no-user-gesture-required"]});
  const context = await browser.newContext({viewport: {width: 1440, height: 1000}, locale: "en-US"});
  await context.route("https://fixture.invalid/poster/**", route => route.fulfill({
    contentType: "image/svg+xml",
    body: '<svg xmlns="http://www.w3.org/2000/svg" width="320" height="480"><path fill="#302632" d="M0 0h320v480H0z"/><text x="24" y="432" fill="#f1a1c6" font-family="sans-serif" font-size="24">Native processing proof</text></svg>'
  }));
  const page = await context.newPage();
  const playRequests = [];
  page.on("request", request => {
    if (request.method() === "POST" && new URL(request.url()).pathname.endsWith("/api/play"))
      playRequests.push(request.postDataJSON());
  });
  page.on("pageerror", error => pageErrors.push(error.message));
  page.on("response", async response => {
    const url = new URL(response.url());
    if (url.pathname.endsWith("/api/state") && response.ok()) {
      try {
        const state = await response.json();
        if (url.searchParams.get("id") === activeId) {
          lastState = state;
          if (state.error || Date.now() >= nextStateWrite) {
            nextStateWrite = Date.now() + 500;
            fs.writeFileSync(path.join(output, "latest-state.json"), JSON.stringify({
              observedAt: new Date().toISOString(), case: current?.name || "cold-cancellation",
              requestId: activeId, state
            }, null, 2));
          }
        }
      } catch { /* Stop can retire a pending poll. */ }
    }
  });
  const apiUrl = (route, params = {}) => new URL("api/" + route + "?" + new URLSearchParams(params), origin).href;
  const api = (route, params = {}) => context.request.get(apiUrl(route, params),
    {headers: {"X-Mikai-Companion": "1"}, timeout: 10000});
  const stateOf = async id => {
    const response = await api("state", {id});
    assert.equal(response.status(), 200);
    return response.json();
  };
  const sourceControl = async data => {
    const response = await context.request.post(upstream + "/__fixture/control", {data, timeout: 10000});
    assert.equal(response.status(), 200);
    return response.json();
  };
  const sourceStats = async () => (await context.request.get(upstream + "/__fixture/stats")).json();
  const mediaSnapshot = () => page.evaluate(() => {
    const video = document.querySelector("video");
    let rms = 0;
    if (window.__audioAnalyser) {
      const samples = new Float32Array(window.__audioAnalyser.fftSize);
      window.__audioAnalyser.getFloatTimeDomainData(samples);
      rms = Math.sqrt(samples.reduce((sum, value) => sum + value * value, 0) / samples.length);
    }
    return {time: video.currentTime, duration: Number.isFinite(video.duration) ? video.duration : null,
      width: video.videoWidth, height: video.videoHeight, paused: video.paused, ended: video.ended,
      firstFrame: window.__firstProcessedFrame || null,
      frames: video.getVideoPlaybackQuality?.().totalVideoFrames || 0,
      audioDecodedBytes: Number(video.webkitAudioDecodedByteCount) || null, audioRms: rms,
      seekable: Array.from({length: video.seekable.length}, (_, i) => [video.seekable.start(i), video.seekable.end(i)]),
      error: video.error ? {code: video.error.code, message: video.error.message} : null};
  });
  const manifest = async url => {
    const response = await context.request.get(url, {timeout: 10000});
    assert.equal(response.status(), 200);
    const text = await response.text();
    const segments = text.split(/\r?\n/).filter(line => line && !line.startsWith("#"));
    assert.ok(segments.length > 0, "A playable HLS manifest must contain completed segments");
    return {text, segments};
  };
  const downloadSegments = async (url, names, file) => {
    const pieces = [];
    for (const name of names) {
      const response = await context.request.get(new URL(name, url).href, {timeout: 10000});
      assert.equal(response.status(), 200);
      pieces.push(await response.body());
    }
    fs.writeFileSync(file, Buffer.concat(pieces));
  };
  const stop = async (id, url, known = nativeProcesses()) => {
    await clickPlayer(page, "#stop");
    await page.locator("#player-session").waitFor({state: "hidden", timeout: 25000});
    assert.equal((await api("state", {id})).status(), 404, "Stop revokes the server job");
    if (url) {
      const response = await context.request.get(url, {timeout: 5000}).catch(() => null);
      assert.ok(!response || response.status() >= 400, "Stop revokes the old media URL");
    }
    const cleanup = await assertReaped(known);
    await sourceControl({action: "release"});
    activeId = "";
    return cleanup;
  };

  async function choose(row) {
    if (!await page.locator("#processing-panel").isVisible())
      await page.locator("#external > summary").click();
    const picture = page.locator("#picture-settings");
    if (await picture.count() && !await picture.evaluate(node => node.open))
      await picture.locator(":scope > summary").click();
    await page.locator("#refresh-processing").click();
    await page.waitForFunction(() => !document.querySelector("#refresh-processing").disabled);
    const response = await api("capabilities");
    assert.equal(response.status(), 200);
    const capabilities = await response.json();
    const selected = row.processing;
    await page.locator("#processing-family").selectOption(selected.family);
    if (selected.family !== "none") {
      await page.locator("#model").selectOption(selected.selectionId);
      await page.locator("#processing-backend").selectOption(selected.backend);
    }
    await page.locator("#anime4k").selectOption(selected.anime4kId || "");
    if (selected.anime4kId) await page.locator("#anime4k-scale").selectOption(String(selected.anime4kScale));
    assert.equal(await page.locator("#play").isEnabled(), true,
      row.name + " must be requestable using the real native capability matrix");
    return {...selected, selectionRevision: selected.family === "none" && !selected.anime4kId ? "" : capabilities.revision};
  }

  async function start(row, source) {
    const selected = await choose(row);
    await page.evaluate(() => {
      window.__firstProcessedFrame = null;
      const video = document.querySelector("video");
      video.requestVideoFrameCallback((_time, metadata) => {
        window.__firstProcessedFrame = {wallTime: Date.now(), mediaTime: metadata.mediaTime,
          width: metadata.width, height: metadata.height, presentedFrames: metadata.presentedFrames};
      });
    });
    const receiptPromise = page.waitForResponse(response => {
      const url = new URL(response.url());
      return url.pathname.endsWith("/api/play") && response.request().method() === "POST";
    }, {timeout: 20000});
    if (source === "hls" || source === "completion" || row.name === "standalone-anime4k") {
      await page.locator("#external").evaluate(node => { node.open = true; });
      const sourceUrl = upstream + (source === "hls" ? "/source/index.m3u8" :
        source === "completion" ? "/completion.mp4" : "/fixture.mp4") + "?case=" + encodeURIComponent(row.name + "-" + source);
      await page.locator("#external-url").fill(sourceUrl);
      await page.locator("#link-form button").click();
    } else await page.locator("#play").click();
    const response = await receiptPromise;
    assert.equal(response.status(), 202, "The canonical native request must be accepted");
    const payload = response.request().postDataJSON();
    assert.deepEqual(payload.processing, selected, "The browser sends the exact native selection and revision");
    const receipt = await response.json();
    activeId = receipt.id;
    assert.equal(activeId, payload.requestId);
    lastState = null;
    return {id: activeId, request: payload};
  }

  async function runCase(row, completion = false) {
    assert.match(row.name, /^[a-z0-9]+(?:[.-][a-z0-9]+)*$/);
    const name = row.name + (completion ? "-completion" : "");
    const directory = path.join(output, name);
    fs.mkdirSync(directory, {recursive: true});
    current = {name, expected: row.expect, completion, sourceKind: completion ? "completion" :
      row.name === "builtin1003" ? "hls" : "main", startedAt: new Date().toISOString()};
    results.push(current);
    console.log("GPU CASE: " + name);
    await sourceControl({action: "begin", name, source: current.sourceKind, gated: !completion});
    const started = Date.now();
    const receipt = await start(row, current.sourceKind);
    current.request = receipt.request;
    current.id = receipt.id;
    if (row.expectFailure) {
      await page.waitForFunction(() => document.querySelector("#player-status").dataset.error === "true",
        null, {timeout: 90000});
      const state = await stateOf(receipt.id);
      assert.equal(state.ready, false);
      assert.ok(!state.url, "A missing graph must never expose unprocessed media");
      assert.equal(state.errorKey, "animejanai.model.missing");
      assert.equal(await page.locator("#screen").isVisible(), false);
      current.failureState = state;
      current.source = await sourceStats();
      current.cleanup = await stop(receipt.id, state.url);
      current.outcome = "pass";
      fs.writeFileSync(path.join(directory, "result.json"), JSON.stringify(current, null, 2));
      console.log("PASS GPU: " + name + " refused the missing graph without media");
      return;
    }
    await page.waitForFunction(() => {
      const video = document.querySelector("video");
      const status = document.querySelector("#player-status");
      return (video.videoWidth > 0 && video.currentTime > 0.25 && !video.paused && window.__firstProcessedFrame) ||
        (status.dataset.error === "true" && status.dataset.key !== "monitorRetry");
    }, null, {timeout: 240000});
    const firstMedia = await mediaSnapshot();
    const state = await stateOf(receipt.id);
    assert.ok(!state.error, "Native producer failed [" + state.errorKey + "]: " + state.error);
    assert.equal(firstMedia.error, null, "The browser must decode the actual processed stream");
    assert.ok(firstMedia.firstFrame && firstMedia.time > 0.25 && !firstMedia.paused,
      "Processed video did not play: " + await page.locator("#player-status").innerText());
    const source = await sourceStats();
    const outputExpected = expectedOutput(row);
    assert.equal(firstMedia.width, outputExpected.width);
    assert.equal(firstMedia.height, outputExpected.height);
    assert.equal(state.ready, true);
    assert.equal(await page.evaluate(() => typeof hls !== "undefined" && hls?.config.startPosition), 0,
      "Every owned PC EVENT stream starts from its beginning, including a direct input");
    assert.equal(state.effectiveProcessing?.nativeProcessingConfirmed, true,
      "Native processing must be confirmed by the actual full-chain output gate");
    assert.ok(["selected-plan", "source-rule", "fixed-plan"].includes(state.effectiveProcessing.stageIdentity));
    if (row.name === "builtin1001") {
      assert.equal(state.effectiveProcessing.videoEncoder, "h264_nvenc");
      assert.equal(state.effectiveProcessing.hardwareFrames, true,
        "The isolated NVIDIA fixture must prove direct CUDA-frame NVENC encoding, not merely a requested option");
    }
    const observed = state.effectiveProcessing.output;
    assert.equal(observed?.width, outputExpected.width);
    assert.equal(observed?.height, outputExpected.height);
    const observedFps = observed.fpsNumerator > 0 && observed.fpsDenominator > 0 ?
      observed.fpsNumerator / observed.fpsDenominator : observed.measuredFps;
    assert.ok(Number.isFinite(observedFps) && Math.abs(observedFps - outputExpected.fps) < 0.05,
      "The native observed FPS must match the selection; coded cadence is verified separately with FFprobe");
    assert.deepEqual(state.effectiveProcessing.stages.map(stage => ({
      kind: stage.kind, id: stage.id, scale: stage.scale || 1
    })), row.expect.orderedStages, "The immutable configured native stage order must match the fixture plan");
    const openingManifest = await manifest(state.url);
    if (!completion) {
      assert.equal(state.finished, false);
      assert.equal(state.producer?.processingComplete, false,
        "First processed frames must play while native processing is still active");
      assert.ok(!openingManifest.text.includes("#EXT-X-ENDLIST"), "Opening output must be a growing HLS event stream");
      assert.ok(source.uniqueBytesServed > 0 && source.uniqueBytesServed < source.totalBytes,
        "Actual source acquisition must still be incomplete at first rendered processed frames");
      assert.equal(source.suffixReleased, false);
    }
    const processes = nativeProcesses();
    if (!completion) assert.ok(processes.helpers.length > 0, "The live native helper must still own the active prefix job");
    current.firstFrame = {elapsedSeconds: (Date.now() - started) / 1000, media: firstMedia, source,
      producer: state.producer, effectiveProcessing: state.effectiveProcessing, processes};
    fs.writeFileSync(path.join(directory, "opening.m3u8"), openingManifest.text);
    const openingFile = path.join(directory, "opening.ts");
    await downloadSegments(state.url, openingManifest.segments.slice(0, 2), openingFile);
    current.openingStreams = verifyStreams(probe(openingFile), outputExpected);
    await openPlayerPanel(page, "information");
    assert.equal(await page.locator("#preparation").isVisible(), true);
    assert.equal(await page.locator("#active-processing").getAttribute("data-effective"), "true");
    await page.locator("#active-processing-details").evaluate(node => { node.open = true; });
    await page.screenshot({path: path.join(directory, "playing.png"), fullPage: true});
    await closePlayerDrawer(page);
    if (!completion) {
      assert.equal(await page.locator("#player-progress-toggle").isVisible(), true);
      assert.equal(await page.locator("#player-progress-toggle").getAttribute("data-state"), "processing");
    }

    if ((seekOnly || !selectedCase) && row.name === "builtin1001") {
      // The initial prefix above proved incomplete acquisition. Release the
      // synthetic middle barrier so real range seeks may fetch their new source
      // location; no producer/media response is replaced by this harness.
      await sourceControl({action: "release"});
      current.restartChecks = [];
      await verifyPlaybackRestarts({page, context, origin, output: directory, playRequests,
        check: message => current.restartChecks.push(message),
        verifyRestart: async replacement => {
          activeId = playRequests.at(-1).requestId;
          assert.equal(replacement.effectiveProcessing.nativeProcessingConfirmed, true);
          assert.equal(replacement.effectiveProcessing.videoEncoder, "h264_nvenc");
          assert.equal(replacement.effectiveProcessing.hardwareFrames, true);
          const resumed = await manifest(replacement.url);
          const resumedFile = path.join(directory, "restart.ts");
          await downloadSegments(replacement.url, resumed.segments.slice(0, 2), resumedFile);
          current.restartStreams = verifyStreams(probe(resumedFile), outputExpected);
          current.restartProducer = replacement.producer;
        }});
      current.replacedProcessRetirement = await assertReaped(processes, false);
      activeId = playRequests.at(-1).requestId;
      const restored = await stateOf(activeId);
      current.cleanup = await stop(activeId, restored.url);
      current.outcome = "pass";
      fs.writeFileSync(path.join(directory, "result.json"), JSON.stringify(current, null, 2));
      console.log("PASS GPU: " + name + " direct NVENC frames, unproduced seek/coalescing, paused reload, tail completion and cleanup");
      current = null;
      return;
    }
    if (completion) {
      const deadline = Date.now() + 240000;
      let finalState = state, playback = firstMedia, maximumAudioRms = firstMedia.audioRms;
      while (Date.now() < deadline) {
        playback = await mediaSnapshot();
        maximumAudioRms = Math.max(maximumAudioRms, playback.audioRms);
        finalState = await stateOf(receipt.id);
        assert.ok(!finalState.error, finalState.error || "Completion must not fail");
        if (finalState.finished && finalState.ready && playback.ended) break;
        await delay(100);
      }
      assert.equal(finalState.finished, true);
      assert.equal(finalState.producer?.processingComplete, true);
      assert.equal(playback.ended, true, "The browser must reach the end of the completed RIFE stream");
      assert.ok(maximumAudioRms > 0.001, "The actual browser must decode audible fixture audio");
      const finalManifest = await manifest(finalState.url);
      assert.ok(finalManifest.text.includes("#EXT-X-ENDLIST"));
      fs.writeFileSync(path.join(directory, "completed.m3u8"), finalManifest.text);
      const completedFile = path.join(directory, "completed.ts");
      await downloadSegments(finalState.url, finalManifest.segments, completedFile);
      const metadata = probe(completedFile, true);
      const streams = verifyStreams(metadata, outputExpected);
      const videoTiming = timing(metadata, streams.video.index), audioTiming = timing(metadata, streams.audio.index);
      const startDrift = Math.abs(videoTiming.first - audioTiming.first);
      const endDrift = Math.abs(videoTiming.end - audioTiming.end);
      assert.ok(startDrift <= 0.15 && endDrift <= 0.15, "RIFE output audio/video timestamps must remain within 150 ms");
      const inputInfo = (await sourceStats()).source;
      assert.ok(Math.abs((videoTiming.end - videoTiming.first) - inputInfo.duration) <= 0.15,
        "RIFE changes frame rate without changing playback duration");
      current.completed = {state: finalState, media: playback, maximumAudioRms,
        videoTiming, audioTiming, startDriftSeconds: startDrift, endDriftSeconds: endDrift,
        streams, source: await sourceStats()};
    } else {
      // A real seek within the produced HLS prefix must work; the fixture never
      // asks for an unproduced timestamp or permits a silent restart fallback.
      const ranges = (await mediaSnapshot()).seekable;
      const range = ranges.find(([begin, end]) => end - begin > 1);
      if (range) {
        const target = Math.min(range[0] + 0.5, range[1] - 0.25);
        await page.locator("video").evaluate((video, position) => { video.currentTime = position; }, target);
        await page.waitForFunction(position => {
          const video = document.querySelector("video");
          return !video.paused && video.currentTime > position + 0.1;
        }, target, {timeout: 10000});
        current.seek = {target, media: await mediaSnapshot()};
      }
    }
    current.cleanup = await stop(receipt.id, state.url, processes);
    current.outcome = "pass";
    fs.writeFileSync(path.join(directory, "result.json"), JSON.stringify(current, null, 2));
    console.log("PASS GPU: " + name + " " + outputExpected.width + "x" + outputExpected.height +
      "@" + outputExpected.fps + (completion ? " completed with synchronized audio" : " prefix before source EOF"));
    current = null;
  }

  async function runColdCancellation() {
    coldCancellation = {outcome: "pending", requestedAt: new Date().toISOString()};
    const previous = JSON.parse(fs.readFileSync(reportPath));
    fs.writeFileSync(path.join(path.dirname(reportPath), "command"), "prepare-cold-case");
    let updated = previous;
    const setupDeadline = Date.now() + 45000;
    while (Date.now() < setupDeadline) {
      await delay(100);
      try { updated = JSON.parse(fs.readFileSync(reportPath)); } catch { continue; }
      if (updated.generation > previous.generation &&
          (updated.coldCancellationCase?.name || updated.coldCancellationError)) break;
    }
    if (!updated.coldCancellationCase?.name || updated.coldCancellationError) {
      coldCancellation.outcome = "unavailable";
      coldCancellation.reason = updated.coldCancellationError || "The fixture did not publish a fresh owned cold-cache case.";
      fs.writeFileSync(path.join(output, "cold-cancellation.json"), JSON.stringify(coldCancellation, null, 2));
      console.log("UNTESTED GPU: cold builder cancellation - " + coldCancellation.reason);
      return;
    }
    const cold = updated.coldCancellationCase;
    assert.equal(cold.cacheWasEmpty, true, "Cold cancellation must not use a previously built cache");
    const template = matrix.find(row => row.name === "anime4k-before-ai");
    const row = {...cold, expect: {...template.expect, ...cold.expect}};
    coldCancellation.fixture = cold;
    const expectedBuilder = fs.statSync(cold.expectedBuilderExecutable);
    await sourceControl({action: "begin", name: "cold-builder-cancellation", source: "main", gated: true});
    const receipt = await start(row, "main");
    coldCancellation.cancelledRequest = receipt.request;
    const deadline = Date.now() + 240000;
    let observed = null, finalState = null;
    while (Date.now() < deadline) {
      const processes = nativeProcesses();
      for (const candidate of processes.owned.filter(item => item.role === "trtexec" && !["Z", "X"].includes(item.state))) {
        try {
          const actual = fs.statSync("/proc/" + candidate.pid + "/exe");
          if (actual.dev !== expectedBuilder.dev || actual.ino !== expectedBuilder.ino) continue;
          const state = await stateOf(receipt.id);
          const live = processTable().get(candidate.pid);
          if (!state.ready && live?.start === candidate.start && !["Z", "X"].includes(live.state)) {
            observed = {at: new Date().toISOString(), builder: candidate, state, processes,
              executable: fs.readlinkSync("/proc/" + candidate.pid + "/exe")};
            break;
          }
        } catch (error) { if (!["ENOENT", "ESRCH"].includes(error.code)) throw error; }
      }
      if (observed) break;
      finalState = await stateOf(receipt.id);
      if (finalState.ready || finalState.error || finalState.finished) break;
      await delay(75);
    }
    if (!observed) {
      coldCancellation.outcome = "not-observed";
      coldCancellation.reason = finalState?.ready ?
        "Playback became ready without observing the exact builder; this is not counted as cold cancellation." :
        finalState?.error || "The exact TensorRT builder did not appear within the bounded observation window.";
      coldCancellation.state = finalState;
      coldCancellation.cleanup = await stop(receipt.id, finalState?.url);
      fs.writeFileSync(path.join(output, "cold-cancellation.json"), JSON.stringify(coldCancellation, null, 2));
      console.log("UNTESTED GPU: cold builder cancellation - " + coldCancellation.reason);
      return;
    }
    coldCancellation.observed = observed;
    coldCancellation.sourceAtStop = await sourceStats();
    coldCancellation.cleanup = await stop(receipt.id, observed.state.url, observed.processes);
    console.log("PASS GPU: real cold TensorRT builder cancelled and owned process groups retired");
    await runCase(row);
    const retry = results.at(-1);
    assert.notEqual(retry.id, receipt.id, "Retry must use a new request identity after cancellation");
    assert.equal(retry.request.processing.selectionId, receipt.request.processing.selectionId);
    assert.equal(retry.request.processing.selectionRevision, receipt.request.processing.selectionRevision,
      "The cancelled and retried jobs must use the same immutable profile definition");
    coldCancellation.retry = {case: retry.name, requestId: retry.id, outcome: retry.outcome};
    coldCancellation.outcome = "pass";
    fs.writeFileSync(path.join(output, "cold-cancellation.json"), JSON.stringify(coldCancellation, null, 2));
  }

  try {
    await verifyServedAssets(context, origin, output);
    await page.goto(origin + "#title/sample-0");
    await page.locator("#title-content").waitFor();
    await page.waitForFunction(() => !document.querySelector("#processing-family").disabled);
    await page.evaluate(async () => {
      const audio = new AudioContext();
      const source = audio.createMediaElementSource(document.querySelector("video"));
      const analyser = audio.createAnalyser();
      source.connect(analyser);
      analyser.connect(audio.destination);
      await audio.resume();
      window.__fixtureAudio = audio;
      window.__audioAnalyser = analyser;
    });
    for (const row of selectedMatrix) await runCase(row);
    if (!selectedCase || completionOnly) {
      const fractional = matrix.find(row => row.name === "fractional-rife-5-to-2");
      assert.ok(fractional, "The completion proof requires the exact 5:2 RIFE recipe");
      await runCase(fractional, true);
    }
    if (!selectedCase || coldOnly) await runColdCancellation();
    if (!selectedCase || coldOnly) assert.equal(coldCancellation?.outcome, "pass",
      "The requested cold-build proof requires an observed real builder, successful Stop and successful retry");
    assert.deepEqual(pageErrors, []);
    fs.writeFileSync(path.join(output, "results.json"), JSON.stringify({scope, cases: results, pageErrors, coldCancellation,
      fixturePid: report.fixturePid,
      stageEvidence: "Configured immutable stage order plus actual native output confirmation and measured geometry/FPS; chain identity is not independently attested unless the native receipt says so."}, null, 2));
  } catch (error) {
    if (current) current.error = String(error);
    await page.screenshot({path: path.join(output, "failure.png"), fullPage: true}).catch(() => {});
    fs.writeFileSync(path.join(output, "failure.json"), JSON.stringify({scope, message: String(error), cases: results, coldCancellation,
      pageErrors, lastState, media: await mediaSnapshot().catch(() => null),
      source: await sourceStats().catch(() => null), processes: nativeProcesses(),
      statuses: await page.locator("[role=status]").allTextContents().catch(() => [])}, null, 2));
    throw error;
  } finally {
    if (activeId) {
      try {
        const before = nativeProcesses();
        await context.request.post(apiUrl("stop", {id: activeId}), {headers: {"X-Mikai-Companion": "1"}, timeout: 10000});
        await assertReaped(before);
      } catch (error) { console.error("GPU cleanup failure:", error.message); process.exitCode = 1; }
    }
    await sourceControl({action: "release"}).catch(() => {});
    await browser.close();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
