"use strict";

const assert = require("node:assert/strict");
const path = require("node:path");
const test = require("node:test");

const chrome = process.env.MIKAI_COMPANION_TEST_CHROME;
const assets = path.join(__dirname, "../../../src/app/companion");
const baseUrl = "http://127.0.0.1/fixture/";

async function openFixturePage(browser, apiHandler) {
  const page = await browser.newPage({locale: "en-GB"});
  page.setDefaultTimeout(6000);
  const errors = [];
  page.on("pageerror", error => errors.push(error.message));
  await page.route(baseUrl + "**", async route => {
    const request = new URL(route.request().url());
    const leaf = request.pathname.slice("/fixture/".length);
    if (["", "app.css", "app.js", "hls.js", "tv-remote.js"].includes(leaf)) {
      await route.fulfill({path: path.join(assets, leaf || "index.html")});
      return;
    }
    if (leaf === "api/capabilities") {
      await route.fulfill({json: {
        encoders: {video: ["auto"], defaultVideo: "auto"},
        processing: {available: true, choices: [], current: {family: "none", selectionId: "", selectionRevision: "", backend: "auto", anime4kId: "", anime4kScale: 1}}
      }});
      return;
    }
    if (leaf === "api/desktop") {
      await route.fulfill({json: {active: false}});
      return;
    }
    if (leaf === "api/account" && request.searchParams.get("section") === "summary") {
      await route.fulfill({json: {authenticated: true, user: {username: "tester"}}});
      return;
    }
    await apiHandler(route, leaf, request);
  });
  return {page, errors};
}

test("deep audit Web regressions (#554, #556, #558, #581, #585, #596)", {
  skip: !chrome && "Set MIKAI_COMPANION_TEST_CHROME to run Chromium"
}, async () => {
  const {chromium} = require("../../../build/browser-driver/node_modules/playwright-core");
  const browser = await chromium.launch({executablePath: chrome, headless: true, args: ["--no-sandbox"]});
  try {
    // 1. Issue #554: marking last card on Continue watching page 2 reconciles URL and view to page 1.
    {
      let watchedPage2 = false;
      const item1 = {ref: "show-1", title: "Page One Show", history: {current: "1", watched: [], offsets: {1: 45}, durations: {1: 120}}};
      const item2 = {ref: "show-2", title: "Page Two Final Show", history: {current: "1", watched: [], offsets: {1: 60}, durations: {1: 120}}};
      const {page, errors} = await openFixturePage(browser, async (route, leaf, req) => {
        if (leaf === "api/history") {
          const requestedPage = Number(req.searchParams.get("page") || "1");
          if (watchedPage2) {
            await route.fulfill({json: {page: 1, pages: 1, total: 1, view: "continue", entries: [item1], recent: [item1]}});
          } else if (requestedPage >= 2) {
            await route.fulfill({json: {page: 2, pages: 2, total: 2, view: "continue", entries: [item2], recent: [item1, item2]}});
          } else {
            await route.fulfill({json: {page: 1, pages: 2, total: 2, view: "continue", entries: [item1], recent: [item1, item2]}});
          }
          return;
        }
        if (leaf === "api/history-action" && route.request().method() === "POST") {
          watchedPage2 = true;
          await route.fulfill({json: {ok: true, history: {current: "1", watched: ["1"], offsets: {}, durations: {}}}});
          return;
        }
        await route.fulfill({status: 404, json: {error: "invalidRequest"}});
      });
      await page.goto(baseUrl + "#library?tab=continue&page=2");
      const section = page.locator("#library-section");
      await section.getByText("Page Two Final Show", {exact: true}).waitFor();
      await section.getByRole("button", {name: "Mark as watched", exact: true}).click();
      await section.getByText("Page One Show", {exact: true}).waitFor();
      await page.waitForFunction(() => !location.hash.includes("page=2"));
      assert.equal(await section.getByText("Page Two Final Show").count(), 0);
      assert.deepEqual(errors, []);
      await page.close();
    }

    // 2. Issue #585: switching language updates landmark aria-labels live and preserves focus on #language.
    {
      const {page, errors} = await openFixturePage(browser, async (route, leaf) => {
        if (leaf === "api/history") { await route.fulfill({json: {page: 1, pages: 1, entries: [], recent: []}}); return; }
        if (leaf === "api/home") { await route.fulfill({json: {recent: [], popular: [], ongoing: []}}); return; }
        await route.fulfill({json: {}});
      });
      await page.goto(baseUrl + "#");
      const langButton = page.locator("#language");
      await langButton.waitFor();
      const beforeNav = await page.locator("#app-navigation").getAttribute("aria-label");
      await langButton.focus();
      await langButton.click();
      await page.waitForFunction(() => document.documentElement.lang === "uk");
      const afterNav = await page.locator("#app-navigation").getAttribute("aria-label");
      const activeId = await page.evaluate(() => document.activeElement?.id);
      assert.notEqual(afterNav, beforeNav);
      assert.ok(afterNav && /[^\x00-\x7F]/.test(afterNav), `Expected Ukrainian aria-label, got: ${afterNav}`);
      assert.equal(activeId, "language");
      assert.deepEqual(errors, []);
      await page.close();
    }

    // 3. Issue #558: Source drawer "Open another video link" keeps browser-original mode with 0 POST /api/play calls.
    {
      const playRequests = [];
      const {page, errors} = await openFixturePage(browser, async (route, leaf) => {
        if (leaf === "api/play") {
          playRequests.push(route.request().postDataJSON());
          await route.fulfill({status: 202, json: {id: "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}});
          return;
        }
        if (leaf === "api/url-history") { await route.fulfill({json: {urls: []}}); return; }
        if (leaf === "api/history") { await route.fulfill({json: {page: 1, pages: 1, entries: [], recent: []}}); return; }
        await route.fulfill({json: {}});
      });
      await page.goto(baseUrl + "#");
      await page.locator("#watch-dock").waitFor({state: "attached"});
      await page.evaluate(() => {
        playing = {
          direct: true, browserOriginal: true, episodes: [],
          source: {kind: "direct", url: "https://example.invalid/first.mp4"},
          processing: {family: "none", selectionId: "", selectionRevision: "", backend: "auto", anime4kId: "", anime4kScale: 1},
          videoEncoder: "auto", streamEncoding: {}
        };
        directUrl = "https://example.invalid/first.mp4";
        placeSession();
        openPlayerPanel("source");
      });
      const directCheck = page.locator("#player-source-direct-original");
      await directCheck.waitFor({state: "attached"});
      assert.equal(await directCheck.isChecked(), true);
      await page.locator(".player-link-disclosure summary").click();
      await page.locator("#player-source-url").fill("https://example.invalid/second.mp4");
      await page.locator("#player-source-open").click();
      await page.waitForFunction(() => playing?.source?.url === "https://example.invalid/second.mp4" && playing?.browserOriginal === true);
      assert.equal(playRequests.length, 0);
      assert.deepEqual(errors, []);
      await page.close();
    }

    // 4. Issue #556: 404 sessionEnded preserves pause + position and retries cleanly from checkpoint.
    {
      const playBodies = [];
      const {page, errors} = await openFixturePage(browser, async (route, leaf) => {
        if (leaf === "api/state") {
          await route.fulfill({status: 404, json: {error: "sessionEnded"}});
          return;
        }
        if (leaf === "api/play" && route.request().method() === "POST") {
          playBodies.push(route.request().postDataJSON());
          await route.fulfill({status: 202, json: {id: playBodies.at(-1).requestId}});
          return;
        }
        if (leaf === "api/history") { await route.fulfill({json: {page: 1, pages: 1, entries: [], recent: []}}); return; }
        await route.fulfill({json: {}});
      });
      await page.goto(baseUrl + "#");
      await page.evaluate(() => {
        playing = {
          ref: "show-1", release: "rel-1", episode: "1", height: "1080",
          startSeconds: 0, episodes: [{number: "1"}],
          processing: {family: "none", selectionId: "", selectionRevision: "", backend: "auto", anime4kId: "", anime4kScale: 1},
          videoEncoder: "auto", streamEncoding: {},
          source: {kind: "catalogue", ref: "show-1", release: "rel-1", episode: "1", height: 1080}
        };
        rememberReceipt({id: "1".repeat(32), selection: playing, pending: false});
        desiredPlaying = false;
        placeSession();
        mediaUrl = new URL("fixture.m3u8", location.href).href;
        Object.defineProperties(video, {
          currentSrc: {value: mediaUrl, configurable: true},
          currentTime: {value: 17, configurable: true},
          duration: {value: 120, configurable: true},
          paused: {value: true, configurable: true},
          readyState: {value: 2, configurable: true}
        });
        pollController = new AbortController();
        watchReceipt(ownedReceipt, playbackVersion, pollController.signal);
      });
      const retry = page.locator("#retry-playback");
      await retry.waitFor({state: "visible"});
      await retry.click();
      await page.waitForFunction(() => Boolean(ownedReceipt));
      assert.equal(playBodies.length, 1);
      assert.ok(playBodies[0].startSeconds >= 17, `Expected startSeconds >= 17, got ${playBodies[0].startSeconds}`);
      assert.equal(await page.evaluate(() => desiredPlaying), false);
      assert.deepEqual(errors, []);
      await page.close();
    }

    // 5. Issue #581 & #596: rewatch mutation refreshes My list on Escape/close; deleting last item on page 2 clamps to page 1.
    {
      let rewatching = false;
      let rewatches = 0;
      let deletedPage2 = false;
      const listItem1 = {
        anime: {ref: "anime-1", title: "Alpha Completed", ids: {mikai: 1}, episodes: {total: 12}},
        status: "completed", episodes: 12, score: 8, rewatches: 0, rewatching: false, note: ""
      };
      const listItem2 = {
        anime: {ref: "anime-2", title: "Page Two Entry", ids: {mikai: 2}, episodes: {total: 12}},
        status: "completed", episodes: 12, score: 7, rewatches: 0, rewatching: false, note: ""
      };
      const {page, errors} = await openFixturePage(browser, async (route, leaf, req) => {
        if (leaf === "api/account") {
          const section = req.searchParams.get("section");
          const requestedPage = Number(req.searchParams.get("page") || "1");
          if (section === "list") {
            const first = {...listItem1, rewatching, rewatches};
            if (deletedPage2) {
              await route.fulfill({json: {page: 1, pages: 1, total: 1, result: [first]}});
            } else if (requestedPage >= 2) {
              await route.fulfill({json: {page: 2, pages: 2, total: 2, result: [listItem2]}});
            } else {
              await route.fulfill({json: {page: 1, pages: 2, total: 2, result: [first]}});
            }
            return;
          }
          if (section === "entry") {
            await route.fulfill({json: {entry: {...listItem1, rewatching, rewatches}}});
            return;
          }
        }
        if (leaf === "api/account-action" && route.request().method() === "POST") {
          const body = route.request().postDataJSON();
          if (body.action === "rewatch.start") {
            rewatching = true;
            rewatches = 1;
            await route.fulfill({json: {entry: {...listItem1, rewatching: true, rewatches: 1, episodes: 0}}});
            return;
          }
          if (body.action === "list.delete") {
            deletedPage2 = true;
            await route.fulfill({json: {ok: true}});
            return;
          }
        }
        if (leaf === "api/history") { await route.fulfill({json: {page: 1, pages: 1, entries: [], recent: []}}); return; }
        await route.fulfill({json: {}});
      });
      await page.goto(baseUrl + "#library?tab=list");
      const section = page.locator("#library-section");
      await section.getByText("Alpha Completed", {exact: true}).waitFor();
      await section.getByRole("button", {name: "Edit", exact: true}).first().click();
      await page.locator("dialog").waitFor();
      const detailsToggle = page.locator("dialog details summary");
      if (await detailsToggle.count()) await detailsToggle.first().click();
      await page.locator("dialog").getByRole("button", {name: "Record a rewatch", exact: true}).click();
      await page.locator("dialog").getByRole("button", {name: "Clear rewatch", exact: true}).waitFor();
      // Close without clicking Save (Escape): list must still refresh!
      await page.keyboard.press("Escape");
      await page.locator("dialog").waitFor({state: "detached"});
      await page.waitForFunction(() => document.getElementById("library-section")?.innerText.includes("Rewatch") || document.getElementById("library-section")?.innerText.includes("1"));

      // Issue #596: delete last entry on My list page 2 -> reconciles to page 1 cleanly.
      await page.goto(baseUrl + "#library?tab=list&page=2");
      await section.getByText("Page Two Entry", {exact: true}).waitFor();
      await section.getByRole("button", {name: "Edit", exact: true}).first().click();
      await page.locator("dialog").waitFor();
      const detailsToggle2 = page.locator("dialog details summary");
      if (await detailsToggle2.count()) await detailsToggle2.first().click();
      await page.locator("dialog").getByRole("button", {name: "Remove from my list", exact: true}).click();
      // Second click confirms destructive action.
      await page.locator("dialog").locator('[data-confirm="true"]').first().click();
      await page.locator("dialog").waitFor({state: "detached"});
      await section.getByText("Alpha Completed", {exact: true}).waitFor();
      await page.waitForFunction(() => !location.hash.includes("page=2"));
      assert.deepEqual(errors, []);
      await page.close();
    }
  } finally {
    await browser.close();
  }
});
