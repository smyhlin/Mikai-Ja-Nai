"use strict";
// This controls API replies to exercise browser state and request ownership.
// It proves selection/recovery UI behavior, not execution of a native model.
// Native processing and early HLS delivery require the separate real GPU fixture.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const {spawnSync} = require("node:child_process");
const {chromium} = require("playwright-core");
const {clickPlayer, openPlayerPanel} = require("./player.cjs");
const [root, output, executablePath, media] = process.argv.slice(2);
fs.mkdirSync(output, {recursive: true});
const hlsDirectory = path.join(output, "hls-input");
fs.mkdirSync(hlsDirectory, {recursive: true});
const hlsManifest = path.join(hlsDirectory, "index.m3u8");
const mux = spawnSync("ffmpeg", ["-hide_banner", "-loglevel", "error", "-y", "-i", media,
  "-t", "12", "-map", "0:v:0", "-map", "0:a:0", "-c", "copy", "-hls_time", "2",
  "-hls_playlist_type", "event", "-hls_segment_filename", path.join(hlsDirectory, "segment-%03d.ts"),
  hlsManifest], {encoding: "utf8", timeout: 20000});
assert.equal(mux.error, undefined);
assert.equal(mux.status, 0, "The HLS playback fixture must mux successfully: " + mux.stderr);
// Keep this real encoded prefix open, so a live-edge start would visibly skip
// its opening frames. API replies remain deliberate UI fixtures, not AI proof.
fs.writeFileSync(hlsManifest, fs.readFileSync(hlsManifest, "utf8").replace(/^#EXT-X-ENDLIST\r?\n?/m, ""));
(async () => {
  const browser = await chromium.launch({executablePath, headless: true,
    args: ["--autoplay-policy=no-user-gesture-required"]});
  const context = await browser.newContext({viewport: {width: 390, height: 844}, locale: "en-US"});
  const page = await context.newPage();
  const errors = [], checks = [], attempts = [];
  page.on("pageerror", error => errors.push(error.message));
  let revision = "fixture-r1", installed = false, active = null, losePlay = false, failStop = false;
  let backendId = "tensorrt", hlsMedia = false, rejectLeadingShader = false;
  const backend = (requiresAji = true) => ({
    id: backendId, installed, requiresAji, validationRequired: true,
    status: !requiresAji || installed ? "selectable" : "unavailable",
    reasonKey: !requiresAji || installed ? "" : "animejanai.installation.recordMissing",
    reason: !requiresAji || installed ? "" : "Install TensorRT on the PC."
  });
  const capabilities = () => ({
    schema: "mikai.companion.capabilities/1", revision,
    families: [
      {id: "none", label: "Original", status: "selectable"},
      {id: "standard", label: "Standard", status: "selectable"},
      {id: "prepared-native", label: "Prepared Native", status: "unavailable", reason: "This runtime is unavailable on this platform."}
    ],
    backends: [{id: backendId, label: backendId === "tensorrt" ? "TensorRT" : "DirectML",
      installed, status: installed ? "selectable" : "unavailable"}],
    selections: [
      {family: "standard", id: "builtin1001", revision, label: "Quality", category: "Profiles",
        requiresAji: true, sourceDependent: true, backends: [backend()],
        stages: [{index: 1, kind: "onnx", id: "test-model", label: "Quality model", scale: 2}]},
      {family: "standard", id: "custom-shaders", revision,
        label: "A long custom profile name with Anime4K restoration and source conditions",
        category: "Custom profiles", sourceDependent: true, requiresAji: false,
        backends: [backend(false)], chains: [{
          number: 1, minResolution: "0x0", maxResolution: "1280x720", minFps: 0, maxFps: 31,
          requiresAji: false,
          stages: [{index: 1, kind: "anime4k", id: "hq_a", label: "A (High Quality)", scale: 2,
            preResizeHeight: 0, preResizePercent: 100, frames: 0}]
        }]},
      {family: "standard", id: "conditional-shaders", revision, label: "Conditional shader and AI profile",
        category: "Custom profiles", sourceDependent: true, requiresAji: false, backends: [backend(false)],
        chains: [
          {number: 1, maxResolution: "1280x720", requiresAji: true,
            stages: [{kind: "anime4k", id: "hq_a", label: "A (High Quality)", scale: 2},
              {kind: "onnx", id: "test-model", label: "Quality model", scale: 2}],
            backends: [{...backend(), ...(backendId === "directml" ? {status: "unavailable",
              reasonKey: "processing.shaderUploadUnavailable",
              reason: "This DirectML runtime cannot pass Anime4K output to a later AI stage in a web stream. Select TensorRT, or place Anime4K after the AI stages."} : {})}]},
          {number: 2, minResolution: "1281x721", requiresAji: false,
            stages: [{kind: "anime4k", id: "hq_a", label: "A (High Quality)", scale: 1}],
            backends: [backend(false)]}
        ]},
      {family: "standard", id: "rife:fixture", revision, label: "RIFE 4.26 · 2×",
        category: "Interpolation", sourceDependent: true, requiresAji: true,
        backends: [backend()], chains: [{
          number: 1, stages: [{kind: "onnx", id: "custom", label: "Registered custom model", scale: 2}],
          rife: {enabled: true, model: "RIFE 4.26", factorNumerator: 2, factorDenominator: 1,
            beforeUpscale: true, ensemble: true, sceneThreshold: 0.15}
        }]},
      {family: "prepared-native", id: "recipe:sha256:fixture:tensorrt", revision, label: "Stored native recipe",
        category: "Recipes", sourceDependent: true, requiresAji: true, stages: [],
        backends: [{...backend(), status: "unavailable", reasonKey: "native.runtimeUnavailable",
          reason: "This runtime is unavailable on this platform."}]}
    ],
    anime4k: [{id: "hq_a", revision, label: "A (High Quality)", category: "HQ", scale: 2, status: "selectable"},
      {id: "exp_thin_hq", revision, label: "Thin Lines · HQ", category: "Experimental", status: "selectable"}],
    current: {family: "none", selectionId: "", selectionRevision: "", backend: null, anime4kId: ""}
  });
  await page.route("http://mikai.test/**", async route => {
    const url = new URL(route.request().url()), name = url.pathname.split("/").pop();
    if (url.pathname.startsWith("/media/hls/") && /^(?:index\.m3u8|segment-\d+\.ts)$/.test(name)) {
      return route.fulfill({contentType: name.endsWith(".m3u8") ? "application/vnd.apple.mpegurl" : "video/mp2t",
        body: fs.readFileSync(path.join(hlsDirectory, name))});
    }
    if (name === "fixture.mp4") return route.fulfill({
      contentType: "video/mp4", body: fs.readFileSync(media)
    });
    if (!url.pathname.includes("/api/")) {
      const asset = name || "index.html";
      if (!["index.html", "app.js", "app.css", "tv-remote.js", "hls.js"].includes(asset)) return route.fulfill({status: 404, body: ""});
      return route.fulfill({contentType: asset.endsWith(".css") ? "text/css" :
        asset.endsWith(".js") ? "text/javascript" : "text/html",
        body: fs.readFileSync(path.join(root, "src/app/companion", asset))});
    }
    if (name === "capabilities") return route.fulfill({json: capabilities()});
    if (name === "search") return route.fulfill({json: {items: [{ref: "sample-0", title: "Dawn at Sea", year: 2026}], page: 1, pages: 1}});
    if (name === "title") return route.fulfill({json: {
      ref: "sample-0", title: "Dawn at Sea", description: "Processing UI fixture.", releases: [
        {id: "dub", name: "Fixture dub", episodes: [{number: "1"}, {number: "2"}]}
      ]
    }});
    if (name === "play") {
      assert.match(route.request().headers()["content-type"], /application\/json/);
      const body = route.request().postDataJSON();
      assert.equal(body.schema, "mikai.companion.play/2");
      assert.match(body.requestId, /^[a-f0-9]{32}$/);
      attempts.push(body);
      if (active?.id === body.requestId) assert.deepEqual(body, active.request);
      else {
        if (active && body.previous !== active.id) return route.fulfill({status: 409, json: {error: "busy"}});
        active = {id: body.requestId, request: body, polls: 0,
          stale: !(!body.processing.anime4kId && body.processing.family === "none") &&
            body.processing.selectionRevision !== revision};
      }
      if (losePlay) { losePlay = false; return route.abort("failed"); }
      return route.fulfill({status: 202, json: {id: active.id}});
    }
    if (name === "state") {
      if (!active || url.searchParams.get("id") !== active.id) return route.fulfill({status: 404, json: {error: "sessionEnded"}});
      active.polls++;
      if (active.stale) return route.fulfill({json: {
        ready: false, finished: true, error: "The selected pipeline changed.", errorKey: "selectionChanged",
        producer: {stage: "preparing", progress: null, processingComplete: false}
      }});
      if (rejectLeadingShader) return route.fulfill({json: {
        ready: false, finished: true, errorKey: "processing.shaderUploadUnavailable",
        error: "This DirectML runtime cannot pass Anime4K output to a later AI stage in a web stream. Select TensorRT, or place Anime4K after the AI stages.",
        producer: {stage: "preparing", progress: null, processingComplete: false}
      }});
      return route.fulfill({json: {
        ready: active.polls > 1, finished: false, url: hlsMedia ?
          "http://mikai.test/media/hls/index.m3u8" : "http://mikai.test/media/fixture.mp4",
        producer: {stage: "processing", progress: 41, sourceDurationSeconds: 45, producedUntilSeconds: 12,
          sourceFetchComplete: false, processingComplete: false},
        effectiveProcessing: {...active.request.processing, label: "Accepted pipeline",
          nativeProcessingConfirmed: true, chainIdentityConfirmed: false, stageIdentity: "selected-plan",
          selectedChain: 1, stages: [{kind: "anime4k", id: "hq_a", label: "A (High Quality)", scale: 2},
            {kind: "rife", id: "rife-fixture", label: "RIFE 4.26", factorNumerator: 5, factorDenominator: 2,
              ensemble: true, sceneThreshold: 0.15}],
          output: {width: 1280, height: 960, fpsNumerator: null, fpsDenominator: null, measuredFps: 59.94}}
      }});
    }
    if (name === "stop") {
      if (failStop) { failStop = false; return route.abort("failed"); }
      if (active?.id === url.searchParams.get("id")) active = null;
      return route.fulfill({json: {}});
    }
    return route.fulfill({status: 404, json: {error: "invalidRequest"}});
  });
  const check = label => { checks.push(label); console.log("PASS: " + label); };
  const waitPlaying = () => page.waitForFunction(() => {
    const video = document.querySelector("video");
    return video.videoWidth > 0 && video.currentTime > 0.2 && !video.paused;
  }, null, {timeout: 20000});
  const openPicture = async () => {
    if (await page.locator("#processing-panel").evaluate(node => !!node.closest("#player-frame")))
      await openPlayerPanel(page, "processing");
    else if (!await page.locator("#processing-panel").isVisible())
      await page.locator("#external > summary").click();
    const disclosure = page.locator("#picture-settings");
    if (await disclosure.count() && !await disclosure.evaluate(node => node.open))
      await disclosure.locator(":scope > summary").click();
  };
  const stop = async () => {
    await clickPlayer(page, "#stop");
    await page.locator("#watch-dock").waitFor({state: "hidden"});
  };
  try {
    await page.goto("http://mikai.test/mikai/session/");
    await page.locator(".card").click();
    await page.locator("#title-content").waitFor();
    await page.waitForFunction(() => !document.querySelector("#processing-family").disabled);
    await openPicture();
    await page.locator("#processing-family").selectOption("prepared-native");
    assert.equal(await page.locator("#play").isDisabled(), true);
    assert.match(await page.locator("#processing-availability").innerText(), /required native runtime/);
    await page.locator("#language").click();
    assert.match(await page.locator("#processing-availability").innerText(), /Потрібний нативний рушій/);
    assert.equal(await page.locator("#processing-reason-details").isVisible(), true);
    assert.match(await page.locator("#processing-reason-detail").textContent(), /unavailable on this platform/);
    await page.locator("#language").click();
    await page.screenshot({path: path.join(output, "processing-unavailable-phone.png"), fullPage: true});
    await page.locator("#processing-family").selectOption("standard");
    await page.locator("#model").selectOption("builtin1001");
    assert.equal(await page.locator("#play").isDisabled(), true);
    assert.match(await page.locator("#processing-availability").innerText(), /not installed correctly/);
    assert.match(await page.locator("#processing-reason-detail").textContent(), /Install TensorRT/);
    await page.locator("#model").selectOption("custom-shaders");
    assert.equal(await page.locator("#play").isEnabled(), true);
    assert.match(await page.locator("#model-note").innerText(), /does not require an AI backend/);
    check("Per-selection admission permits shader-only slots without an installed AI backend");
    await page.locator("#anime4k").selectOption("hq_a");
    await page.locator("#anime4k-scale").selectOption("4");
    await page.locator("#processing-details summary").click();
    assert.match(await page.locator("#processing-stages").innerText(), /1280×720/);
    assert.match(await page.locator("#processing-stages").innerText(), /4×/);
    await page.locator("#language").click();
    assert.equal(await page.locator("#model").inputValue(), "custom-shaders");
    assert.equal(await page.locator("#anime4k-scale").inputValue(), "4");
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
    await page.screenshot({path: path.join(output, "processing-phone-uk.png"), fullPage: true});
    await page.locator("#language").click();
    await page.locator("#play").click();
    await waitPlaying();
    assert.equal(active.request.processing.anime4kScale, 4);
    assert.equal(active.request.source.kind, "catalogue");
    await openPlayerPanel(page, "information");
    assert.equal(await page.locator("#preparation").isVisible(), true);
    assert.equal(await page.locator("#preparation-progress").evaluate(node => node.value), 41);
    assert.match(await page.locator("#producer-metrics").innerText(), /Ready through 0:12 \/ 0:45/);
    assert.match(await page.locator("#active-processing").innerText(), /59\.94 FPS/);
    assert.match(await page.locator("#producer-metrics").innerText(), /Seekable 0:00/);
    await page.locator("#active-processing-details summary").click();
    assert.match(await page.locator("#active-processing-stages").innerText(), /5\/2/);
    await page.screenshot({path: path.join(output, "processing-player-phone.png"), fullPage: true});
    check("Immutable v2 request carries native selection, explicit finishing scale and live producer status");
    const acceptedId = active.id, acceptedPayload = JSON.stringify(active.request), count = attempts.length;
    await openPicture();
    await page.locator("#processing-family").selectOption("none");
    await page.locator("#anime4k").selectOption("");
    await page.reload();
    await waitPlaying();
    assert.equal(active.id, acceptedId);
    assert.equal(attempts.length, count);
    assert.equal(JSON.stringify(active.request), acceptedPayload);
    check("Browsing a different processing choice cannot rewrite the owned job on reload");
    await stop();
    installed = true;
    revision = "fixture-r2";
    await openPicture();
    await page.locator("#refresh-processing").click();
    await page.waitForFunction(() => !document.querySelector("#refresh-processing").disabled);
    await page.locator("#processing-family").selectOption("standard");
    await page.locator("#model").selectOption("rife:fixture");
    await page.locator("#processing-details summary").click();
    assert.match(await page.locator("#processing-stages").innerText(), /2\/1/);
    assert.match(await page.locator("#processing-stages").innerText(), /Before upscaling/);
    await page.locator("#model").selectOption("builtin1001");
    losePlay = true;
    await page.locator("#play").click();
    await page.locator("#retry-playback").waitFor();
    const lostId = active.id, lostRequest = JSON.stringify(active.request);
    revision = "fixture-r3";
    await page.reload();
    await waitPlaying();
    assert.equal(active.id, lostId);
    assert.equal(JSON.stringify(active.request), lostRequest);
    assert.equal(active.request.processing.selectionRevision, "fixture-r2");
    check("Lost-response recovery replays the exact definition revision despite a changed catalogue");
    failStop = true;
    await clickPlayer(page, "#stop");
    await page.locator("#player-status[data-key='stopFailed']").waitFor();
    assert.equal(await page.locator("#stop").isEnabled(), true);
    assert.equal(await page.locator("#play").isDisabled(), true);
    await stop();
    check("Failed Stop keeps the pipeline owner and a visible working retry");
    revision = "fixture-r4";
    await page.locator("#play").click();
    await page.locator("#player-status[data-key='selectionChanged']").waitFor();
    assert.equal(await page.locator("#screen").isVisible(), false);
    assert.equal(await page.locator("#retry-playback").isVisible(), false);
    await stop();
    await openPicture();
    await page.locator("#refresh-processing").click();
    await page.waitForFunction(() => !document.querySelector("#refresh-processing").disabled);
    check("A stale new selection reports a named error without unprocessed fallback");
    await page.locator("#processing-family").selectOption("none");
    await page.locator("#anime4k").selectOption("exp_thin_hq");
    await page.locator("#anime4k-scale").selectOption("1");
    await page.locator("#play").click();
    await waitPlaying();
    assert.deepEqual(active.request.processing, {family: "none", selectionId: "",
      selectionRevision: revision, backend: null, anime4kId: "exp_thin_hq", anime4kScale: 1});
    await stop();
    await page.locator("#anime4k").selectOption("");
    await page.locator("#processing-family").selectOption("standard");
    check("Standalone Anime4K keeps an explicit scale and current native definition revision");
    await page.locator(".back").click();
    await page.locator("#external > summary").click();
    assert.equal(await page.locator("#processing-panel").isVisible(), true);
    await page.locator("#external-url").fill("http://mikai.test/media/fixture.mp4");
    assert.equal(await page.locator("#direct-original").isDisabled(), true);
    hlsMedia = true;
    await page.evaluate(() => {
      window.__firstDirectFrame = null;
      document.querySelector("video").requestVideoFrameCallback((_time, frame) => {
        window.__firstDirectFrame = frame.mediaTime;
      });
    });
    await page.locator("#link-form button").click();
    await waitPlaying();
    assert.equal(await page.evaluate(() => hls.config.startPosition), 0);
    const firstDirectFrame = await page.evaluate(() => window.__firstDirectFrame);
    assert.ok(firstDirectFrame !== null && firstDirectFrame < 0.5,
      "A PC-processed direct EVENT stream must render its opening frames instead of skipping to the live edge");
    assert.equal(active.request.source.kind, "direct");
    assert.equal(active.request.processing.family, "standard");
    await stop();
    await page.locator("#processing-family").selectOption("none");
    await page.locator("#direct-original").check();
    await page.locator("#external-url").fill("http://mikai.test/media/hls/index.m3u8");
    const beforeOriginal = attempts.length;
    await page.locator("#link-form button").click();
    await waitPlaying();
    assert.equal(attempts.length, beforeOriginal);
    assert.equal(await page.evaluate(() => hls.config.startPosition), -1,
      "An explicit browser-original live link retains live-edge selection");
    await stop();
    check("Direct PC HLS starts with its opening frames; explicit browser-original live HLS keeps live-edge selection");
    await page.locator("#processing-family").selectOption("standard");
    assert.equal(await page.locator("#processing-backend").inputValue(), "tensorrt");
    backendId = "directml";
    await openPicture();
    await page.locator("#refresh-processing").click();
    await page.waitForFunction(() => !document.querySelector("#refresh-processing").disabled);
    assert.equal(await page.locator("#processing-backend").inputValue(), "tensorrt");
    assert.equal(await page.locator("#link-form button").isDisabled(), true);
    assert.match(await page.locator("#processing-availability").innerText(), /saved backend/);
    await page.locator("#processing-backend").selectOption("directml");
    assert.equal(await page.locator("#link-form button").isEnabled(), true);
    check("A refreshed inventory never silently substitutes a different native backend");
    await page.locator("#model").selectOption("conditional-shaders");
    await page.locator("#processing-details").evaluate(node => { node.open = true; });
    assert.equal(await page.locator("#link-form button").isEnabled(), true,
      "A source-dependent profile with a valid alternative must stay requestable");
    const blockedChain = page.locator("#processing-stages .processing-chain[data-available=\"false\"]");
    assert.equal(await blockedChain.count(), 1);
    assert.match(await blockedChain.innerText(), /DirectML runtime cannot pass Anime4K output/);
    assert.equal(await page.locator("#processing-stages .processing-chain[data-available=\"true\"]").count(), 1);
    await page.locator("#language").click();
    assert.match(await blockedChain.innerText(), /DirectML не може передати результат Anime4K/);
    rejectLeadingShader = true;
    await page.locator("#link-form button").click();
    await page.locator("#player-status[data-key=\"reasonShaderUpload\"]").waitFor();
    assert.match(await page.locator("#player-status").innerText(), /DirectML не може передати результат Anime4K/);
    assert.equal(await page.locator("#screen").isVisible(), false);
    await stop();
    rejectLeadingShader = false;
    await page.locator("#model").selectOption("custom-shaders");
    await page.locator("#anime4k").selectOption("hq_a");
    assert.equal(await page.locator("#link-form button").isEnabled(), true,
      "Shader-only and finishing Anime4K must remain requestable with DirectML selected");
    await page.locator("#language").click();
    check("DirectML rejects only the matched leading-shader AI branch, with English/Ukrainian reasons and valid alternatives retained");
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
    assert.deepEqual(errors, []);
    fs.writeFileSync(path.join(output, "results.json"), JSON.stringify({checks, pageErrors: errors}, null, 2));
  } catch (error) {
    await page.screenshot({path: path.join(output, "failure.png"), fullPage: true}).catch(() => {});
    fs.writeFileSync(path.join(output, "failure.json"), JSON.stringify({message: String(error), checks, errors}, null, 2));
    throw error;
  } finally {
    await browser.close();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
