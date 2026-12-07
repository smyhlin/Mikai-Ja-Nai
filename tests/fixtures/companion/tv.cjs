"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

const lgAgent = "Mozilla/5.0 (Web0S; Linux/SmartTV) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/87.0.4280.66 Safari/537.36";
const directLink = "#external-url";
const openButton = "#nav-open-link";
const linkSubmit = "#link-form button";
const video = "#video";

async function verifyTvRemote(browser, origin, output, upstream) {
  const context = await browser.newContext({viewport: {width:1920, height:1080}, locale:"en-US", userAgent:lgAgent});
  const page = await context.newPage();
  const errors = [], checks = [], requests = [];
  const check = message => { checks.push(message); console.log("PASS TV: " + message); };
  const focusOn = selector => page.waitForFunction(target => document.activeElement.matches(target), selector);
  const press = key => page.keyboard.press(key);
  // Chrome's keyboard API cannot emit the legacy LG numeric Back key.
  const lgKey = code => page.evaluate(value => {
    const event = new KeyboardEvent("keydown", {bubbles:true, cancelable:true, keyCode:value});
    document.activeElement.dispatchEvent(event);
  }, code);
  const playbackClock = () => page.locator(video).evaluate(node => node.currentTime);
  const running = () => page.waitForFunction(() => {
    const node = document.getElementById("video");
    return node.videoWidth > 0 && node.currentTime > .25 && !node.paused;
  }, null, {timeout:45000});
  const details = path.join(output, "tv-remote.json");

  page.on("pageerror", error => errors.push(error.message));
  page.on("request", request => {
    if (request.method() === "POST" && /\/api\/play(?:\?|$)/.test(request.url())) requests.push(request.postDataJSON());
  });
  // The browser fixture supplies an advertised native decoder that rejects its
  // first HLS open. The second attachment uses real MSE, video and PC segments.
  await page.addInitScript(() => {
    const nativeCanPlay = HTMLMediaElement.prototype.canPlayType;
    const nativePlay = HTMLMediaElement.prototype.play;
    window.tvNativeProbe = 0;
    HTMLMediaElement.prototype.canPlayType = function (type) {
      return /mpegurl/i.test(type) ? "maybe" : nativeCanPlay.call(this, type);
    };
    HTMLMediaElement.prototype.play = function () {
      if (/\.m3u8(?:\?|$)/i.test(this.getAttribute("src") || "") && !window.tvNativeProbe++) {
        return Promise.reject(new DOMException("Fixture native HLS open failed", "NotSupportedError"));
      }
      return nativePlay.call(this);
    };
  });

  try {
    await page.goto(origin);
    await page.waitForFunction(() => document.querySelectorAll("#results a.card").length > 0);
    await focusOn(openButton);
    assert.equal(await page.locator("html").getAttribute("data-tv"), "remote");
    assert.ok(await page.locator(".tv-guide").isVisible());
    assert.equal(await page.locator("#delivery-budget").inputValue(), "1080p30");
    for (const [width,height] of [[1280,720],[1920,1080],[3840,2160]]) {
      await page.setViewportSize({width,height});
      assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth + 1));
      assert.equal(await page.locator(openButton).evaluate(button => getComputedStyle(button).outlineWidth), "3px");
    }
    await page.setViewportSize({width:1280,height:720});
    check("LG user agent activates TV controls, visible focus and 1080p30 delivery at HD, FHD and UHD viewports");

    await press("ArrowLeft");
    await focusOn("#nav-library");
    await press("ArrowRight");
    await focusOn(openButton);
    await press("Enter");
    await focusOn(directLink);
    await page.waitForFunction(() => history.state?.mikaiTvTransient === true);
    await lgKey(461);
    await page.waitForFunction(() => !document.getElementById("external").open && !history.state?.mikaiTvTransient);
    await focusOn(openButton);
    await press("Enter");
    await page.waitForFunction(() => history.state?.mikaiTvTransient === true);
    await page.evaluate(() => history.back());
    await page.waitForFunction(() => !document.getElementById("external").open);
    await focusOn(openButton);
    check("Directional focus, OK, key 461 and browser history Back operate the link panel and restore its opener");

    const firstCard = page.locator("#results a.card").first();
    const href = await firstCard.getAttribute("href");
    await firstCard.focus();
    await press("Enter");
    await page.locator("#title-content").waitFor();
    await lgKey(461);
    await page.waitForFunction(() => !location.hash || location.hash === "#");
    await page.waitForFunction(expected => document.activeElement.getAttribute("href") === expected, href);
    check("Catalogue Back returns directional focus to the title card");

    // Click is the normal event emitted in Magic Remote pointer mode.
    await page.locator(openButton).click();
    await page.locator("#picture-settings > summary").click();
    await page.waitForFunction(() => !document.getElementById("processing-family").disabled);
    await page.locator("#processing-family").selectOption("none");
    await page.locator("#anime4k").selectOption("");
    await page.locator("#encoding-settings > summary").click();
    const budget = page.locator("#delivery-budget");
    await budget.focus();
    await press("Enter");
    await press("ArrowDown");
    assert.notEqual(await budget.inputValue(), "1080p30");
    assert.equal(await page.evaluate(() => localStorage.getItem("mikai-web-encoding-delivery")), null);
    await lgKey(461);
    assert.equal(await budget.inputValue(), "1080p30");
    await press("Enter");
    await press("ArrowUp");
    await press("Enter");
    const delivery = await budget.inputValue();
    assert.ok(delivery && delivery !== "1080p30");
    assert.equal(await page.evaluate(() => localStorage.getItem("mikai-web-encoding-delivery")), delivery);
    await page.locator("#encoding-settings > summary").click();
    await page.locator("#picture-settings > summary").click();
    check("Pointer clicks and directional select editing coexist, with Back cancel and OK commit");

    await page.locator(directLink).focus();
    await press("Enter");
    await page.keyboard.insertText(upstream + "/fixture.mp4");
    await press("ArrowLeft");
    await focusOn(directLink);
    await lgKey(461);
    await focusOn(linkSubmit);
    await press("Enter");
    await running();
    await focusOn("#toggle-play");
    assert.equal(requests.length, 1);
    assert.equal(requests[0].source.url, upstream + "/fixture.mp4");
    assert.equal(requests[0].streamEncoding.delivery, delivery);
    assert.equal(await page.evaluate(() => window.tvNativeProbe), 1);
    assert.ok(await page.evaluate(() => !!hls));
    assert.equal(await page.locator("video").count(), 1);
    check("Remote-entered URL plays real PC HLS, with one job through the native-to-MSE fallback");

    await press("Enter");
    await page.waitForFunction(() => document.getElementById("video").paused);
    const pausedAt = await playbackClock();
    await lgKey(415);
    await running();
    await lgKey(19);
    await page.waitForFunction(() => document.getElementById("video").paused);
    await page.locator("#timeline").focus();
    await press("Enter");
    await press("ArrowRight");
    const target = Number(await page.locator("#timeline").inputValue());
    assert.ok(target > pausedAt + 5);
    await lgKey(461);
    assert.ok(Math.abs(Number(await page.locator("#timeline").inputValue()) - await playbackClock()) < 1);
    assert.equal(requests.length, 1, "Canceling a TV seek preview must keep the current job");
    // Give the inline player a route it could accidentally leave.
    await page.waitForFunction(() => !history.state?.mikaiTvTransient);
    await page.locator("#nav-browse").click();
    await page.waitForURL("**/#browse?");
    const titleRoute = await page.locator("#results a.card").first().getAttribute("href");
    await page.locator("#results a.card").first().click();
    await page.locator("#title-content").waitFor();
    await page.locator("#timeline").focus();
    await press("Enter");
    await press("ArrowRight");
    await page.waitForFunction(() => history.state?.mikaiTvTransient === true);
    await page.evaluate(() => history.back());
    await page.waitForFunction(() => !el("timeline").hasAttribute("data-tv-editing") && !history.state?.mikaiTvTransient);
    assert.equal(await page.evaluate(() => location.hash), titleRoute);
    assert.ok(Math.abs(Number(await page.locator("#timeline").inputValue()) - await playbackClock()) < 1);
    assert.equal(requests.length, 1);
    await page.evaluate(() => history.back());
    await page.waitForURL("**/#browse?");
    check("Browser Back cancels a standalone timeline draft before a second Back leaves the route");
    await lgKey(417);
    await page.waitForFunction(position => {
      const node = document.getElementById("video");
      return node.paused && node.readyState >= 2 && !node.seeking &&
        seekTarget === null && absolutePosition() > position + 5;
    }, pausedAt, {timeout:45000});
    check("OK and media keys play, pause, seek, and cancel a timeline edit without a replacement");

    // Hold each real replacement response until the remote sets the new
    // intent. This exercises the same receipt later used by attachment.
    const seekRoute = /\/api\/state\?/;
    for (const [startPlaying,key,expectedPaused,target] of [[true,19,true,29],[false,415,false,36]]) {
      if (startPlaying) await lgKey(415);
      await page.waitForFunction(paused => el("video").paused === paused, !startPlaying);
      const before = requests.length;
      let resumeState;
      const held = new Promise(resolve => { resumeState = resolve; });
      const oldOwner = await page.evaluate(() => ownedReceipt.id);
      const holdReplacementState = async route => {
        if (new URL(route.request().url()).searchParams.get('id') !== oldOwner) await held;
        await route.continue();
      };
      await page.route(seekRoute, holdReplacementState);
      try {
        assert.equal(await page.evaluate(time => restartAt(time), target), true);
        await page.waitForFunction(old => !mediaUrl && ownedReceipt?.id !== old, oldOwner);
        await lgKey(key);
        await lgKey(key);
        assert.equal(await page.evaluate(() => JSON.parse(sessionStorage.getItem(receiptKey)).paused), expectedPaused);
        resumeState();
        await page.waitForFunction(({previous,target,paused}) => ownedReceipt?.id !== previous &&
          playing?.startSeconds === target && video.readyState >= 2 && video.paused === paused,
          {previous:oldOwner,target,paused:expectedPaused},{timeout:45000});
        assert.equal(requests.length,before+1);
      } finally {
        resumeState();
        await page.unroute(seekRoute, holdReplacementState);
      }
    }
    check("Discrete Play and Pause change a pending seek's saved transport intent without creating another job");

    await page.locator("#fullscreen").focus();
    await press("Enter");
    await page.waitForFunction(() => playerIsFullscreen());
    await page.locator("#player-settings-toggle").focus();
    await press("Enter");
    await page.waitForFunction(() => document.getElementById("player-more").open);
    await focusOn("#player-drawer-close");
    await press("ArrowDown");
    assert.ok(await page.evaluate(() => document.activeElement.closest(".player-menu")));
    await page.waitForFunction(() => history.state?.mikaiTvTransient === true);
    await page.evaluate(() => history.back());
    await page.waitForFunction(() => document.getElementById("player-more")?.open === false && playerIsFullscreen());
    await focusOn("#player-settings-toggle");
    await lgKey(461);
    await page.waitForFunction(() => !playerIsFullscreen());
    await focusOn("#fullscreen");
    await lgKey(413);
    await page.locator("#player-session").waitFor({state:"hidden",timeout:15000});
    check("Back closes the fullscreen drawer before exiting fullscreen, and Stop revokes playback");

    await page.goto(new URL("?tv=0", origin).href);
    assert.equal(await page.locator("html").getAttribute("data-tv"), null);
    assert.equal(await page.locator(".tv-guide").isVisible(), false);
    const regular = await browser.newPage();
    try {
      await regular.goto(new URL("?tv=1", origin).href);
      assert.equal(await regular.locator("html").getAttribute("data-tv"), "remote");
    } finally { await regular.close(); }
    assert.deepEqual(errors, []);
    check("Explicit mode overrides work without changing the shared session URL or ordinary browser defaults");
  } catch (error) {
    await page.screenshot({path:path.join(output,"tv-remote-failure.png")}).catch(() => {});
    fs.writeFileSync(details, JSON.stringify({checks,errors,message:String(error),
      focus:await page.evaluate(() => document.activeElement.id || document.activeElement.outerHTML.slice(0,160)).catch(() => "")}, null, 2));
    throw error;
  } finally {
    await context.close();
  }
  fs.writeFileSync(details, JSON.stringify({checks,errors},null,2));
}

module.exports = verifyTvRemote;
