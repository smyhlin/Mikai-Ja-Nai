"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs"), path = require("node:path"), {spawnSync} = require("node:child_process");
const root = path.resolve(__dirname, "../../..");
const {chromium} = require(path.join(root, "build/browser-driver/node_modules/playwright-core"));
const {verifyServedAssets, clickPlayer} = require("./player.cjs");
const [reportPath, controlPath, output, upstream, executablePath] = process.argv.slice(2);
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));
const rows = [], pageErrors = [];
let browser, context, page, activeId = "", origin;
const read = () => JSON.parse(fs.readFileSync(reportPath, "utf8"));
async function command(name) {
  const prior = read().generation;
  fs.writeFileSync(controlPath + ".tmp", name);
  fs.renameSync(controlPath + ".tmp", controlPath);
  const deadline = Date.now() + 12000;
  while (Date.now() < deadline) {
    const state = read();
    if (state.generation > prior) return state.nativeTransition;
    await delay(50);
  }
  throw new Error("Local native transition command did not return: " + name);
}
async function waitNative(predicate, name, timeout = 45000) {
  const deadline = Date.now() + timeout;
  let latest;
  while (Date.now() < deadline) {
    latest = await command("native-state");
    fs.writeFileSync(path.join(output, "latest-native.json"), JSON.stringify(latest, null, 2));
    if (latest.error) throw new Error(name + ": " + latest.error);
    if (predicate(latest)) return latest;
    await delay(200);
  }
  throw new Error(name + " timed out: " + JSON.stringify(latest));
}
function ownedProcesses() {
  const table = new Map(), fixture = read().fixturePid;
  for (const item of fs.readdirSync("/proc")) if (/^\d+$/.test(item)) {
    try {
      const data = fs.readFileSync("/proc/" + item + "/stat", "utf8");
      const f = data.slice(data.lastIndexOf(")") + 2).split(/\s+/);
      table.set(+item, {pid:+item, parent:+f[1], group:+f[2], state:f[0], start:f[19]});
    } catch {}
  }
  const owned = new Set([fixture]);
  let changed;
  do { changed = false; for (const row of table.values()) if (owned.has(row.parent) && !owned.has(row.pid)) {
    owned.add(row.pid); changed = true;
  }} while (changed);
  return [...owned].map(id => table.get(id)).filter(Boolean).map(row=>{
    let role=row.pid===fixture?"fixture":"descendant";
    try {
      if (fs.readFileSync("/proc/"+row.pid+"/cmdline","utf8").split("\0").includes("--mikai-internal-hls-encoder")) role="encoder";
    } catch {}
    return {...row,role};
  });
}
function gpuMemory() {
  const owned = new Set(ownedProcesses().map(row => row.pid));
  const result = spawnSync("nvidia-smi", ["--query-compute-apps=pid,used_memory", "--format=csv,noheader,nounits"],
    {encoding:"utf8", timeout:5000});
  return (result.stdout || "").trim().split("\n").map(line => line.split(",").map(x => x.trim()))
    .filter(row => owned.has(+row[0])).map(row => ({pid:+row[0], usedMiB:Number(row[1])}));
}
async function snapshot(name, additional = {}) {
  const result = {name, native:await command("native-state"), processes:ownedProcesses(), gpuMemory:gpuMemory(), ...additional};
  rows.push(result);
  fs.writeFileSync(path.join(output, "steps.json"), JSON.stringify(rows, null, 2));
  console.log("NATIVE TRANSITION: " + name);
  return result;
}
async function request(route, options={}) {
  return context.request.get(new URL(route, origin).href, {headers:{"X-Mikai-Companion":"1"},timeout:10000,...options});
}
async function nativeMedia(url, label) {
  const response = await context.request.get(url, {timeout:10000});
  assert.equal(response.status(),200);
  const body = await response.text();
  assert.ok(body.startsWith("#EXTM3U"));
  assert.ok(!body.includes("#EXT-X-ENDLIST"), "The owned producer must still be live");
  const names = body.split(/\r?\n/).filter(line => line && !line.startsWith("#")).slice(0,2);
  assert.ok(names.length);
  const pieces=[];
  for (const name of names) {
    const segment = await context.request.get(new URL(name,url).href,{timeout:10000});
    assert.equal(segment.status(),200); pieces.push(await segment.body());
  }
  const file=path.join(output,label+".ts");
  fs.writeFileSync(file,Buffer.concat(pieces));
  fs.writeFileSync(path.join(output,label+".m3u8"),body);
  const probe=spawnSync("ffprobe",["-v","error","-show_streams","-of","json",file],{encoding:"utf8",timeout:15000});
  assert.equal(probe.status,0,probe.stderr);
  const streams=JSON.parse(probe.stdout).streams;
  const video=streams.find(s=>s.codec_type==="video"), audio=streams.find(s=>s.codec_type==="audio");
  assert.equal(video.codec_name,"h264"); assert.equal(video.width,1280);assert.equal(video.height,960);
  assert.equal(audio.codec_name,"aac");
  return {video,audio};
}
async function revoked(url) {
  try { return (await context.request.get(url,{timeout:2000})).status() !== 200; } catch { return true; }
}
async function startWeb() {
  page = await context.newPage();
  page.on("pageerror", error=>pageErrors.push(error.message));
  await page.goto(origin,{waitUntil:"domcontentloaded"});
  await page.locator("#external").evaluate(node=>{node.open=true});
  await page.locator("#picture-settings").evaluate(node=>{node.open=true});
  const capabilityResponse=await request("api/capabilities");
  assert.equal(capabilityResponse.status(),200);
  const capabilities=await capabilityResponse.json(), selection=capabilities.defaultSelection;
  assert.equal(selection.family,"standard");
  assert.equal(selection.selectionId,"builtin1002");
  assert.equal(selection.backend,"tensorrt");
  assert.equal(selection.anime4kId,"");
  assert.equal(selection.anime4kScale,1);
  assert.equal(selection.selectionRevision,capabilities.revision);
  const offered=capabilities.selections.find(row=>row.family===selection.family&&row.id===selection.selectionId);
  assert.equal(offered.backends.find(row=>row.id===selection.backend).status,"selectable");
  // Exercise the actual fresh-session default. Do not repair the UI by selecting
  // the expected values: a wrong default must fail before it starts a producer.
  await page.waitForFunction(expected=>!document.querySelector("#processing-family").disabled&&
    document.querySelector("#processing-family").value===expected.family&&
    document.querySelector("#model").value===expected.selectionId&&
    document.querySelector("#processing-backend").value===expected.backend&&
    document.querySelector("#anime4k").value===expected.anime4kId,selection);
  await page.locator("#external-url").fill(upstream+"/fixture.mp4?case=native-transition");
  const responsePromise=page.waitForResponse(r=>r.request().method()==="POST"&&new URL(r.url()).pathname.endsWith("/api/play"));
  await page.locator("#link-form button").click();
  const response=await responsePromise;
  assert.equal(response.status(),202,await response.text());
  activeId=(await response.json()).id;
  const deadline=Date.now()+60000;
  let state;
  while(Date.now()<deadline) {
    const r=await request("api/state?id="+activeId); assert.equal(r.status(),200);
    state=await r.json();
    fs.writeFileSync(path.join(output,"latest-web.json"),JSON.stringify(state,null,2));
    if(state.error) throw new Error("Web native error: "+state.errorKey+" "+state.error);
    const media=await page.locator("video").evaluate(v=>({w:v.videoWidth,h:v.videoHeight,t:v.currentTime,
      paused:v.paused,error:v.error&&v.error.message,frames:v.getVideoPlaybackQuality?.().totalVideoFrames||0}));
    if(state.ready&&media.w===1280&&media.h===960&&media.t>.2&&media.frames>1) {
      assert.deepEqual(state.requestedProcessing,selection);
      assert.equal(state.effectiveProcessing.selectionId,selection.selectionId);
      assert.equal(state.effectiveProcessing.nativeProcessingConfirmed,true);
      assert.ok(state.effectiveProcessing.nativeObservations.some(row=>row.slot===1002&&row.backend==="TensorRT"));
      assert.equal(state.effectiveProcessing.videoEncoder,"h264_nvenc");
      assert.equal(state.finished,false); assert.equal(state.producer.processingComplete,false);
      await nativeMedia(state.url,"web-"+rows.length);
      return {state,media,defaultSelection:selection};
    }
    await delay(150);
  }
  throw new Error("Web did not render processed frames: "+JSON.stringify(state));
}
async function stopWeb(url) {
  await clickPlayer(page,"#stop");
  await page.locator("#player-session").waitFor({state:"hidden",timeout:10000});
  assert.equal((await request("api/state?id="+activeId)).status(),404);
  assert.ok(await revoked(url));
  activeId="";
  await page.close();
}
(async()=>{
  fs.mkdirSync(output,{recursive:true});
  origin=read().url;
  const browserTmp=process.env.MIKAI_FIXTURE_BROWSER_TMPDIR;
  assert.ok(browserTmp && path.isAbsolute(browserTmp), "The wrapper must own a short browser temporary directory");
  const tmpInfo=fs.lstatSync(browserTmp);
  assert.ok(tmpInfo.isDirectory() && !tmpInfo.isSymbolicLink() && tmpInfo.uid===process.getuid() && !(tmpInfo.mode & 0o077));
  browser=await chromium.launch({executablePath,headless:true,
    env:{...process.env,TMPDIR:browserTmp,TMP:browserTmp,TEMP:browserTmp},
    args:["--autoplay-policy=no-user-gesture-required"]});
  context=await browser.newContext({viewport:{width:1280,height:960},locale:"en-US"});
  await context.route("https://fixture.invalid/poster/**",route=>route.fulfill({contentType:"image/svg+xml",
    body:'<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32"></svg>'}));
  await verifyServedAssets(context,origin,output);
  await snapshot("initial-native-idle");
  await command("native-desktop-start");
  await waitNative(s=>s.desktopSourceReady&&s.desktopPosition>.2,"actual desktop source");
  await command("native-desktop-process");
  const desktop=await waitNative(s=>s.desktopPreset==="builtin1002"&&s.desktopBackendObserved&&s.desktopBackend==="tensorrt"&&s.desktopOutputWidth===1280&&
    s.desktopOutputHeight===960&&s.desktopDecoder==="nvdec"&&s.desktopPosition>.2,"actual desktop native output");
  await delay(900);
  const advanced=await command("native-state");
  assert.ok(advanced.desktopPosition>desktop.desktopPosition+.2,"Actual desktop playhead must advance");
  await snapshot("desktop-native-active");
  await command("native-direct-start");
  const direct=await waitNative(s=>s.directUrl&&s.directPending,"direct progressive producer");
  const directUrl=direct.directUrl, directMedia=new URL("media.m3u8",directUrl).href;
  await nativeMedia(directMedia,"direct-first");
  await snapshot("direct-native-prefix-ready");
  const first=await startWeb();
  const overlap=await snapshot("desktop-direct-web-native-overlap",first);
  assert.equal(overlap.native.directPending,true);
  assert.equal(overlap.native.desktopBackendObserved,true);
  const stats=await (await context.request.get(upstream+"/__fixture/stats")).json();
  assert.equal(stats.suffixReleased,false);
  assert.ok(stats.uniqueBytesServed<stats.totalBytes);
  await command("native-direct-stop");
  await waitNative(s=>!s.directPending&&s.directCanStart,"direct process retirement",15000);
  assert.ok(await revoked(directMedia));
  assert.equal((await request("api/state?id="+activeId)).status(),200);
  assert.equal((await context.request.get(first.state.url)).status(),200);
  assert.equal(ownedProcesses().filter(row=>row.role==="encoder").length,1,"Only Web's confirmed producer should remain");
  await snapshot("direct-stop-web-survives");
  await command("native-desktop-pause");
  await command("native-direct-start");
  const again=await waitNative(s=>s.directUrl&&s.directUrl!==directUrl&&s.directPending,"direct restart beside Web");
  await nativeMedia(new URL("media.m3u8",again.directUrl).href,"direct-second");
  await stopWeb(first.state.url);
  await snapshot("web-stop-direct-survives");
  const second=await startWeb();
  await snapshot("fresh-web-native-restart",second);
  await command("native-direct-close");
  await waitNative(s=>!s.directExists&&!s.directPending,"direct dialog close retirement",15000);
  assert.equal((await context.request.get(second.state.url)).status(),200);
  await stopWeb(second.state.url);
  await command("native-desktop-close");
  await waitNative(s=>!s.desktopExists&&!s.directPending,"desktop close");
  const retiredDeadline=Date.now()+10000;
  while (ownedProcesses().some(row=>row.role==="encoder") && Date.now()<retiredDeadline) await delay(100);
  assert.equal(ownedProcesses().filter(row=>row.role==="encoder").length,0,"Stopping both routes must retire their encoder processes");
  await delay(1000);
  await snapshot("all-native-delivery-stopped");
  assert.deepEqual(pageErrors,[]);
  fs.writeFileSync(path.join(output,"result.json"),JSON.stringify({outcome:"pass",steps:rows,
    sourceAtOverlap:stats,physicalIPadTested:false,notes:"Direct route verified through its actual H264/AAC segments; Web rendered in Chromium."},null,2));
  console.log("NATIVE_TRANSITION_PASS");
})().catch(error=>{
  fs.writeFileSync(path.join(output,"failure.json"),JSON.stringify({error:error.stack,steps:rows,
    state:read(),processes:ownedProcesses(),gpuMemory:gpuMemory()},null,2));
  console.error(error.stack);process.exitCode=1;
}).finally(async()=>{
  if(context&&activeId) await context.request.post(new URL("api/stop?id="+activeId,origin).href,
    {headers:{"X-Mikai-Companion":"1"},timeout:10000}).catch(()=>{});
  await command("native-direct-close").catch(()=>{});
  await command("native-desktop-close").catch(()=>{});
  if(browser) await browser.close();
});
