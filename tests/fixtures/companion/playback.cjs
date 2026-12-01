"use strict";
// Real server + actual HLS only. Intercepting an accepted control response below
// changes transport timing; it never fabricates a media or producer result.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

async function importLocalSubtitles(page, text, name = "fixture.vtt") {
  const options = page.locator("#player-more");
  if (!await options.evaluate(element => element.open))
    await options.locator(":scope > summary").click();
  await page.locator("#player-more-content input[type=file]").setInputFiles({
    name, mimeType: name.endsWith(".srt") ? "application/x-subrip" : "text/vtt",
    buffer: Buffer.from(text, "utf8")
  });
  await page.waitForFunction(() => Array.from(document.querySelector("video").textTracks)
    .some(track => track.mode === "showing" && Array.from(track.cues || [])
      .some(cue => cue.text.startsWith("fixture-subtitle-"))));
  await options.locator(":scope > summary").click();
}

module.exports = async function verifyPlaybackRestarts({
  page, context, origin, output, playRequests, check, verifyRestart = async () => {}
}) {
  const evidence = {kind: "real-backend-hls-restarts", requests: []};
  const api = async (name, params = {}) => {
    const response = await context.request.get(
      new URL("api/" + name + "?" + new URLSearchParams(params), origin).href,
      {headers: {"X-Mikai-Companion": "1"}, timeout: 8000});
    return {status: response.status(), body: await response.json().catch(() => null)};
  };
  const receipt = () => page.evaluate(() => {
    const entry = Object.entries(sessionStorage).find(([key]) => key.startsWith("mikai-web-owner:"));
    return entry ? JSON.parse(entry[1]) : null;
  });
  const seek = target => page.locator("#timeline").evaluate((slider, value) => {
    slider.value = String(value);
    slider.dispatchEvent(new Event("input", {bubbles: true}));
    slider.dispatchEvent(new Event("change", {bubbles: true}));
  }, target);
  const readyPaused = async () => {
    await page.waitForFunction(() => {
      const video = document.querySelector("video");
      return video.readyState >= 2 && video.videoWidth > 0 && video.paused &&
        !document.querySelector("#screen").hidden;
    }, null, {timeout: 30000});
    const before = await page.locator("video").evaluate(video => video.currentTime);
    await page.waitForTimeout(350);
    const after = await page.locator("video").evaluate(video => video.currentTime);
    assert.ok(Math.abs(after - before) < .05, "A paused seek must not advance playback");
  };
  let oldReceipt = await receipt();
  assert.ok(oldReceipt?.id && !oldReceipt.pending);
  let oldState = await api("state", {id: oldReceipt.id});
  assert.equal(oldState.status, 200);
  const duration = oldState.body.producer.sourceDurationSeconds;
  const finalTarget = Math.floor(duration - 6);
  const firstTarget = finalTarget - 3;
  assert.ok(duration >= 40 && duration <= 50, "The seek fixture requires the bounded 45-second source");
  assert.ok(oldState.body.producer.producedUntilSeconds < firstTarget,
    "The first seek must reach source content the current producer has not produced");
  evidence.before = oldState.body.producer;
  await page.locator("#speed").selectOption("1");

  // Preserve an actively playing intent across a replacement before testing
  // the separate paused/reload path. A stale pause event from detachVideo must
  // not pause the next generation.
  assert.equal(await page.locator("video").evaluate(video => video.paused), false);
  const activeTarget = Math.min(firstTarget - 8, Math.ceil(oldState.body.producer.producedUntilSeconds) + 4);
  assert.ok(activeTarget > oldState.body.producer.producedUntilSeconds);
  const activePrevious = oldReceipt.id;
  await seek(activeTarget);
  await page.waitForFunction(({target, previous}) => {
    const entry = Object.entries(sessionStorage).find(([key]) => key.startsWith("mikai-web-owner:"));
    const current = entry && JSON.parse(entry[1]);
    const video = document.querySelector("video");
    return current && current.id !== previous && !current.pending &&
      current.payload.startSeconds === target && video.readyState >= 2 &&
      video.currentTime > .25 && !video.paused;
  }, {target: activeTarget, previous: activePrevious}, {timeout: 30000});
  oldReceipt = await receipt();
  assert.equal(oldReceipt.paused, false);
  oldState = await api("state", {id: oldReceipt.id});
  assert.equal(oldState.status, 200);
  assert.equal(oldState.body.producer.streamStartSeconds, activeTarget);
  assert.equal((await api("state", {id: activePrevious})).status, 404);
  assert.ok(oldState.body.producer.producedUntilSeconds < firstTarget);
  evidence.playingRestart = {id: oldReceipt.id, previous: activePrevious,
    producer: oldState.body.producer, paused: oldReceipt.paused};
  check("An actively playing seek starts its replacement without inheriting a stale pause from the retired media");
  if (!await page.locator("video").evaluate(video => video.paused))
    await page.locator("#toggle-play").click();
  assert.equal(await page.locator("video").evaluate(video => video.paused), true);

  const timestamp = seconds => "00:" + String(Math.floor(seconds / 60)).padStart(2, "0") +
    ":" + (seconds % 60).toFixed(3).padStart(6, "0");
  await importLocalSubtitles(page, "WEBVTT\n\n" + timestamp(activeTarget + .05) + " --> " +
    timestamp(activeTarget + 1.5) + "\nfixture-subtitle-before\n\n" +
    timestamp(finalTarget + .2) + " --> " + timestamp(finalTarget + 1.5) + "\nfixture-subtitle-after\n");
  assert.equal(await page.locator("video").evaluate(video => Array.from(video.textTracks)
    .find(track => track.mode === "showing")?.cues.length), 2);

  let releaseResponse, acceptedResolve, acceptedReject, captured = false;
  const held = new Promise(resolve => { releaseResponse = resolve; });
  const accepted = new Promise((resolve, reject) => {
    acceptedResolve = resolve; acceptedReject = reject;
  });
  const playRoute = /\/api\/play(?:\?|$)/;
  const requestStart = playRequests.length;
  await page.route(playRoute, async route => {
    if (captured) { await route.continue(); return; }
    captured = true;
    try {
      const payload = route.request().postDataJSON();
      const response = await route.fetch({timeout: 10000});
      assert.equal(response.status(), 202, "The real PC must accept the first seek");
      const body = await response.json();
      assert.equal(body.id, payload.requestId);
      acceptedResolve({payload, body});
      await held;
      await route.fulfill({response});
    } catch (error) {
      acceptedReject(error);
      await route.abort().catch(() => {});
    }
  });
  let intermediate;
  try {
    await seek(firstTarget);
    intermediate = await Promise.race([accepted, new Promise((_, reject) =>
      setTimeout(() => reject(new Error("The first seek was not accepted")), 15000))]);
    await seek(finalTarget - 1);
    await seek(finalTarget);
    // The server has accepted the first replacement, but the page still owns
    // its pending receipt. Only the final scrub may be queued behind it.
    assert.equal(playRequests.length - requestStart, 1);
    assert.equal((await receipt()).payload.startSeconds, firstTarget);
    releaseResponse();
    await page.waitForFunction(target => {
      const entry = Object.entries(sessionStorage).find(([key]) => key.startsWith("mikai-web-owner:"));
      const current = entry && JSON.parse(entry[1]);
      return current && !current.pending && current.payload.startSeconds === target;
    }, finalTarget, {timeout: 30000});
  } finally {
    releaseResponse();
    await page.unroute(playRoute);
  }
  const finalReceipt = await receipt();
  const replacements = [...new Map(playRequests.slice(requestStart).map(row => [row.requestId, row])).values()];
  assert.equal(replacements.length, 2, "Rapid scrubs coalesce to one final replacement");
  assert.equal(replacements[0].previous, oldReceipt.id);
  assert.equal(replacements[0].startSeconds, firstTarget);
  assert.equal(replacements[1].previous, intermediate.body.id);
  assert.equal(replacements[1].startSeconds, finalTarget);
  assert.equal((await api("state", {id: oldReceipt.id})).status, 404);
  assert.equal((await api("state", {id: intermediate.body.id})).status, 404);
  try {
    assert.ok((await context.request.get(oldState.body.url, {timeout: 5000})).status() >= 400,
      "The old public playlist must be revoked");
  } catch (error) {
    if (error.code === "ERR_ASSERTION") throw error; // Closed retired listener is also revocation.
  }
  await readyPaused();
  evidence.subtitles = await page.locator("video").evaluate(video =>
    Array.from(video.textTracks).filter(track => track.mode === "showing")
      .flatMap(track => Array.from(track.cues || []).map(cue => ({
        start: cue.startTime, end: cue.endTime, text: cue.text
      }))));
  assert.equal(evidence.subtitles.length, 1, "A source-relative cue before the restart must not reappear");
  assert.equal(evidence.subtitles[0].text.trim(), "fixture-subtitle-after");
  assert.ok(Math.abs(evidence.subtitles[0].start - .2) < .001);
  assert.ok(Math.abs(evidence.subtitles[0].end - 1.5) < .001);
  const finalState = (await api("state", {id: finalReceipt.id})).body;
  assert.equal(finalState.producer.streamStartSeconds, finalTarget);
  await verifyRestart(finalState);
  assert.ok(Math.abs(finalState.producer.sourceDurationSeconds - duration) < .15,
    "Restart state retains full source duration, without adding the origin twice");
  assert.ok(Math.abs(Number(await page.locator("#timeline").getAttribute("max")) - duration) < .15);
  assert.ok(Number(await page.locator("#timeline").inputValue()) >= finalTarget - .1);
  evidence.requests = replacements.map(row => ({id: row.requestId, previous: row.previous, startSeconds: row.startSeconds}));
  evidence.pausedRestart = {producer: finalState.producer,
    media: await page.locator("video").evaluate(video => ({time: video.currentTime, duration: video.duration, paused: video.paused}))};
  check("A paused seek beyond the produced prefix restarts real HLS; rapid scrubs retain ownership and coalesce");

  // Produce an actual playback sample at the new absolute position, then pause
  // so the confirmed progress write can be compared with the desktop store.
  await page.locator("#toggle-play").click();
  await page.waitForFunction(() => document.querySelector("video").currentTime > .35 &&
    !document.querySelector("video").paused, null, {timeout: 10000});
  await page.locator("#toggle-play").click();
  assert.equal(await page.locator("video").evaluate(video => Array.from(video.textTracks)
    .some(track => track.mode === "showing" && Array.from(track.activeCues || [])
      .some(cue => cue.text.trim() === "fixture-subtitle-after"))), true,
    "The browser must activate the rebased local cue during actual post-seek playback");
  check("Imported VTT cues preserve source time through a real HLS restart and activate at the new origin");

  for (let attempt = 0; attempt < 40; ++attempt) {
    const history = await api("history", {ref: oldReceipt.selection.ref});
    const position = history.body?.history?.offsets?.[oldReceipt.selection.episode];
    if (Number(position) >= finalTarget && Number(position) < finalTarget + 2) {
      evidence.syncedProgress = history.body.history; break;
    }
    await page.waitForTimeout(100);
  }
  assert.ok(evidence.syncedProgress, "PC history must receive the absolute post-seek position");
  const beforeReload = playRequests.length;
  await page.reload();
  await readyPaused();
  assert.equal(playRequests.length, beforeReload, "Reload of an accepted job must not create another producer");
  assert.equal((await receipt()).id, finalReceipt.id);
  assert.ok(Number(await page.locator("#timeline").inputValue()) >= finalTarget - .1);
  check("Paused seek intent survives reload and source-relative progress is synchronized with the PC");

  await page.locator("#toggle-play").click();
  await page.waitForFunction(() => document.querySelector("video").ended, null, {timeout: 20000});
  for (let attempt = 0; attempt < 40; ++attempt) {
    const history = await api("history", {ref: oldReceipt.selection.ref});
    if (history.body?.history?.watched?.includes(oldReceipt.selection.episode)) {
      evidence.completedHistory = history.body.history; break;
    }
    await page.waitForTimeout(100);
  }
  assert.ok(evidence.completedHistory, "Real near-end playback must mark the episode watched in PC history");
  assert.equal(evidence.completedHistory.offsets?.[oldReceipt.selection.episode], undefined);
  evidence.completed = (await api("state", {id: finalReceipt.id})).body.producer;
  assert.equal(evidence.completed.processingComplete, true);
  await page.screenshot({path: path.join(output, "seek-complete-ipad.png"), fullPage: true});
  check("A restarted tail reaches real ENDLIST and synchronizes watched state without a stale resume offset");

  // Restore a new beginning so subsequent catalogue/ownership journeys still
  // exercise a live video instead of inheriting this completed tail.
  await seek(0);
  await page.waitForFunction(() => {
    const entry = Object.entries(sessionStorage).find(([key]) => key.startsWith("mikai-web-owner:"));
    const current = entry && JSON.parse(entry[1]);
    return current && !current.pending && current.payload.startSeconds === 0 &&
      document.querySelector("video").readyState >= 2;
  }, null, {timeout: 30000});
  if (await page.locator("video").evaluate(video => video.paused))
    await page.locator("#toggle-play").click();
  fs.writeFileSync(path.join(output, "playback-restarts.json"), JSON.stringify(evidence, null, 2));
};
module.exports.importLocalSubtitles = importLocalSubtitles;
