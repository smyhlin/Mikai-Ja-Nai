"use strict";

const assert = require("node:assert/strict");
const {webcrypto} = require("node:crypto");
const {readFileSync} = require("node:fs");
const path = require("node:path");
const test = require("node:test");
const vm = require("node:vm");

const app = readFileSync(path.join(__dirname, "../../../src/app/companion/app.js"), "utf8");
const bootstrap = app.indexOf('el("search-form").addEventListener');
assert.ok(bootstrap > 0, "The fixture must load the application before DOM event registration");
const code = new vm.Script(app.slice(0, bootstrap), {filename: "app.js"});
const originalId = "1".repeat(32);
const progressKey = "mikai-progress:fixture/dub/1";
const response = (body, status = 200) => ({status, ok: status < 300, json: async () => body});
const deferred = () => {
  let resolve;
  const promise = new Promise(done => { resolve = done; });
  return {promise, resolve};
};

function fixture(onProgress, {unknownDuration = false} = {}) {
  const requests = [], elements = new Map(), local = new Map([[progressKey, "40"]]);
  const session = new Map();
  const storage = values => ({getItem: key => values.get(key) ?? null,
    setItem: (key, value) => values.set(key, value), removeItem: key => values.delete(key)});
  const element = id => {
    if (!elements.has(id)) elements.set(id, {dataset: {}, value: "", textContent: "", hidden: false});
    return elements.get(id);
  };
  element("autoplay-next").checked = true;
  element("video-encoder").value = "auto";
  const media = element("video");
  let currentTime = 96;
  Object.assign(media, {currentSrc: "http://fixture/stream.m3u8", duration: 96,
    ended: true, paused: true, seeking: false, readyState: 2,
    seekable: {length:1, start:() => 0, end:() => 96},
    play() { this.ended = this.paused = false; return Promise.resolve(); },
    pause() {}, removeAttribute() {}, load() {}});
  Object.defineProperty(media, "currentTime", {
    get: () => currentTime,
    set(value) { currentTime = value; media.ended = false; }
  });
  const pc = {id: originalId, watched: [], offsets: {1: 40}, applied: 0};
  const context = vm.createContext({
    document: {getElementById: element}, navigator: {language: "en"},
    window: {crypto: webcrypto}, location: {pathname: "/fixture/"},
    sessionStorage: storage(session), localStorage: storage(local),
    URL, URLSearchParams, AbortController, DOMException, TypeError, setTimeout, clearTimeout,
    async fetch(relative, options) {
      const url = new URL(relative, "http://fixture/");
      assert.equal(options.method, "POST");
      if (url.pathname === "/api/play") {
        const payload = JSON.parse(options.body);
        requests.push({kind: "play", payload});
        if (payload.previous !== pc.id) return response({error: "sessionEnded"}, 404);
        pc.id = payload.requestId;
        return response({id: pc.id}, 202);
      }
      assert.equal(url.pathname, "/api/progress");
      const payload = Object.fromEntries(url.searchParams);
      requests.push({kind: "progress", payload});
      const apply = () => {
        if (pc.id !== payload.id) return response({error: "sessionEnded"}, 404);
        if (!pc.watched.includes("1")) {
          pc.watched.push("1");
          delete pc.offsets["1"];
          ++pc.applied;
        }
        return response({episode: "1", history: {watched: [...pc.watched], offsets: {...pc.offsets}}});
      };
      return onProgress(requests.filter(row => row.kind === "progress").length, apply, options.signal);
    }
  });
  code.runInContext(context);
  const run = source => vm.runInContext(source, context);
  run(`
    setPlayerSize = clearExternalSubtitles = clearPlaybackRecovery = setPreparing =
      placeSession = updatePreparation = watchReceipt = renderRecent = () => {};
    playing = {ref:"fixture", release:"dub", episode:"1", height:"1080", startSeconds:${unknownDuration ? 0 : 24},
      episodes:[{number:"1"}, {number:"2"}, {number:"3"}], processing:{family:"none"},
      streamEncoding:{}, source:{kind:"catalogue", ref:"fixture", release:"dub", episode:"1", height:1080}};
    rememberReceipt({id:"${originalId}", selection:playing, pending:false});
    pollController = new AbortController();
    mediaUrl = video.currentSrc;
    mediaFinished = true;
    ${unknownDuration ? "producerState = {sourceDurationSeconds:null, producedUntilSeconds:96, processingComplete:true};" : ""}
  `);
  return {requests, pc, run, resume: () => local.get(progressKey),
    finish: () => run("finishEpisode()"), drain: () => run("commandQueue"),
    status: () => element("player-status").textContent};
}

for (const lostResponse of [false, true]) {
  test(lostResponse ? "lost completion reply replays before autoplay" : "transient completion failure retries before autoplay", async () => {
    const retryEntered = deferred(), allowRetry = deferred();
    const web = fixture(async (attempt, apply) => {
      if (attempt === 1) {
        if (!lostResponse) throw new TypeError("request did not reach the PC");
        // The PC accepted the write and headers arrived before the body was lost.
        const written = apply();
        return {...written, json: async () => { throw new TypeError("response body lost"); }};
      }
      retryEntered.resolve();
      await allowRetry.promise;
      return apply();
    });
    const completion = web.finish();
    await retryEntered.promise;
    assert.equal(web.pc.id, originalId, "autoplay must not retire the only writable receipt");
    assert.equal(web.resume(), "40", "the resume point remains until acknowledgement");
    assert.deepEqual(web.pc.watched, lostResponse ? ["1"] : []);
    await web.finish(); // duplicate ended event while the request is pending
    allowRetry.resolve();
    await completion;
    await web.drain();
    assert.deepEqual(web.requests.map(row => row.kind), ["progress", "progress", "play"]);
    assert.deepEqual(web.requests[0].payload, {id: originalId, position: "120.000", finished: "1", reset: "0"});
    assert.deepEqual(web.requests[1].payload, web.requests[0].payload);
    assert.equal(web.requests[2].payload.previous, originalId);
    assert.equal(web.requests[2].payload.source.episode, "2");
    assert.equal(web.pc.applied, 1);
    assert.deepEqual(web.pc.watched, ["1"]);
    assert.equal(web.pc.offsets["1"], undefined);
    assert.equal(web.resume(), "0");
  });
}

test("a finalized unknown-duration episode advances once after its endpoint is acknowledged", async () => {
  const web = fixture((_attempt, apply) => apply(), {unknownDuration:true});
  await Promise.all([web.finish(), web.finish()]);
  await web.drain();
  assert.deepEqual(web.requests.map(row => row.kind), ["progress", "play"]);
  assert.equal(web.requests[0].payload.position, "96.000");
  assert.equal(web.requests[1].payload.previous, originalId);
  assert.equal(web.requests[1].payload.source.episode, "2");
  assert.deepEqual(web.pc.watched, ["1"]);
  assert.equal(web.resume(), "0");
});

for (const {name, seek, play, endAgain} of [
  {name:"a buffered rewind and resume cancels delayed autoplay on the same attachment", seek:true, play:true},
  {name:"a buffered seek cancels pending autoplay even if the video ends again before the reply", seek:true, endAgain:true},
  {name:"resuming without a seek cancels pending autoplay even if the video ends again before the reply", play:true, endAgain:true}
]) {
  test(name, async () => {
    const accepted = deferred(), deliver = deferred();
    const web = fixture(async (_attempt, apply) => {
      const reply = apply();
      accepted.resolve();
      await deliver.promise;
      return reply;
    });
    const attachment = web.run("mediaAttachment"), version = web.run("playbackVersion");
    const completion = web.finish();
    await accepted.promise;
    if (seek) {
      assert.equal(web.run("seekTo(absolutePosition() - 10)"), true);
      assert.equal(web.run("video.currentTime"), 86);
    }
    if (play) {
      web.run("setPlaybackIntent(true)");
      assert.equal(web.run("video.paused || video.ended"), false);
    }
    if (endAgain) {
      web.run("video.currentTime = 96; video.paused = video.ended = true;");
      await web.finish();
    }
    assert.equal(web.run("playbackVersion"), version);
    assert.equal(web.run("mediaAttachment"), attachment);
    assert.equal(web.run("ownedReceipt.id"), originalId);
    deliver.resolve();
    await completion;
    await web.drain();
    assert.deepEqual(web.requests.map(row => row.kind), ["progress"]);
    assert.equal(web.pc.applied, 1);
    assert.equal(web.run('histories.get("fixture").watched.includes("1")'), true);
    assert.equal(web.resume(), "0");
    assert.equal(web.status(), "");
  });
}

test("an exhausted retry leaves a visible warning, the resume point and the old receipt", async () => {
  const web = fixture(() => response({error: "busy"}, 503));
  await web.finish();
  await web.finish();
  await web.drain();
  assert.deepEqual(web.requests.map(row => row.kind), ["progress", "progress"]);
  assert.match(web.status(), /could not confirm it was marked watched on your PC/);
  assert.equal(web.resume(), "40");
  assert.equal(web.pc.id, originalId);
});

test("a server-revoked generation is not retried and does not clear the resume point", async () => {
  const web = fixture((_attempt, apply) => apply());
  web.pc.id = "2".repeat(32);
  await web.finish();
  await web.drain();
  assert.deepEqual(web.requests.map(row => row.kind), ["progress"]);
  assert.deepEqual(web.pc.watched, []);
  assert.match(web.status(), /could not confirm it was marked watched on your PC/);
  assert.equal(web.resume(), "40");
});

test("a late completion reply cannot update a manually replaced attachment", async () => {
  const accepted = deferred(), deliver = deferred();
  let signal;
  const web = fixture(async (_attempt, apply, requestSignal) => {
    signal = requestSignal;
    const reply = apply();
    accepted.resolve();
    await deliver.promise;
    return reply;
  });
  const completion = web.finish();
  await accepted.promise;
  web.run('startEpisode({...playing, episode:"3", source:{...playing.source, episode:"3"}, startSeconds:0})');
  assert.equal(signal.aborted, true);
  deliver.resolve();
  await completion;
  await web.drain();
  assert.deepEqual(web.requests.map(row => row.kind), ["progress", "play"]);
  assert.equal(web.requests[1].payload.source.episode, "3");
  assert.equal(web.run('histories.has("fixture")'), false);
  assert.equal(web.status(), "");
});

const chrome = process.env.MIKAI_COMPANION_TEST_CHROME;
test("an uncached history page reconciles a delayed snapshot and still retries a failed request", {
  skip: !chrome && "Set MIKAI_COMPANION_TEST_CHROME to run Chromium"
}, async () => {
  const {chromium} = require("../../../build/browser-driver/node_modules/playwright-core");
  const browser = await chromium.launch({executablePath:chrome, headless:true, args:["--no-sandbox"]});
  const releaseSnapshot = deferred();
  try {
    const page = await browser.newPage({locale:"en-GB"});
    page.setDefaultTimeout(5000);
    const errors = [];
    page.on("pageerror", error => errors.push(error.message));
    const url = "http://127.0.0.1/fixture/";
    const assets = path.join(__dirname, "../../../src/app/companion");
    const stale = {ref:"fixture", title:"Completed title",
      history:{current:"1", watched:[], offsets:{1:40}, durations:{1:96}}};
    const completed = {current:"1", watched:["1"], offsets:{}, durations:{}};
    const snapshot = (page, entries, recent = []) => ({page,pages:3,entries,recent});
    const historyRequests = [];
    await page.route(url + "**", async route => {
      const request = new URL(route.request().url());
      const leaf = request.pathname.slice("/fixture/".length);
      if (["", "app.css", "app.js", "hls.js", "tv-remote.js"].includes(leaf)) {
        await route.fulfill({path:path.join(assets, leaf || "index.html")});
      } else if (leaf === "api/history") {
        const number = Number(request.searchParams.get("page"));
        historyRequests.push(number);
        if (number === 1) await route.fulfill({json:snapshot(1, [stale])});
        else if (number === 2) {
          await releaseSnapshot.promise;
          await route.fulfill({json:snapshot(2, [stale, {ref:"earlier", title:"Earlier title"}], [stale])});
        } else if (historyRequests.filter(value => value === 3).length === 1) {
          await route.fulfill({status:503, json:{error:"busy"}});
        } else await route.fulfill({json:snapshot(3, [{ref:"retried",title:"Recovered title"}])});
      } else if (leaf === "api/progress" && route.request().method() === "POST" &&
          request.searchParams.get("finished") === "1" && request.searchParams.get("id") === originalId) {
        await route.fulfill({json:{episode:"1", history:completed}});
      } else if (leaf === "api/capabilities") await route.fulfill({json:{}});
      else await route.fulfill({status:404, json:{error:"invalidRequest"}});
    });
    await page.goto(url + "#library?tab=history");
    const section = page.locator("#library-section");
    await section.getByRole("button", {name:"Mark as watched",exact:true}).waitFor();
    await page.evaluate(id => {
      playing = {ref:"fixture", release:"dub", episode:"1", startSeconds:0, episodes:[{number:"1"}]};
      rememberReceipt({id, selection:playing, pending:false});
      el("autoplay-next").checked = false;
      mediaUrl = new URL("fixture.m3u8", location.href).href;
      mediaFinished = true;
      Object.defineProperties(video, {currentSrc:{value:mediaUrl}, currentTime:{value:96}, ended:{value:true}});
    }, originalId);
    await Promise.all([
      page.waitForRequest(request => new URL(request.url()).searchParams.get("page") === "2"),
      section.locator('a[href="#library?tab=history&page=2"]').first().click()
    ]);
    await page.evaluate(() => video.dispatchEvent(new Event("ended")));
    await page.waitForFunction(() => histories.get("fixture")?.watched?.includes("1"));
    releaseSnapshot.resolve();
    await section.getByText("Earlier title", {exact:true}).waitFor();
    const completedCard = section.locator(".history-card").filter({hasText:"Completed title"});
    assert.equal(await completedCard.getByRole("button", {name:"Mark as unwatched",exact:true}).isVisible(), true);
    assert.equal(await completedCard.locator("progress").count(), 0);
    assert.equal(await section.getByText("This section could not be loaded.").count(), 0);

    await section.locator('a[href="#library?tab=history&page=3"]').first().click();
    await section.getByRole("heading", {name:"This section could not be loaded.",exact:true}).waitFor();
    await section.getByRole("button", {name:"Try again",exact:true}).click();
    await section.getByText("Recovered title", {exact:true}).waitFor();
    assert.equal(await section.getByRole("button", {name:"Try again",exact:true}).count(), 0);
    assert.equal(historyRequests.filter(value => value === 3).length, 2);
    assert.deepEqual(errors, []);
  } finally {
    releaseSnapshot.resolve();
    await browser.close();
  }
});
