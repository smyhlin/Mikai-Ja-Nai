"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

const viewports = [
  ["narrow-foldable", 280, 653], ["compact-phone", 320, 568], ["phone", 390, 844],
  ["large-phone", 430, 932], ["short-landscape", 667, 375], ["phone-landscape", 844, 390],
  ["split-narrow", 512, 768], ["split-wide", 694, 1024],
  ["tablet-4-3-portrait", 768, 1024], ["tablet-4-3-landscape", 1024, 768],
  ["large-ipad", 1366, 1024], ["tablet-16-10", 1280, 800], ["tablet-16-9", 1280, 720],
  ["wide-short", 1920, 600], ["ultrawide", 3440, 1440]
];

async function assertControls(page, selectors, frameSelector) {
  const problems = await page.evaluate(({selectors, frameSelector}) => {
    const host = document.querySelector(frameSelector).getBoundingClientRect();
    return selectors.flatMap(selector => {
      const node = document.querySelector(selector);
      const box = node.getBoundingClientRect();
      const hit = document.elementFromPoint(box.x + box.width / 2, box.y + box.height / 2);
      const fits = box.left >= host.left - 1 && box.right <= host.right + 1 &&
        box.top >= host.top - 1 && box.bottom <= host.bottom + 1;
      return fits && box.width >= 43 && box.height >= 43 && node.contains(hit) ? [] :
        [{selector, box:box.toJSON(), hit:hit?.id, fits}];
    });
  }, {selectors, frameSelector});
  assert.deepEqual(problems, [], "Core controls must fit their player and receive input");
}

async function verifyResponsive(page, navigate, output, record) {
  const pageLayouts = [], playerLayouts = [];
  for (const [name, width, height] of viewports) {
    await page.setViewportSize({width, height});
    for (const [view, route, anchor] of [
      ["home", "#", "#results .card"], ["browse", "#browse?", "#results .card"],
      ["title", "#title/anime-1", "#play"], ["history", "#library?tab=history", ".history-card"],
      ["desktop", "#library?tab=desktop", "#remote-play"]
    ]) {
      await navigate(route);
      await page.locator(anchor).first().waitFor();
      const geometry = await page.evaluate(() => ({
        pageWidth:document.documentElement.scrollWidth,
        nav:Array.from(document.querySelectorAll("#app-navigation a"), node => {
          const box = node.getBoundingClientRect();
          return {left:box.left, right:box.right, width:box.width, height:box.height};
        })
      }));
      assert.ok(geometry.pageWidth <= width + 1, name + "/" + view + " has horizontal page overflow");
      for (const button of geometry.nav) {
        assert.ok(button.left >= 0 && button.right <= width + 1, name + " navigation fits");
        assert.ok(button.width >= 43 && button.height >= 43, name + " navigation retains touch targets");
      }
      pageLayouts.push({name, view, width, height, ...geometry});
    }
  }
  record("Responsive catalogue, browse, title, history and desktop pages", {count:pageLayouts.length});

  await page.setViewportSize({width:1366,height:1024});
  await navigate("#title/anime-1");
  await page.locator("#play").click();
  await page.waitForFunction(() => ownedReceipt && !ownedReceipt.pending);
  const receipt = await page.evaluate(() => {
    // The synthetic server exercises layout and ownership without a media claim.
    pollController.abort();
    setPreparing(false);
    seekTarget = 70;
    desiredPlaying = false;
    screen.hidden = false;
    el("now-playing").textContent = playbackLabel();
    updateTransport();
    window.responsiveVideo = video;
    const frame = el("player-frame");
    Object.defineProperty(frame, "requestFullscreen", {configurable:true,value:undefined});
    Object.defineProperty(frame, "webkitRequestFullscreen", {configurable:true,value:undefined});
    return ownedReceipt.id;
  });
  const core = ["#toggle-play", "#seek-back", "#seek-forward", "#mute", "#fullscreen", "#player-more > summary"];
  for (const [name, width, height] of viewports) {
    await page.setViewportSize({width,height});
    // Scroll the transport clear of fixed navigation even in short inline views.
    await page.locator("#fullscreen").evaluate(node => node.scrollIntoView({block:"center",behavior:"instant"}));
    await assertControls(page, core, "#player-frame");
    await page.locator("#player-minimize").click();
    await page.locator("#watch-dock[data-player-size=compact]").waitFor();
    await assertControls(page, ["#toggle-play","#player-minimize","#stop"], "#watch-dock");
    await page.locator("#player-minimize").click();
    await page.locator("#fullscreen").click();
    await page.waitForFunction(() => el("player-frame").classList.contains("is-immersive"));
    await assertControls(page, core, "#player-frame");
    await page.locator("#player-more > summary").click();
    await page.locator("#player-tab-processing").click();
    const drawer = page.locator("#player-more .player-menu");
    const box = await drawer.boundingBox();
    assert.ok(box.x >= 0 && box.y >= 0 && box.x + box.width <= width + 1 && box.y + box.height <= height + 1, name + " drawer fits");
    const advanced = page.locator("#encoding-settings .encoding-advanced");
    if (await advanced.getAttribute("open") === null) await advanced.locator("summary").click();
    for (const id of ["reset-encoding", "player-apply-settings"]) {
      await page.locator("#" + id).evaluate(node => node.scrollIntoView({block:"nearest",behavior:"instant"}));
      const visible = await page.locator("#" + id).evaluate(node => {
        const box = node.getBoundingClientRect();
        const pane = node.closest(".player-menu").getBoundingClientRect();
        const hit = document.elementFromPoint(box.x + box.width / 2, box.y + box.height / 2);
        return box.top >= pane.top - 1 && box.bottom <= pane.bottom + 1 && node.contains(hit);
      });
      assert.ok(visible, name + " reaches " + id);
    }
    if (["narrow-foldable","short-landscape","large-ipad","ultrawide"].includes(name))
      await page.screenshot({path:path.join(output, "responsive-" + name + ".png")});
    await page.locator("#player-tab-tracks").click();
    assert.equal(await page.locator("#player-panel-tracks #speed").isVisible(),true);
    assert.equal(await page.locator("#player-panel-tracks #volume").isVisible(),true);
    await page.locator("#player-drawer-close").click();
    await page.locator("#fullscreen").click();
    await page.waitForFunction(() => !el("player-frame").classList.contains("is-immersive"));
    assert.equal(await page.evaluate(id => video === window.responsiveVideo && ownedReceipt.id === id, receipt), true);
    playerLayouts.push({name,width,height,drawer:box});
  }

  // Keep an open drawer and its focus while crossing between phone and tablet.
  await page.locator("#player-more > summary").click();
  await page.locator("#player-tab-tracks").click();
  await page.locator("#speed").focus();
  await page.setViewportSize({width:320,height:568});
  assert.equal(await page.evaluate(() => document.activeElement === el("speed") && playerPanelIsOpen("tracks")), true);
  await page.setViewportSize({width:1366,height:1024});
  assert.equal(await page.evaluate(() => document.activeElement === el("speed") && video === window.responsiveVideo), true);
  await page.locator("#player-drawer-close").click();

  await page.setViewportSize({width:390,height:844});
  await page.locator("#fullscreen").click();
  const reducedViewport = await page.evaluate(() => {
    const own = Object.getOwnPropertyDescriptor(window, "visualViewport");
    const frame = el("player-frame");
    try {
      Object.defineProperty(window, "visualViewport", {
        configurable:true, value:{height:330,offsetTop:48,scale:1}
      });
      updateVisibleViewport();
      const {top,height} = frame.getBoundingClientRect();
      return {top,height};
    } finally {
      if (own) Object.defineProperty(window, "visualViewport", own);
      else delete window.visualViewport;
      updateVisibleViewport();
    }
  });
  assert.deepEqual(reducedViewport,{top:48,height:330});
  await page.locator("#fullscreen").click();
  await page.locator("#stop").click();
  await page.locator("#watch-dock").waitFor({state:"hidden"});
  fs.writeFileSync(path.join(output,"responsive-layouts.json"), JSON.stringify({pageLayouts,playerLayouts},null,2));
  record("Inline, compact and fullscreen player controls preserve ownership through resize",{count:playerLayouts.length});
}

module.exports = {assertControls, verifyResponsive};
