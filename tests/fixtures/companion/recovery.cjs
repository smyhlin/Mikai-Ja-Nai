"use strict";
// Real C++ server and real HLS. Only one successful cancellation reply is
// deliberately dropped to prove generation-bound recovery after browser reload.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const {clickPlayer} = require("./player.cjs");

module.exports = async function verifyPlaybackRecovery({context, origin, output, upstream, chooseCompatible, check, revoked}) {
  const pages = [], owned = new Set(), errors = [];
  const report = {kind: "real-web-owner-loss-recovery", layouts: [], stopAttempts: 0};
  const headers = {"X-Mikai-Companion": "1"};
  const endpoint = (name, values = {}) => new URL("api/" + name + "?" + new URLSearchParams(values), origin).href;
  const stateOf = async id => {
    const response = await context.request.get(endpoint("state", {id}), {headers, timeout: 8000});
    return {status: response.status(), body: await response.json()};
  };
  const createPage = async route => {
    const page = await context.newPage(); pages.push(page);
    page.on("pageerror", error => errors.push(error.message));
    await page.goto(origin + route);
    await page.locator('#connection[data-state="ready"]').waitFor();
    await chooseCompatible(page);
    return page;
  };
  const advancing = async page => {
    await page.waitForFunction(() => {
      const video = document.querySelector("#video");
      return video.videoWidth > 0 && !video.paused && !video.error && video.currentTime > .25;
    }, null, {timeout: 45000});
    const before = await page.locator("#video").evaluate(video => video.currentTime);
    await page.waitForFunction(time => {
      const video = document.querySelector("#video");
      return !video.paused && !video.error && video.currentTime > time + .25;
    }, before, {timeout: 10000});
  };
  const receiptOf = page => page.evaluate(() => JSON.parse(sessionStorage.getItem(receiptKey) || "null"));
  try {
    // A direct link through the PC has real ongoing HLS, then its owning tab closes.
    const owner = await createPage("");
    if (!await owner.locator("#external").evaluate(node => node.open))
      await owner.locator("#external > summary").click();
    await owner.locator("#external-url").fill(upstream + "/fixture.mp4");
    await owner.locator("#link-form button").click();
    await advancing(owner);
    const previous = await receiptOf(owner); owned.add(previous.id);
    assert.equal(previous.selection.source.kind, "direct");
    const previousState = await stateOf(previous.id);
    assert.equal(previousState.status, 200);
    assert.equal(previousState.body.ready, true);
    const previousUrl = previousState.body.url;
    await owner.close();
    assert.equal((await stateOf(previous.id)).status, 200, "Closing the browser page does not imply remote playback ended");

    const fresh = await createPage("#title/sample-0");
    await fresh.locator("#title-content").waitFor();
    await fresh.locator("#release").selectOption("dub");
    await fresh.locator("#episode").selectOption("1");
    const playAttempts = [];
    fresh.on("request", request => {
      if (request.method() === "POST" && /\/api\/play(?:\?|$)/.test(request.url()))
        playAttempts.push(request.postDataJSON());
    });
    await fresh.locator("#play").click();
    await fresh.locator("#playback-recovery").waitFor({state: "visible"});
    const requested = await receiptOf(fresh); owned.add(requested.id);
    assert.equal(requested.pending, true);
    assert.equal(requested.recoveryToken, undefined, "Discovery alone is not saved consent to stop another stream");
    assert.equal((await stateOf(previous.id)).status, 200);
    assert.equal(await revoked(previousUrl), false);
    assert.equal(await fresh.locator("#retry-playback").isVisible(), false);
    assert.equal(await fresh.locator("#player-progress-toggle").isVisible(), false, "Recovery must not claim the blocked request is preparing");
    assert.equal(await fresh.evaluate(() => document.activeElement?.id), "playback-recovery-heading", "Recovery focuses its explanation, not the stop action");
    check("A closed direct-link Web owner remains protected; a fresh tab offers explicit recovery instead of a Retry loop");

    // Recovery must remain usable before any new video exists.
    for (const [name, width, height] of [["phone",390,844],["ipad-split",694,1024],["ipad-portrait",1024,1366]]) {
      await fresh.setViewportSize({width, height});
      await fresh.locator("#takeover-playback").scrollIntoViewIfNeeded();
      const geometry = await fresh.locator("#takeover-playback").evaluate(button => {
        const box = node => {const r = node.getBoundingClientRect(); return {left:r.left,top:r.top,right:r.right,bottom:r.bottom,width:r.width,height:r.height};};
        const frame = document.querySelector("#player-frame"), r = button.getBoundingClientRect();
        const hit = document.elementFromPoint(r.left+r.width/2,r.top+r.height/2);
        return {button:box(button),frame:box(frame),width:innerWidth,height:innerHeight,
          horizontal:document.documentElement.scrollWidth>innerWidth+1,hit:hit===button||button.contains(hit)};
      });
      assert.equal(geometry.horizontal, false, name + " recovery overflows horizontally");
      assert(geometry.button.height >= 44, name + " recovery action needs a usable touch target");
      assert(geometry.button.top >= geometry.frame.top-1 && geometry.button.bottom <= geometry.frame.bottom+1,
        name + " recovery action must stay inside the player");
      assert(geometry.button.top >= -1 && geometry.button.bottom <= height+1 && geometry.hit,
        name + " recovery action must remain reachable");
      report.layouts.push({name,...geometry});
      await fresh.screenshot({path:path.join(output,"playback-recovery-"+name+".png"),fullPage:true});
    }
    await fresh.setViewportSize({width:1024,height:1366});
    await clickPlayer(fresh,"#fullscreen");
    await fresh.waitForFunction(() => document.fullscreenElement?.id === "player-frame");
    assert.equal(await fresh.locator("#takeover-playback").evaluate(button => document.fullscreenElement.contains(button)), true);
    await fresh.locator("#takeover-playback").scrollIntoViewIfNeeded();
    await fresh.screenshot({path:path.join(output,"playback-recovery-fullscreen.png")});
    await clickPlayer(fresh,"#fullscreen");
    check("The explicit recovery action fits phone, iPad split/portrait and the actual fullscreen player");

    let lostStop = false;
    const stopTokens = [];
    await fresh.route("**/api/stop-active", async route => {
      const payload = route.request().postDataJSON();
      assert.deepEqual(Object.keys(payload), ["recoveryToken"]);
      assert.match(payload.recoveryToken, /^[a-f0-9]{32}$/);
      stopTokens.push(payload.recoveryToken);
      const response = await route.fetch();
      assert.equal(response.status(), 200);
      if (!lostStop) { lostStop = true; await route.abort("failed"); }
      else await route.fulfill({response});
    });
    await fresh.locator("#takeover-playback").click();
    await fresh.locator('#player-status[data-key="offline"]').waitFor();
    assert.equal(lostStop,true);
    assert.match((await receiptOf(fresh)).recoveryToken,/^[a-f0-9]{32}$/);
    assert.equal((await stateOf(previous.id)).status,404);
    assert.equal(await revoked(previousUrl),true);
    assert.equal(playAttempts.length,1,"No replacement is submitted before confirmed cancellation");

    await fresh.reload();
    await advancing(fresh);
    const recovered = await receiptOf(fresh);
    assert.equal(recovered.id,requested.id);
    assert.equal(recovered.pending,false);
    assert.equal(recovered.recoveryToken,undefined);
    assert.equal(await fresh.locator("#playback-recovery").isVisible(),false);
    assert.equal(await fresh.locator("#player-progress-toggle").evaluate(button=>button.hidden),
      await fresh.evaluate(()=>producerState?.processingComplete===true), "Producer status resumes its actual state after recovery");
    assert.deepEqual(recovered.payload,requested.payload);
    assert.equal(stopTokens.length,2);
    assert.equal(stopTokens[0],stopTokens[1],"Reload may only retry the explicitly confirmed generation");
    assert(playAttempts.length>=2);
    for(const attempt of playAttempts)assert.deepEqual(attempt,requested.payload);
    assert.equal((await stateOf(recovered.id)).body.ready,true);
    await fresh.unroute("**/api/stop-active");
    report.stopAttempts=stopTokens.length;
    report.lostCancellationResponseRecovered=true;
    report.previousMediaRevoked=true;
    check("Lost cancellation acknowledgement reloads idempotently and starts the exact persisted selection with real HLS");

    const repeat = await context.request.post(endpoint("stop-active"), {headers,data:{recoveryToken:stopTokens[0]}});
    assert.equal(repeat.status(),200);
    assert.equal((await stateOf(recovered.id)).status,200);
    await advancing(fresh);
    check("Repeating an old successful recovery token cannot stop the new active stream");

    // A normal owner replacement between discovery and consent invalidates the
    // offered token. The UI must ask again, never cancel that newer generation.
    const rival = await createPage("#title/sample-0");
    await rival.locator("#title-content").waitFor();
    await rival.locator("#play").click();
    await rival.locator("#playback-recovery").waitFor({state:"visible"});
    const rivalReceipt=await receiptOf(rival);owned.add(rivalReceipt.id);
    const staleToken=await rival.evaluate(()=>playbackRecovery.token);
    await clickPlayer(fresh,"#next-episode");
    await fresh.waitForFunction(oldId=>ownedReceipt&&!ownedReceipt.pending&&ownedReceipt.id!==oldId,recovered.id);
    await advancing(fresh);
    const replacement=await receiptOf(fresh);owned.add(replacement.id);
    await rival.locator("#takeover-playback").click();
    await rival.locator('#player-status[data-key="recoveryChanged"]').waitFor();
    await rival.waitForFunction(oldToken=>playbackRecovery&&playbackRecovery.token!==oldToken,staleToken);
    assert.equal((await receiptOf(rival)).recoveryToken,undefined);
    assert.equal((await stateOf(replacement.id)).status,200);
    await advancing(fresh);
    await clickPlayer(rival,"#stop");
    await rival.locator("#player-session").waitFor({state:"hidden"});
    assert.equal((await stateOf(replacement.id)).status,200);
    report.staleTokenRequiresNewConsent=true;
    check("A stale takeover cannot stop an intervening replacement and requires fresh explicit review");
    await clickPlayer(fresh,"#stop");
    await fresh.locator("#player-session").waitFor({state:"hidden"});
    assert.deepEqual(errors,[]);
    report.passed=true;
    fs.writeFileSync(path.join(output,"playback-recovery.json"),JSON.stringify(report,null,2));
  } catch(error) {
    report.error=String(error.stack||error);
    fs.writeFileSync(path.join(output,"playback-recovery-failure.json"),JSON.stringify(report,null,2));
    const live=pages.findLast(page=>!page.isClosed());
    if(live)await live.screenshot({path:path.join(output,"playback-recovery-failure.png"),fullPage:true}).catch(()=>{});
    throw error;
  } finally {
    for(const id of owned)await context.request.post(endpoint("stop",{id}),{headers,timeout:5000}).catch(()=>{});
    for(const page of pages)if(!page.isClosed())await page.close().catch(()=>{});
  }
};
