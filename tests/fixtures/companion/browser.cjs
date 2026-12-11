"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const {chromium} = require("playwright-core");
const verifyPlaybackRestarts = require("./playback.cjs");
const verifyTvRemote = require("./tv.cjs");
const verifyPlaybackRecovery = require("./recovery.cjs");
const {verifyServedAssets, clickPlayer, openPlayerPanel, closePlayerDrawer, setPlaybackRate, verifyIntegratedPlayer} = require("./player.cjs");

const [origin, output, executablePath, upstream] = process.argv.slice(2);
const completed = [];
const check = message => { completed.push(message); console.log("PASS: " + message); };
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));

(async () => {
  const browser = await chromium.launch({executablePath, headless: true,
    args: ["--autoplay-policy=no-user-gesture-required"]});
  const context = await browser.newContext({viewport: {width: 820, height: 1180}, locale: "en-US"});
  const page = await context.newPage();
  const errors = [];
  const mediaResponses = [];
  const requestFailures = [];
  const playRequests = [];
  const playRoute = /\/api\/play(?:\?|$)/;
  page.on("request", request => {
    if (request.method() === "POST" && playRoute.test(request.url())) {
      playRequests.push(request.postDataJSON());
    }
  });
  const chooseCompatible = async target => {
    await target.waitForFunction(() => !document.querySelector("#processing-family").disabled);
    const external = target.locator("#external");
    const picture = target.locator("#picture-settings");
    const externalClosed = !await target.locator("#processing-panel").isVisible();
    if (externalClosed) await external.locator(":scope > summary").click();
    const pictureClosed = await picture.count() && !await picture.evaluate(node => node.open);
    if (pictureClosed) await picture.locator(":scope > summary").click();
    await target.locator("#processing-family").selectOption("none");
    await target.locator("#anime4k").selectOption("");
    if (pictureClosed) await picture.locator(":scope > summary").click();
    if (externalClosed) await external.locator(":scope > summary").click();
  };
  page.on("requestfailed", request => requestFailures.push({
    path: new URL(request.url()).pathname.split("/").pop(), error: request.failure()?.errorText}));
  let state;
  const cards = () => page.locator("#results a.card");
  const playing = async () => {
    await page.waitForFunction(() => {
      const video = document.querySelector("video");
      return video.currentTime > 0.25 && !video.paused && video.videoWidth > 0;
    }, null, {timeout: 45000});
    const before = await page.locator("video").evaluate(video => video.currentTime);
    await page.waitForFunction(position => {
      const video = document.querySelector("video");
      return video.currentTime > position + 0.25 && !video.paused && video.videoWidth > 0;
    }, before, {timeout: 10000});
  };
  const revoked = async url => {
    try { return (await context.request.get(url, {timeout: 5000})).status() >= 400; }
    catch { return true; }
  };
  const api = (route, params = {}) => context.request.get(
    new URL("api/" + route + "?" + new URLSearchParams(params), origin).href,
    {headers: {"X-Mikai-Companion": "1"}, timeout: 5000});
  await context.route("https://fixture.invalid/poster/**", route => {
    const number = Number(new URL(route.request().url()).pathname.split("/").pop().split(".")[0]);
    const hue = 205 + number * 28;
    return route.fulfill({contentType: "image/svg+xml", body:
      `<svg xmlns="http://www.w3.org/2000/svg" width="320" height="480" viewBox="0 0 320 480">
      <defs><linearGradient id="g" x2="1" y2="1"><stop stop-color="hsl(${hue} 45% 32%)"/>
      <stop offset="1" stop-color="hsl(${hue+65} 45% 14%)"/></linearGradient></defs>
      <path fill="url(#g)" d="M0 0h320v480H0z"/><circle cx="220" cy="130" r="68" fill="#fff" opacity=".18"/>
      <path d="m0 350 120-160 85 120 60-75 55 80v165H0" fill="#101222" opacity=".6"/>
      <text x="26" y="430" fill="#fff" opacity=".7" font-family="sans-serif" font-size="20">OFFLINE FIXTURE ${number+1}</text></svg>`});
  });
  page.on("pageerror", error => errors.push(error.message));
  page.on("response", async response => {
    const mediaPath = new URL(response.url()).pathname;
    if (/\.(?:m3u8|ts|mp4)$/.test(mediaPath)) {
      const record = {path: mediaPath.split("/").pop(), status: response.status()};
      if (mediaPath.endsWith(".m3u8")) record.manifest = await response.text().catch(() => "unavailable");
      mediaResponses.push(record);
    }
    if (response.url().includes("/api/state?") && response.ok()) {
      try { state = await response.json(); } catch { /* Navigation can abort a retired poll. */ }
    }
  });
  try {
    await verifyServedAssets(context, origin, output);
    check("Actual served HTML, JavaScript and CSS match the current source before browser interaction");
    await page.goto(origin);
    await page.evaluate(() => {
      window.__mediaErrors = [];
      const watch = () => {
        if (typeof hls !== "undefined" && hls && hls !== window.__watchedHls) {
          window.__watchedHls = hls;
          hls.on(Hls.Events.ERROR, (_event, error) => window.__mediaErrors.push({
            type: error.type, details: error.details, fatal: error.fatal,
            error: error.error?.message, reason: error.reason, status: error.response?.code}));
        }
      };
      setInterval(watch, 50);
    });
    await page.waitForFunction(() => document.querySelectorAll("#results a.card").length === 5);
    for (const [name, width, height] of [["desktop", 1440, 1000], ["ipad-12-9-portrait", 1024, 1366],
      ["ipad-12-9-landscape", 1366, 1024], ["ipad-split", 694, 1024], ["phone", 390, 844]]) {
      await page.setViewportSize({width, height});
      assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth + 1),
        "Catalogue overflows at " + width);
      await page.screenshot({path: path.join(output, "catalogue-" + name + ".png"), fullPage: true});
    }
    check("Catalogue fits desktop, phone and iPad 12.9-inch CSS viewports in portrait, landscape and split view");
    const capabilityResponse = await api("capabilities");
    assert.equal(capabilityResponse.status(), 200);
    const capabilities = await capabilityResponse.json();
    assert.equal(capabilities.schema, "mikai.companion.capabilities/1");
    assert.ok(typeof capabilities.revision === "string" && capabilities.revision.length > 0);
    assert.ok(capabilities.families.some(item => item.id === "none"));
    assert.ok(Array.isArray(capabilities.selections) && Array.isArray(capabilities.anime4k));
    assert.ok(capabilities.selections.every(item => typeof item.id === "string" &&
      typeof item.revision === "string" && Array.isArray(item.backends)));
    await chooseCompatible(page);
    assert.deepEqual(await page.locator("#processing-family option").evaluateAll(
      options => options.map(option => option.value)), capabilities.families.map(item => item.id));
    check("Processing choices come from the native capability catalogue with stable identities");
    await page.setViewportSize({width: 820, height: 1180});
    await page.locator("#next").click();
    await page.waitForFunction(() => document.querySelectorAll("#results a.card").length === 2);
    assert.match(page.url(), /page=2/);
    await page.locator("#previous").click();
    await page.waitForFunction(() => document.querySelectorAll("#results a.card").length === 5);
    check("Catalogue pagination updates route and restores the previous page");

    await page.locator("#query").fill("Dawn at Sea");
    await page.locator("#search-form button").click();
    await page.waitForFunction(() => document.querySelectorAll("#results a.card").length === 1);
    await cards().first().click();
    await page.locator("#title-content").waitFor();
    assert.equal(await page.locator("#title").innerText(), "Dawn at Sea");
    await page.locator("#release").selectOption("alternative");
    await page.locator("#episode").selectOption("2");
    await page.locator("#language").click();
    assert.equal(await page.locator("#play").innerText(), "Відтворити серію");
    assert.equal(await page.locator("#episode").inputValue(), "2");
    assert.equal(await page.locator("#release").inputValue(), "alternative");
    await page.screenshot({path: path.join(output, "title-uk.png"), fullPage: true});
    await page.locator("#language").click();
    await page.locator("#release").selectOption("dub");
    await page.locator("#episode").selectOption("1");
    if (!await page.locator("#episode-browser").evaluate(element => element.open))
      await page.locator("#episode-browser summary").click();
    await page.locator("#episode-grid [data-episode='2']").click();
    assert.equal(await page.locator("#episode").inputValue(), "2");
    await page.locator("#episode-grid [data-episode='1']").click();
    assert.equal(await page.locator("#autoplay-next").isChecked(), false);
    check("Release, episode grid and language changes preserve selections; auto-next defaults off");

    await page.locator("#play").click();
    await playing();
    assert.ok(state?.ready, "Backend must report ready media");
    assert.equal(state.finished, false, "Opening playback must precede completed encoding");
    assert.equal(state.producer?.processingComplete, false,
      "The producer remains active after the first playable segment");
    await openPlayerPanel(page, "information");
    assert.equal(await page.locator("#preparation").isVisible(), true,
      "Ongoing producer details remain available inside the playing frame");
    await closePlayerDrawer(page);
    assert.equal(await page.locator("#player-progress-toggle").isVisible(), true);
    assert.equal(await page.locator("#player-progress-toggle").getAttribute("data-state"), "processing",
      "Live processing remains discoverable in the player chrome with the details drawer closed");
    assert.ok((await page.locator("#player-live-status").innerText()).trim());
    assert.equal(playRequests[0].schema, "mikai.companion.play/2");
    assert.deepEqual(playRequests[0].processing, {family: "none", selectionId: "",
      selectionRevision: "", backend: null, anime4kId: "", anime4kScale: 1});
    const firstUrl = state.url;
    const manifest = await (await context.request.get(firstUrl)).text();
    assert.ok(!manifest.includes("#EXT-X-ENDLIST"), "First playback uses a growing HLS playlist");
    await setPlaybackRate(page, 1.25);
    assert.equal(await page.locator("video").evaluate(video => video.playbackRate), 1.25);
    await page.screenshot({path: path.join(output, "player-tablet.png"), fullPage: true});
    check("Actual HLS video starts while FFmpeg is still producing segments; playback speed works");

    await verifyPlaybackRestarts({page, context, origin, output, playRequests, check});
    await playing();
    await verifyIntegratedPlayer({page, context, origin, output, playRequests, check});

    await page.locator(".back").click();
    await cards().first().waitFor();
    assert.equal(await page.locator("#query").inputValue(), "Dawn at Sea");
    assert.equal(await page.locator("#watch-dock #screen").isVisible(), true);
    await playing();
    await cards().first().click();
    await page.locator("#title-content").waitFor();
    assert.equal(await page.locator("#screen").isVisible(), true);
    check("Back navigation preserves the search and keeps the active player available");

    await page.reload();
    await page.locator("#title-content").waitFor();
    // Restoring this tab must reconnect automatically, without submitting a
    // replacement job merely because metadata has not loaded yet.
    await playing();
    check("Reload retains ownership and can continue its own playback");

    const contender = await context.newPage();
    await contender.goto(origin + "#title/sample-0");
    await contender.locator("#title-content").waitFor();
    await chooseCompatible(contender);
    await contender.locator("#play").click();
    await contender.waitForFunction(() => document.querySelector("#player-status").dataset.error === "true");
    assert.match(await contender.locator("#player-status").innerText(), /already active|stream is active|busy/i);
    await contender.close();
    await playing();
    check("Another tab cannot replace an active session without its ownership token");

    await verifyPlaybackRestarts.importLocalSubtitles(page,
      "1\n00:00:00,000 --> 00:00:45,000\nfixture-subtitle-episode-one\n", "episode-one.srt");
    const beforeNext = state.url;
    assert.equal(await page.locator("video").evaluate(video => video.paused), false);
    await clickPlayer(page, "#next-episode");
    await page.waitForFunction(() => document.querySelector("#now-playing").textContent.includes("Episode 2"));
    await playing();
    assert.ok(await revoked(beforeNext), "Replacing the episode revokes its old media URL");
    assert.equal(await page.locator("video").evaluate(video => video.paused), false,
      "Replacing an actively playing episode must preserve playing intent");
    assert.equal(await page.locator("video").evaluate(video => Array.from(video.textTracks)
      .some(track => Array.from(track.cues || []).some(cue => cue.text.trim() === "fixture-subtitle-episode-one"))), false,
      "Changing episode must remove the previous episode's local captions");
    assert.equal(await page.locator("#previous-episode").isVisible(), true);
    assert.equal(await page.locator("#next-episode").isVisible(), false);
    await page.setViewportSize({width: 390, height: 844});
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth + 1),
      "Player layout overflows on phone");
    await page.screenshot({path: path.join(output, "player-phone.png"), fullPage: true});
    await clickPlayer(page, "#stop");
    assert.equal(await page.locator("#screen").isVisible(), false);
    check("Next/previous controls follow the active episode, revoke old media and fit a phone");

    // A rapid cancel must not orphan a play response that has not arrived yet.
    await page.locator("#play").click();
    await clickPlayer(page, "#stop");
    await page.locator("#play").click();
    await playing();
    await clickPlayer(page, "#stop");
    check("Stop during preparation followed immediately by Play completes without a stale job");

    // The PC accepts this job, but the browser never receives its receipt. A
    // reload must recover that exact preparation rather than creating a new one
    // or becoming locked out by the orphaned old job.
    const playAttempts = [];
    let resolveAccepted;
    let rejectAccepted;
    const accepted = new Promise((resolve, reject) => {
      resolveAccepted = resolve;
      rejectAccepted = reject;
    });
    const acceptanceTimeout = setTimeout(() => rejectAccepted(
      new Error("The injected lost-response playback was not accepted in time")), 20000);
    let dropAcceptedResponse = true;
    await page.route(playRoute, async route => {
      try {
        const payload = route.request().postDataJSON();
        assert.equal(payload.schema, "mikai.companion.play/2");
        const token = payload.requestId;
        const response = await route.fetch();
        const receipt = await response.json();
        playAttempts.push({token, payload, id: receipt.id, status: response.status()});
        if (dropAcceptedResponse) {
          dropAcceptedResponse = false;
          await route.abort("failed");
          clearTimeout(acceptanceTimeout);
          resolveAccepted({token, payload, id: receipt.id, status: response.status()});
        } else await route.fulfill({response});
      } catch (error) {
        clearTimeout(acceptanceTimeout);
        rejectAccepted(error);
      }
    });
    let lostReceipt;
    try {
      [, lostReceipt] = await Promise.all([page.locator("#play").click(), accepted]);
    } finally {
      clearTimeout(acceptanceTimeout);
    }
    assert.equal(lostReceipt.status, 202, "The server accepted the lost-response request");
    assert.match(lostReceipt.token || "", /^[a-f0-9]{32}$/, "Play declares a durable request ID before submission");
    assert.ok(lostReceipt.id === lostReceipt.token, "The accepted job belongs to the predeclared request ID");
    assert.equal((await api("state", {id: lostReceipt.id})).status(), 200,
      "The job exists on the PC despite the dropped browser response");
    await page.reload();
    await page.locator("#title-content").waitFor();
    await playing();
    assert.ok(playAttempts.every(attempt => attempt.status === 202 &&
      attempt.token === lostReceipt.token && attempt.id === lostReceipt.id),
      "Recovery must keep the original job identity without a conflicting or replacement job");
    const recoveredResponse = await api("state", {id: lostReceipt.id});
    assert.equal(recoveredResponse.status(), 200);
    const recovered = await recoveredResponse.json();
    assert.equal(recovered.ready, true, "The original accepted job is now the playable job");
    assert.ok(playAttempts.length >= 2, "Reload must actually replay the unacknowledged request");
    for (const attempt of playAttempts) assert.deepEqual(attempt.payload, lostReceipt.payload,
      "Recovery preserves the exact source, processing definition and request revision");
    await page.unroute(playRoute);
    check("Reload recovers the same server job after its accepted Play response is lost");

    // Fail the actual control request before it reaches the PC. A hidden player
    // is not proof of cancellation: the job and media must still exist until a
    // visible Retry stop succeeds against the real server.
    await page.route("**/api/stop?**", route => route.abort("failed"));
    await clickPlayer(page, "#stop");
    await page.locator("#player-status[data-key='stopFailed']").waitFor();
    assert.equal(await page.locator("#player-session").isVisible(), true);
    assert.equal(await page.locator("#screen").isVisible(), false);
    assert.equal(await page.locator("#stop").isVisible(), true);
    assert.equal(await page.locator("#stop").isEnabled(), true);
    assert.match(await page.locator("#stop").innerText(), /retry stop/i);
    assert.equal(await page.locator("#play").isDisabled(), true,
      "A failed Stop must remain actionable before another job is started");
    const stillActiveResponse = await api("state", {id: lostReceipt.id});
    assert.equal(stillActiveResponse.status(), 200,
      "The injected Stop failure really left the original server job active");
    const stillActive = await stillActiveResponse.json();
    assert.ok(stillActive.url === recovered.url, "The failed Stop did not revoke or replace the job");
    assert.equal((await context.request.get(stillActive.url, {timeout: 5000})).status(), 200,
      "Old media remains accessible until the server receives Stop");
    await page.screenshot({path: path.join(output, "stop-retry-phone.png"), fullPage: true});
    await page.unroute("**/api/stop?**");
    const confirmedStop = page.waitForResponse(response => {
      const url = new URL(response.url());
      return url.pathname.endsWith("/api/stop") &&
        url.searchParams.get("id") === lostReceipt.id && response.ok();
    });
    await clickPlayer(page, "#stop");
    await confirmedStop;
    await page.locator("#player-session").waitFor({state: "hidden"});
    assert.equal((await api("state", {id: lostReceipt.id})).status(), 404,
      "Successful retry retires the actual server job");
    assert.ok(await revoked(stillActive.url), "Successful Stop retry revokes the old media URL");
    assert.equal(await page.locator("#play").isEnabled(), true);
    check("Failed Stop remains visible and retryable; successful retry retires the real job and media");

    await verifyPlaybackRecovery({context,origin,output,upstream,chooseCompatible,check,revoked});

    await page.locator(".back").click();
    await cards().first().waitFor();
    await page.locator("#external > summary").click();
    await page.locator("#external-url").fill(upstream + "/fixture.mp4");
    assert.equal(await page.locator("#processing-panel").isVisible(), true);
    assert.equal(await page.locator("#direct-original").isChecked(), false);
    await page.locator("#link-form button").click();
    await playing();
    assert.equal(playRequests.at(-1).source.kind, "direct");
    assert.equal(await page.evaluate(() => typeof hls !== "undefined" && hls?.config.startPosition), 0,
      "A PC-processed direct EVENT stream must start from its beginning");
    assert.equal(playRequests.at(-1).source.url, upstream + "/fixture.mp4");
    assert.equal(await page.locator("#stop").isVisible(), true);
    assert.equal(await page.locator("#now-playing").innerText(), "Direct video");
    // The first tab retains the finished EVENT playlist while a browser-original
    // attachment in a second tab treats the same, ended playlist as seekable VOD.
    await page.waitForFunction(() => mediaFinished && !!mediaUrl, null, {timeout:45000});
    const originalHls = await context.newPage();
    try {
      const finishedPlaylist = await page.evaluate(() => mediaUrl);
      await originalHls.goto(origin);
      await chooseCompatible(originalHls);
      await originalHls.locator("#nav-open-link").click();
      await originalHls.locator("#direct-original").check();
      await originalHls.locator("#external-url").fill(finishedPlaylist);
      await originalHls.locator("#link-form button").click();
      await originalHls.waitForFunction(() => hls && video.readyState >= 2 && video.seekable.length);
      await originalHls.evaluate(async () => {
        video.pause();
        const seeked = new Promise(resolve => video.addEventListener("seeked", resolve, {once:true}));
        video.currentTime = 18;
        await seeked;
        playbackFailure("videoFailed");
      });
      await clickPlayer(originalHls, "#retry-playback");
      await originalHls.waitForFunction(() => hls && video.readyState >= 2 && video.paused &&
        !video.seeking && Math.abs(video.currentTime - 18) < .25);
      const liveCheckpoint = await originalHls.evaluate(() => {
        const level = hls.levels[hls.currentLevel >= 0 ? hls.currentLevel : hls.loadLevel];
        level.details.live = true;
        playbackFailure("videoFailed");
        return failedPlaybackCheckpoint().position;
      });
      assert.equal(liveCheckpoint,null,"A live HLS playlist must not offer a VOD retry position");
      await clickPlayer(originalHls, "#stop");
    } finally {
      await originalHls.close();
    }
    check("Browser-original HLS retry retains the paused VOD position and rejects live offsets");
    await openPlayerPanel(page, "information");
    assert.equal(await page.locator("#preparation").isVisible(), true);
    await closePlayerDrawer(page);
    await clickPlayer(page, "#stop");
    await page.locator("#player-session").waitFor({state: "hidden"});
    assert.equal(await page.locator("#screen").isVisible(), false);
    check("Direct links use the same PC pipeline and keep progress and Stop visible outside a title");

    const beforeOriginal = playRequests.length;
    await page.locator("#direct-original").check();
    await page.locator("#link-form button").click();
    await playing();
    assert.equal(playRequests.length, beforeOriginal,
      "Explicit browser-original playback does not start a PC job");
    assert.equal(await page.locator("#preparation").isVisible(), false);
    await page.evaluate(async () => {
      video.pause();
      const seeked = new Promise(resolve => video.addEventListener("seeked", resolve, {once:true}));
      video.currentTime = 18;
      await seeked;
      playbackFailure("videoFailed");
    });
    await clickPlayer(page, "#retry-playback");
    await page.waitForFunction(() => video.readyState >= 2 && !video.seeking && video.paused &&
      Math.abs(video.currentTime - 18) < .25);
    assert.equal(playRequests.length, beforeOriginal);
    await clickPlayer(page, "#stop");
    await page.locator("#player-session").waitFor({state: "hidden"});
    await page.locator("#external-url").fill(upstream + "/fixture.mp4?different-source=1");
    await page.locator("#link-form button").click();
    await playing();
    assert.ok(await page.evaluate(() => video.currentTime < 5));
    await clickPlayer(page, "#stop");
    await page.locator("#player-session").waitFor({state: "hidden"});
    check("Browser-original MP4 retry preserves a paused seekable playhead and scopes it to the original source");

    const earlyFailure = /fixture\.mp4\?early-failure=1$/;
    await page.route(earlyFailure, route => route.abort("failed"));
    await page.locator("#external-url").fill(upstream + "/fixture.mp4?early-failure=1");
    await page.locator("#link-form button").click();
    await page.locator("#retry-playback").waitFor({state:"visible"});
    assert.equal(await page.evaluate(() => video.readyState),0);
    assert.equal(await page.evaluate(() => failedPlaybackCheckpoint().position),null);
    await page.unroute(earlyFailure);
    await clickPlayer(page, "#retry-playback");
    await playing();
    assert.ok(await page.evaluate(() => video.currentTime < 5));
    await clickPlayer(page, "#stop");
    await page.locator("#player-session").waitFor({state:"hidden"});
    check("Browser-original Retry starts normally after an error before metadata");

    let failTitle = true;
    await page.route("**/api/title?**", async route => {
      if (failTitle) {
        failTitle = false;
        await route.fulfill({status: 503, contentType: "application/json",
          body: JSON.stringify({error: "catalogueFailed"})});
      } else await route.continue();
    });
    await page.evaluate(() => { location.hash = "#title/sample-1"; });
    await page.locator("#retry-title").waitFor();
    await page.locator("#retry-title").click();
    await page.locator("#title-content").waitFor();
    assert.equal(await page.locator("#title").innerText(), "Circuit Garden");
    await page.unroute("**/api/title?**");
    check("A title request failure has a working retry");

    await page.locator(".back").click();
    await page.locator("#query").fill("no-such-fixture-title");
    await page.locator("#search-form button").click();
    await page.waitForFunction(() => document.querySelector("#catalogue-status").textContent.includes("No titles"));
    assert.equal(await cards().count(), 0);
    await page.locator("#query").fill("https://mikai.me/anime/sample-6");
    await page.locator("#search-form button").click();
    await page.locator("#title-content").waitFor();
    assert.equal(await page.locator("#play-form").isVisible(), false);
    assert.match(await page.locator("#availability").innerText(), /licensed/i);
    check("Empty search, pasted title links and licensed/unavailable episodes have honest states");

    await verifyTvRemote(browser, origin, output, upstream);

    const reportFile = path.join(output, "session.json");
    const generation = JSON.parse(fs.readFileSync(reportFile)).generation;
    fs.writeFileSync(path.join(output, "command"), "restart");
    let next;
    for (let tries = 0; tries < 100; ++tries) {
      await delay(50);
      next = JSON.parse(fs.readFileSync(reportFile));
      if (next.generation > generation && next.url) break;
    }
    assert.ok(next.generation > generation);
    assert.ok(await revoked(origin), "Old control route remains revoked");
    await page.goto(next.url);
    await page.waitForFunction(() => document.querySelectorAll("#results a.card").length === 5);
    assert.deepEqual(errors, []);
    check("Desktop stop/restart revokes the old origin and the new session works");
    fs.writeFileSync(path.join(output, "results.json"), JSON.stringify({checks: completed, pageErrors: errors}, null, 2));
  } catch (error) {
    const fullscreen = await page.evaluate(() => !!document.fullscreenElement ||
      document.querySelector("#player-frame")?.classList.contains("is-immersive")).catch(() => false);
    await page.screenshot({path: path.join(output, "failure.png"), fullPage: !fullscreen}).catch(() => {});
    fs.writeFileSync(path.join(output, "failure.json"), JSON.stringify({
      checks: completed, pageErrors: errors, message: String(error), mediaResponses, requestFailures,
      media: await page.evaluate(() => {
        const v = document.querySelector("video");
        return {currentTime: v.currentTime, duration: v.duration, paused: v.paused, ended: v.ended,
          readyState: v.readyState, networkState: v.networkState,
          error: v.error && {code: v.error.code, message: v.error.message},
          nativeHls: v.canPlayType("application/vnd.apple.mpegurl"),
          buffered: Array.from({length: v.buffered.length}, (_,i) => [v.buffered.start(i),v.buffered.end(i)]),
          hlsErrors: window.__mediaErrors};
      }).catch(() => null),
      presentation: await page.evaluate(() => {
        const frame = document.querySelector("#player-frame"), menu = document.querySelector(".player-menu");
        return {fullscreen: document.fullscreenElement?.id, immersive: frame?.classList.contains("is-immersive"),
          viewport: {width: innerWidth, height: innerHeight}, frame: frame?.getBoundingClientRect().toJSON(),
          client: frame && {width: frame.clientWidth, height: frame.clientHeight},
          drawer: menu?.getBoundingClientRect().toJSON(), panel: frame?.dataset.panel,
          controls: frame?.dataset.controlsVisible, focus: document.activeElement?.id};
      }).catch(() => null),
      statuses: await page.locator("[role=status]").allTextContents().catch(() => []),
    }, null, 2));
    throw error;
  } finally {
    await browser.close();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
