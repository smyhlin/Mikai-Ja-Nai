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

function fixture(onProgress) {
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
  Object.assign(element("video"), {currentSrc: "http://fixture/stream.m3u8", currentTime: 96,
    ended: true, pause() {}, removeAttribute() {}, load() {}});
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
    playing = {ref:"fixture", release:"dub", episode:"1", height:"1080", startSeconds:24,
      episodes:[{number:"1"}, {number:"2"}, {number:"3"}], processing:{family:"none"},
      streamEncoding:{}, source:{kind:"catalogue", ref:"fixture", release:"dub", episode:"1", height:1080}};
    rememberReceipt({id:"${originalId}", selection:playing, pending:false});
    pollController = new AbortController();
    mediaUrl = video.currentSrc;
    mediaFinished = true;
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
