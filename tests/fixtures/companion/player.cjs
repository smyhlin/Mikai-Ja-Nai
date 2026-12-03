"use strict";
// Integration checks use the real Companion server and decoded HLS. Control
// responses may be held after acceptance; media/producer results are never mocked.
const assert = require("node:assert/strict");
const {assertControls} = require("./responsive.cjs");
const fs = require("node:fs");
const path = require("node:path");
const {createHash} = require("node:crypto");

async function verifyServedAssets(context, origin, output) {
  const assets = {};
  for (const name of ["index.html", "app.js", "app.css", "tv-remote.js"]) {
    const response = await context.request.get(new URL(name === "index.html" ? "" : name, origin).href,
      {timeout: 8000});
    const served = await response.body();
    const expected = fs.readFileSync(path.resolve(__dirname, "../../../src/app/companion", name));
    const sha256 = bytes => createHash("sha256").update(bytes).digest("hex");
    assets[name] = {status: response.status(), servedSha256: sha256(served),
      sourceSha256: sha256(expected), servedBytes: served.length, sourceBytes: expected.length};
  }
  fs.writeFileSync(path.join(output, "served-assets.json"), JSON.stringify(assets, null, 2));
  for (const [name, asset] of Object.entries(assets)) {
    assert.equal(asset.status, 200, "The actual Companion server must serve " + name);
    assert.equal(asset.servedSha256, asset.sourceSha256,
      "Stale embedded " + name + ": explicitly rebuild companion_browser_fixture before testing current source");
  }
  return assets;
}

async function revealPlayer(page) {
  const frame = page.locator("#player-frame");
  await frame.scrollIntoViewIfNeeded();
  const box = await frame.boundingBox();
  assert.ok(box && box.width > 0 && box.height > 0, "The player host must be visible");
  await page.mouse.move(box.x + box.width / 2, box.y + Math.min(box.height / 3, 80));
  await page.waitForFunction(() => document.querySelector("#player-frame").dataset.controlsVisible !== "false");
}

async function clickPlayer(page, selector) {
  await revealPlayer(page);
  await page.locator(selector).click();
}

async function openPlayerPanel(page, name) {
  await revealPlayer(page);
  const details = page.locator("#player-more");
  if (!await details.evaluate(node => node.open)) {
    const quickId = {source: "player-episodes-toggle", tracks: "player-tracks-toggle",
      processing: "player-settings-toggle"}[name];
    const quick = quickId && page.locator("#" + quickId);
    if (quick && await quick.isVisible()) await quick.click();
    else await details.locator(":scope > summary").click();
  }
  await page.locator('[data-player-panel="' + name + '"]').click();
  await page.locator("#player-panel-" + name).waitFor({state: "visible"});
}

async function closePlayerDrawer(page) {
  const details = page.locator("#player-more");
  if (await details.evaluate(node => node.open)) {
    await page.locator("#player-drawer-close").click();
    await page.waitForFunction(() => !document.querySelector("#player-more").open);
  }
}

async function setPlaybackRate(page, value) {
  const speed = page.locator("#speed");
  const usedDrawer = !await speed.isVisible();
  if (usedDrawer) await openPlayerPanel(page, "tracks");
  await speed.selectOption(String(value));
  if (usedDrawer) await closePlayerDrawer(page);
}

async function verifyIntegratedPlayer({page, context, origin, output, playRequests, check}) {
  const evidence = {kind: "real-hls-integrated-player", layouts: [], panels: []};
  const receipt = () => page.evaluate(() => {
    const entry = Object.entries(sessionStorage).find(([key]) => key.startsWith("mikai-web-owner:"));
    return entry ? JSON.parse(entry[1]) : null;
  });
  const stateOf = async id => {
    const response = await context.request.get(new URL("api/state?" + new URLSearchParams({id}), origin).href,
      {headers: {"X-Mikai-Companion": "1"}, timeout: 8000});
    return {status: response.status(), body: await response.json().catch(() => null)};
  };
  const advance = async () => {
    const before = await page.locator("#video").evaluate(video => video.currentTime);
    await page.waitForFunction(position => {
      const video = document.querySelector("#video");
      return !video.paused && !video.error && video.videoWidth > 0 && video.currentTime > position + .25;
    }, before, {timeout: 10000});
  };
  const bounds = async () => page.evaluate(() => {
    const box = node => {
      const rect = node.getBoundingClientRect();
      return {left: rect.left, top: rect.top, right: rect.right, bottom: rect.bottom,
        width: rect.width, height: rect.height};
    };
    return {frame: box(document.querySelector("#player-frame")),
      drawer: box(document.querySelector(".player-menu")),
      width: innerWidth, height: innerHeight,
      overflow: document.documentElement.scrollWidth > innerWidth + 1};
  });
  const assertDrawerBounds = async label => {
    const geometry = await bounds();
    assert.ok(geometry.drawer.width > 0 && geometry.drawer.height > 0, label + ": drawer has a visible box");
    for (const edge of ["left", "top"])
      assert.ok(geometry.drawer[edge] >= geometry.frame[edge] - 1, label + ": drawer escapes player at " + edge);
    for (const edge of ["right", "bottom"])
      assert.ok(geometry.drawer[edge] <= geometry.frame[edge] + 1, label + ": drawer escapes player at " + edge);
    assert.equal(geometry.overflow, false, label + ": document overflows horizontally");
    return geometry;
  };

  await page.setViewportSize({width: 1366, height: 1024});
  await setPlaybackRate(page, 1);
  await advance();
  const identity = await page.locator("#video").evaluateHandle(video => ({
    video, parent: video.parentElement, source: video.currentSrc
  }));
  const sameVideo = async (sameSource = true) => {
    const result = await identity.evaluate(({video, parent, source}) => ({
      connected: video.isConnected, same: video === document.querySelector("#video"),
      sameParent: video.parentElement === parent, sameSource: video.currentSrc === source,
      error: video.error?.message || null
    }));
    assert.equal(result.connected, true);
    assert.equal(result.same, true, "Presentation changes must preserve the actual media element");
    assert.equal(result.sameParent, true, "The live video must never be reparented");
    if (sameSource) assert.equal(result.sameSource, true, "Presentation changes must preserve the active media attachment");
    assert.equal(result.error, null);
  };
  const originalReceipt = await receipt();
  const presentationRequestCount = playRequests.length;
  await revealPlayer(page);
  assert.equal(await page.evaluate(() => document.fullscreenEnabled), true,
    "This real Chromium fixture must exercise element fullscreen, not count a fallback as native fullscreen");
  await page.locator("#fullscreen").click();
  await page.waitForFunction(() => document.fullscreenElement?.id === "player-frame");
  try {
    await page.waitForFunction(() => {
      const box = document.querySelector("#player-frame").getBoundingClientRect();
      return Math.abs(box.width - innerWidth) <= 1 && Math.abs(box.height - innerHeight) <= 1;
    }, null, {timeout: 5000});
  } catch (error) {
    const geometry = await page.evaluate(() => {
      const frame = document.querySelector("#player-frame"), box = frame.getBoundingClientRect();
      const style = getComputedStyle(frame);
      return {fullscreenElement: document.fullscreenElement?.id, viewport: {width: innerWidth, height: innerHeight},
        box: box.toJSON(), client: {width: frame.clientWidth, height: frame.clientHeight},
        style: {width: style.width, height: style.height, maxWidth: style.maxWidth, maxHeight: style.maxHeight,
          position: style.position, transform: style.transform, border: style.borderWidth, padding: style.padding}};
    });
    fs.writeFileSync(path.join(output, "fullscreen-geometry.json"), JSON.stringify(geometry, null, 2));
    throw error;
  }
  const containment = await page.evaluate(() => {
    const frame = document.querySelector("#player-frame");
    const ids = ["video", "player-controls", "player-more", "previous-episode", "next-episode",
      "stop", "preparation", "player-status", "player-error-details"];
    return {ids: Object.fromEntries(ids.map(id => [id, frame.contains(document.getElementById(id))])),
      videoCount: frame.querySelectorAll("video").length,
      screenContainsStop: document.querySelector("#screen").contains(document.querySelector("#stop")),
      frame: {width: frame.clientWidth, height: frame.clientHeight}, viewport: {width: innerWidth, height: innerHeight}};
  });
  assert.ok(Object.values(containment.ids).every(Boolean), "All playback actions and status must belong to the fullscreen host");
  assert.equal(containment.videoCount, 1);
  assert.equal(containment.screenContainsStop, false, "Hiding the media stage during preparation must not hide Stop");
  assert.ok(Math.abs(containment.frame.width - containment.viewport.width) <= 1);
  assert.ok(Math.abs(containment.frame.height - containment.viewport.height) <= 1);
  for (const name of ["source", "tracks", "processing", "information", "desktop"]) {
    await openPlayerPanel(page, name);
    assert.equal(await page.locator(".player-menu").getAttribute("role"), "dialog");
    assert.equal(await page.locator("#player-panel-" + name).evaluate(node =>
      document.fullscreenElement.contains(node)), true);
    assert.equal(await page.locator("[data-player-pane]").evaluateAll(nodes =>
      nodes.filter(node => !node.hidden && getComputedStyle(node).display !== "none").length), 1,
      "Only the selected drawer panel may be visible");
    evidence.panels.push({name, geometry: await assertDrawerBounds("fullscreen " + name)});
    await sameVideo();
  }
  assert.equal(await page.locator("#processing-panel").evaluate(node =>
    document.querySelector("#player-processing-slot").contains(node)), true);
  assert.equal(await page.locator("#processing-panel").count(), 1,
    "Active settings use the same processing controls rather than a divergent duplicate");
  const picture = await page.locator("#video").boundingBox();
  await page.mouse.click(picture.x + Math.min(40, picture.width / 4),
    picture.y + Math.min(160, picture.height / 2));
  await page.waitForFunction(() => !document.querySelector("#player-more").open);
  assert.equal(await page.locator("#video").evaluate(video => video.paused), false,
    "An outside click dismisses the drawer without also toggling playback");
  await advance();
  await sameVideo();
  assert.equal((await receipt()).id, originalReceipt.id);
  assert.equal(playRequests.length, presentationRequestCount);
  check("Actual fullscreen contains transport, source, tracks, processing and status; drawers preserve live HLS and video identity");

  // Keep the genuine accepted response pending so preparation controls are
  // checked even when this short local source can prepare very quickly.
  await revealPlayer(page);
  await page.locator("#toggle-play").click();
  assert.equal(await page.locator("#video").evaluate(video => video.paused), true);
  const previous = await receipt();
  const oldState = await stateOf(previous.id);
  assert.equal(oldState.status, 200);
  const oldSource = await page.locator("#video").evaluate(video => video.currentSrc);
  const absolutePosition = Number(await page.locator("#timeline").inputValue());
  await openPlayerPanel(page, "processing");
  const encoding = page.locator("#encoding-settings");
  if (!await encoding.evaluate(node => node.open)) await encoding.locator(":scope > summary").click();
  await page.locator("#video-encoder").selectOption("cpu");
  const selectedPreset = await page.locator("#encoding-preset").inputValue() === "speed" ? "balanced" : "speed";
  await page.locator("#encoding-preset").selectOption(selectedPreset);
  assert.equal(playRequests.length, presentationRequestCount, "Editing settings must wait for an explicit Apply");
  let releaseResponse, acceptResponse;
  const held = new Promise(resolve => { releaseResponse = resolve; });
  const accepted = new Promise(resolve => { acceptResponse = resolve; });
  const playRoute = /\/api\/play(?:\?|$)/;
  let intercepted = false;
  await page.route(playRoute, async route => {
    if (intercepted) { await route.continue(); return; }
    intercepted = true;
    try {
      const payload = route.request().postDataJSON();
      const response = await route.fetch({timeout: 10000});
      const body = await response.json();
      acceptResponse({payload, status: response.status(), body});
      await held;
      await route.fulfill({response});
    } catch (error) {
      acceptResponse({error: error.message});
      await route.abort().catch(() => {});
    }
  });
  let replacement;
  try {
    await page.locator("#player-apply-settings").click();
    replacement = await Promise.race([accepted, new Promise((_, reject) =>
      setTimeout(() => reject(new Error("The real PC did not accept in-player settings")), 15000))]);
    assert.equal(replacement.error, undefined);
    assert.equal(replacement.status, 202);
    assert.equal(replacement.body.id, replacement.payload.requestId);
    assert.equal(replacement.payload.previous, previous.id);
    assert.equal(replacement.payload.videoEncoder, "cpu");
    assert.equal(replacement.payload.streamEncoding.preset, selectedPreset);
    assert.ok(Math.abs(replacement.payload.startSeconds - absolutePosition) < .25,
      "Applying settings must retain the paused absolute source position");
    assert.equal(await page.locator("#player-frame").isVisible(), true);
    assert.equal(await page.locator("#stop").isVisible(), true, "Stop remains reachable while preparing the replacement");
    assert.equal(await page.evaluate(() => document.fullscreenElement?.id), "player-frame",
      "Replacing the stream must retain the persistent fullscreen host");
    await sameVideo(false);
  } finally {
    releaseResponse();
    await page.unroute(playRoute);
  }
  await page.waitForFunction(({id, oldSource}) => {
    const entry = Object.entries(sessionStorage).find(([key]) => key.startsWith("mikai-web-owner:"));
    const current = entry && JSON.parse(entry[1]);
    const video = document.querySelector("#video");
    return current?.id === id && !current.pending && current.paused &&
      video.currentSrc !== oldSource && video.readyState >= 2 && video.videoWidth > 0 && video.paused;
  }, {id: replacement.body.id, oldSource}, {timeout: 30000});
  const newState = await stateOf(replacement.body.id);
  assert.equal(newState.status, 200);
  assert.equal(newState.body.ready, true);
  assert.equal(newState.body.effectiveProcessing.streamEncoding.preset, selectedPreset);
  assert.ok(Math.abs(newState.body.producer.streamStartSeconds - replacement.payload.startSeconds) < .05);
  assert.equal((await stateOf(previous.id)).status, 404);
  const oldMedia = await context.request.get(oldState.body.url, {timeout: 5000}).catch(() => null);
  assert.ok(!oldMedia || oldMedia.status() >= 400, "Applying settings revokes the previous public media URL");
  const pausedTime = await page.locator("#video").evaluate(video => video.currentTime);
  await page.waitForTimeout(350);
  assert.ok(Math.abs(await page.locator("#video").evaluate(video => video.currentTime) - pausedTime) < .05);
  assert.equal(playRequests.length, presentationRequestCount + 1);
  await sameVideo(false);
  evidence.settingsReplacement = {id: replacement.body.id, previous: previous.id,
    startSeconds: replacement.payload.startSeconds, paused: (await receipt()).paused,
    encoding: newState.body.effectiveProcessing.streamEncoding, producer: newState.body.producer};
  await openPlayerPanel(page, "processing");
  await page.screenshot({path: path.join(output, "player-fullscreen-settings.png")});
  await closePlayerDrawer(page);
  await revealPlayer(page);
  await page.locator("#toggle-play").click();
  await advance();
  await page.locator("#fullscreen").click();
  await page.waitForFunction(() => !document.fullscreenElement);
  check("Applying in-player encoding settings replaces the actual HLS job in fullscreen, retaining paused position and revoking the old stream");

  const stableRequestCount = playRequests.length;
  const stableId = (await receipt()).id;
  for (const [name, width, height] of [["narrow-foldable", 280, 653], ["compact-phone", 320, 568],
    ["short-landscape", 667, 375], ["ipad-12-9-portrait", 1024, 1366],
    ["ipad-12-9-landscape", 1366, 1024], ["tablet-16-10", 1280, 800], ["tablet-16-9", 1280, 720],
    ["ultrawide", 3440, 1440], ["ipad-split", 694, 1024], ["phone", 390, 844]]) {
    await page.setViewportSize({width, height});
    await revealPlayer(page);
    for (const id of ["toggle-play", "seek-back", "seek-forward", "mute", "fullscreen"]) {
      const control = page.locator("#" + id);
      assert.equal(await control.isVisible(), true, name + ": core transport is reachable");
      assert.ok(await control.getAttribute("aria-label"), "Transport has an accessible name: " + id);
      const box = await control.boundingBox();
      assert.ok(box.width >= 44 && box.height >= 44, name + ": touch target is at least 44 CSS pixels: " + id);
    }
    await page.locator("#fullscreen").evaluate(node => node.scrollIntoView({block:"center"}));
    await assertControls(page, ["#toggle-play", "#seek-back", "#seek-forward", "#mute", "#fullscreen", "#player-more > summary"], "#player-frame");
    await openPlayerPanel(page, "tracks");
    evidence.layouts.push({name, geometry: await assertDrawerBounds(name)});
    if (["narrow-foldable", "short-landscape", "ipad-12-9-landscape", "ultrawide"].includes(name))
      await page.screenshot({path: path.join(output, "player-drawer-" + name + ".png")});
    await closePlayerDrawer(page);
    await sameVideo(false);
  }

  // Exercise a real touch pointer on the same active media element. This is
  // Chromium's touch emulation, not a claim of physical iPad/Safari coverage.
  const cdp = await context.newCDPSession(page);
  await cdp.send("Emulation.setTouchEmulationEnabled", {enabled: true, maxTouchPoints: 1});
  const tap = async locator => {
    const box = await locator.boundingBox();
    assert.ok(box && box.width > 0 && box.height > 0);
    const point = {x: box.x + box.width / 2, y: box.y + box.height / 2};
    await cdp.send("Input.dispatchTouchEvent", {type: "touchStart", touchPoints: [point]});
    await cdp.send("Input.dispatchTouchEvent", {type: "touchEnd", touchPoints: []});
  };
  try {
    await page.evaluate(() => document.activeElement?.blur());
    await page.mouse.move(0, 0);
    await page.waitForFunction(() => document.querySelector("#player-frame").dataset.controlsVisible === "false",
      null, {timeout: 8000});
    const paused = await page.locator("#video").evaluate(video => video.paused);
    await tap(page.locator("#video"));
    await page.waitForFunction(() => document.querySelector("#player-frame").dataset.controlsVisible === "true");
    assert.equal(await page.locator("#video").evaluate(video => video.paused), paused,
      "The first touch reveals hidden controls without changing playback intent");
    await tap(page.locator("#player-more > summary"));
    await page.waitForFunction(() => document.querySelector("#player-more").open);
    await tap(page.locator('[data-player-panel="tracks"]'));
    await page.locator("#player-panel-tracks").waitFor({state: "visible"});
    await assertDrawerBounds("touch drawer");
    await tap(page.locator("#player-drawer-close"));
    await page.waitForFunction(() => !document.querySelector("#player-more").open);
    await advance();
  } finally {
    await cdp.send("Emulation.setTouchEmulationEnabled", {enabled: false});
    await cdp.detach();
  }
  await page.setViewportSize({width: 1024, height: 1366});
  await revealPlayer(page);
  const escapeOpener = await page.locator("#player-tracks-toggle").isVisible()
    ? "#player-tracks-toggle" : "#player-more > summary";
  await openPlayerPanel(page, "tracks");
  await page.keyboard.press("Escape");
  await page.waitForFunction(() => !document.querySelector("#player-more").open);
  assert.equal(await page.locator(escapeOpener).evaluate(node => node === document.activeElement), true,
    "Escape restores the exact drawer opener inside the player");
  await page.evaluate(() => document.activeElement?.blur());
  await page.keyboard.press("k");
  assert.equal(await page.locator("#video").evaluate(video => video.paused), true);
  await page.keyboard.press("Space");
  await advance();
  assert.equal((await receipt()).id, stableId);
  assert.equal(playRequests.length, stableRequestCount);
  await sameVideo(false);
  evidence.finalMedia = await page.locator("#video").evaluate(video => ({
    time: video.currentTime, paused: video.paused, width: video.videoWidth, height: video.videoHeight
  }));
  fs.writeFileSync(path.join(output, "integrated-player.json"), JSON.stringify(evidence, null, 2));
  await identity.dispose();
  check("Playing HLS remains continuous across phone/iPad drawers, real touch reveal, Escape focus return and keyboard controls");
}

module.exports = {verifyServedAssets, revealPlayer, clickPlayer, openPlayerPanel, closePlayerDrawer, setPlaybackRate, verifyIntegratedPlayer};
