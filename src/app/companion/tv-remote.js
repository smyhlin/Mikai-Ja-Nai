// Keep detection parseable on older TV browsers so they can see the compatibility notice.
(function () {
  "use strict";

  const override = /(?:^|[?&])tv=([01])(?:&|$)/.exec(location.search);
  const requested = override && override[1];
  const detected = /Web[O0]S|Smart[- ]?TV|NetCast|Tizen|HbbTV|Android TV/i.test(navigator.userAgent);
  const enabled = requested === "1" || (requested !== "0" && detected);
  const supported = typeof AbortController === "function" &&
    typeof Element.prototype.replaceChildren === "function" && CSS.supports("inset", "0");
  if (enabled) document.documentElement.dataset.tv = supported ? "remote" : "unsupported";
  if (enabled && !supported) document.getElementById("tv-unsupported").hidden = false;
  window.MikaiTv = {enabled: enabled && supported, install};

  const directions = {
    ArrowLeft: [-1, 0], ArrowUp: [0, -1], ArrowRight: [1, 0], ArrowDown: [0, 1]
  };
  const codes = {13: "Enter", 19: "MediaPause", 27: "Escape",
    37: "ArrowLeft", 38: "ArrowUp", 39: "ArrowRight", 40: "ArrowDown",
    166: "BrowserBack", 176: "MediaTrackNext", 177: "MediaTrackPrevious",
    178: "MediaStop", 179: "MediaPlayPause", 412: "MediaRewind", 413: "MediaStop",
    415: "MediaPlay", 417: "MediaFastForward", 461: "BrowserBack"};
  const controls = 'a[href], button, input:not([type=hidden]), select, textarea, summary, [contenteditable=true]';
  const textInput = 'input:not([type=button]):not([type=submit]):not([type=reset]):not([type=checkbox]):not([type=radio]):not([type=range]):not([type=file]), textarea, [contenteditable=true]';
  const marker = "mikaiTvTransient";

  function visibleControl(node) {
    if (!(node instanceof HTMLElement) || node.matches(":disabled") ||
        node.closest('[hidden],[inert],[aria-hidden=true],[aria-disabled=true],.skip-link')) return false;
    if (node.tabIndex < 0 && node.getAttribute("role") !== "tab") return false;
    for (let parent = node.parentElement; parent; parent = parent.parentElement) {
      if (parent.tagName === "DETAILS" && !parent.open &&
          (!parent.firstElementChild || !parent.firstElementChild.contains(node))) return false;
    }
    const box = node.getBoundingClientRect();
    return box.width > 0 && box.height > 0 && getComputedStyle(node).visibility === "visible";
  }

  function moveFrom(origin, targets, dx, dy) {
    const start = origin.getBoundingClientRect();
    const main = dx ? "left" : "top", mainEnd = dx ? "right" : "bottom";
    const side = dx ? "top" : "left", sideEnd = dx ? "bottom" : "right";
    const direction = dx || dy;
    let chosen = null, best = Infinity, inBeam = false;
    for (const target of targets) {
      if (target === origin) continue;
      const end = target.getBoundingClientRect();
      const forward = direction * (end[main] + end[mainEnd] - start[main] - start[mainEnd]) / 2;
      if (forward < 1) continue;
      const gap = Math.max(0, start[side] - end[sideEnd], end[side] - start[sideEnd]);
      const center = Math.abs(end[side] + end[sideEnd] - start[side] - start[sideEnd]) / 2;
      const score = forward + 3 * gap + 0.2 * center;
      // Prefer controls directly in the row or column before crossing into
      // another part of the page. Off-axis targets still work at row ends.
      if ((gap === 0 && !inBeam) || ((gap === 0) === inBeam && score < best)) {
        best = score;
        chosen = target;
        inBeam = gap === 0;
      }
    }
    return chosen;
  }

  function install(player) {
    const openLink = document.getElementById("nav-open-link");
    const external = document.getElementById("external");
    const frame = document.getElementById("player-frame");
    const drawer = document.getElementById("player-more");
    let editor = null;
    let returnToCard = null;
    let playbackOpener = null;
    let transientUrl = "";
    let retiringEntry = false;

    function activeDialog() {
      const dialogs = document.querySelectorAll("dialog[open]");
      return dialogs[dialogs.length - 1];
    }

    function fullPlayer() {
      return !frame.closest("[hidden]") && player.fullscreen();
    }

    function focus(node) {
      if (!visibleControl(node)) return false;
      node.focus({preventScroll:true});
      node.scrollIntoView({block:"nearest",inline:"nearest"});
      return true;
    }

    function closeLayer() {
      const dialog = activeDialog();
      if (dialog) { dialog.close(); return true; }
      if (drawer.open && !frame.closest("[hidden]")) { player.closeDrawer(); return true; }
      if (fullPlayer()) { player.leaveFullscreen(); focus(document.getElementById("fullscreen")); return true; }
      if (external.open) { external.open = false; focus(openLink); return true; }
      return false;
    }

    function stripMarker(state) {
      if (!state || !state[marker]) return state || null;
      const next = Object.assign({}, state);
      delete next[marker];
      return next;
    }

    function normalizeRoute(hash) {
      const value = String(hash || "");
      if (!value.startsWith("#browse")) return value;
      const qIndex = value.indexOf("?");
      const params = new URLSearchParams(qIndex >= 0 ? value.slice(qIndex + 1) : "");
      if (!params.get("page") || params.get("page") === "1") params.delete("page");
      const entries = Array.from(params.entries())
        .sort((a, b) => a[0].localeCompare(b[0]) || a[1].localeCompare(b[1]));
      const normalized = new URLSearchParams(entries).toString();
      return normalized ? `#browse?${normalized}` : "#browse";
    }

    let lastPlaybackOpener = null;

    // The TV browser may use History directly instead of sending key 461.
    // Keep one same-URL entry for the visible transient layers. Pop it without
    // closing again after an explicit close, and re-arm it when a lower layer remains.
    function syncLayers() {
      if (retiringEntry) return;
      const hasLayer = editor || activeDialog() || (drawer.open && !frame.closest("[hidden]")) ||
        fullPlayer() || external.open;
      if (history.state && history.state[marker]) {
        if (!hasLayer) {
          if (transientUrl === location.href) {
            retiringEntry = true;
            history.back();
          } else {
            // Arrived at a stale marker entry from another route (e.g. Back/Forward):
            // clean the marker in-place so Forward traversal is never trapped.
            history.replaceState(stripMarker(history.state), "", location.href);
            transientUrl = "";
          }
        } else {
          transientUrl = location.href;
        }
      } else if (hasLayer) {
        history.pushState(Object.assign({}, history.state, {[marker]:true}), "", location.href);
        transientUrl = location.href;
      }
    }

    window.addEventListener("popstate", () => {
      const insideLayer = transientUrl === location.href && !(history.state && history.state[marker]);
      const cancelLayer = insideLayer && !retiringEntry;
      retiringEntry = true;
      if (cancelLayer && !finishEditing(false, true)) closeLayer();
      transientUrl = "";
      retiringEntry = false;
      // HTML dialog close and prefixed fullscreen changes can settle on another turn.
      setTimeout(syncLayers, 0);
    });
    window.addEventListener("hashchange", () => {
      transientUrl = "";
      setTimeout(syncLayers, 0);
    });
    external.addEventListener("toggle", syncLayers);
    drawer.addEventListener("toggle", syncLayers);
    document.addEventListener("fullscreenchange", syncLayers);
    document.addEventListener("webkitfullscreenchange", syncLayers);

    function startEditing(node) {
      editor = {node, value:node.value};
      node.dataset.tvEditing = "";
      syncLayers();
      if (node.type === "range") player.refreshTransport();
    }

    function finishEditing(commit, leaveText = false) {
      if (!editor) return false;
      const {node, value} = editor;
      editor = null;
      delete node.dataset.tvEditing;
      if (node.matches(textInput)) {
        if (leaveText) {
          const action = node.form && node.form.querySelector('button[type=submit], button:not([type]), input[type=submit]');
          if (!focus(action)) node.blur();
        }
      } else if (!commit) node.value = value;
      else if (node.value !== value) {
        node.dispatchEvent(new Event("input", {bubbles:true}));
        node.dispatchEvent(new Event("change", {bubbles:true}));
      }
      if (node.type === "range") player.refreshTransport();
      syncLayers();
      return true;
    }

    function adjust(node, key) {
      if (node.tagName === "SELECT") {
        const delta = key === "ArrowLeft" || key === "ArrowUp" ? -1 : 1;
        for (let i = node.selectedIndex + delta; i >= 0 && i < node.options.length; i += delta) {
          if (!node.options[i].matches(":disabled")) { node.selectedIndex = i; break; }
        }
      } else {
        const delta = key === "ArrowLeft" || key === "ArrowDown" ? -1 : 1;
        if (node.id === "timeline") node.value = String(Number(node.value) + 10 * delta);
        else if (delta < 0) node.stepDown();
        else node.stepUp();
        player.refreshTransport();
      }
    }

    document.addEventListener("focusout", event => {
      if (editor && editor.node === event.target) finishEditing(false);
    });
    document.addEventListener("pointerdown", event => {
      playbackOpener = null;
      // Pointer input keeps the browser's normal text caret, picker and click behaviour.
      finishEditing(false);
      if (event.target.matches(textInput)) startEditing(event.target);
    }, true);

    document.addEventListener("click", event => {
      const card = event.target.closest('a.card[href^="#title/"],a.recent-card[href^="#title/"]');
      if (card) returnToCard = {route:normalizeRoute(location.hash), href:card.getAttribute("href"), kind:card.classList.contains("recent-card") ? "recent-card" : "card"};
    }, true);

    function navigateFocus(key) {
      const dialog = activeDialog();
      const scope = dialog || (drawer.open && !frame.closest("[hidden]") && drawer.querySelector(".player-menu")) ||
        (fullPlayer() && frame) || document;
      if (scope === frame || drawer.open || frame.contains(document.activeElement)) player.reveal();
      const targets = Array.from(scope.querySelectorAll(controls)).filter(visibleControl);
      const focused = document.activeElement;
      const anchor = focused.matches('[tabindex="-1"]') && focused.getClientRects().length && !focused.closest("[hidden]");
      if (scope.contains(focused) && (visibleControl(focused) || anchor)) {
        focus(moveFrom(focused, targets, ...directions[key]));
      } else if (scope !== frame || !focus(document.getElementById("toggle-play"))) focus(targets[0]);
    }

    document.addEventListener("keydown", event => {
      if (event.defaultPrevented || event.altKey || event.ctrlKey || event.metaKey || event.isComposing) return;
      const key = codes[event.keyCode] || event.key;
      const target = document.activeElement;
      const handled = () => { event.preventDefault(); event.stopImmediatePropagation(); };

      if (["BrowserBack", "GoBack", "Back", "Escape"].includes(key)) {
        if (event.repeat) { handled(); return; }
        if (finishEditing(false, true) || closeLayer()) handled();
        else if (location.hash.length > 1) { handled(); history.back(); }
        return;
      }
      if (editor && editor.node !== target) finishEditing(false);
      if (directions[key]) {
        if (editor && target.matches(textInput)) return;
        handled();
        if (editor) adjust(target, key);
        else navigateFocus(key);
      } else if (key === "Enter") {
        if (editor && target.matches(textInput)) return;
        if (event.repeat) { handled(); return; }
        if (!visibleControl(target)) {
          handled(); focus((activeDialog() || document).querySelector("button:not([disabled])"));
        } else if (target.matches(textInput)) {
          startEditing(target);
          // The system keyboard handles actual text entry on the TV.
          target.click();
          handled();
        } else if (target.matches("select,input[type=range]")) {
          handled();
          if (!finishEditing(true)) startEditing(target);
        } else if (target.matches(controls)) {
          handled(); target.click();
        }
      } else if (!activeDialog() && !editor && player.mediaKey(key, event.repeat)) handled();
    }, true);

    focus(openLink);
    return {
      focus,
      syncLayers,
      restoreCatalogueFocus() {
        if (!returnToCard || returnToCard.route !== normalizeRoute(location.hash) ||
            visibleControl(document.activeElement)) return;
        for (const card of document.querySelectorAll('a.card[href],a.recent-card[href]')) {
          if (card.getAttribute("href") === returnToCard.href &&
              card.classList.contains(returnToCard.kind) && focus(card)) break;
        }
        returnToCard = null;
      },
      preparePlayback() {
        const target = document.activeElement;
        if (target && target.closest("#play-form,#external")) {
          const fallback = target.closest("#external") ? openLink : (document.getElementById("play-button") || openLink);
          playbackOpener = {target, fallback, route:normalizeRoute(location.hash)};
          lastPlaybackOpener = playbackOpener;
        } else {
          playbackOpener = null;
        }
      },
      restoreAfterPlaybackStop(wasInsidePlayer) {
        const opener = lastPlaybackOpener;
        lastPlaybackOpener = null;
        const active = document.activeElement;
        if (!wasInsidePlayer && active && active !== document.body && visibleControl(active)) return;
        const route = normalizeRoute(location.hash);
        if (opener && opener.route === route) {
          if (focus(opener.target)) return;
          if (focus(opener.fallback)) return;
        }
        const main = document.querySelector("main");
        const candidates = Array.from((main || document).querySelectorAll(controls)).filter(visibleControl);
        if (focus(candidates[0])) return;
        focus(openLink);
      },
      showPlayback() {
        const opener = playbackOpener;
        playbackOpener = null;
        const target = document.activeElement;
        // Preparation disables the submit button and may leave focus on body.
        // Preserve any deliberate focus or route change while it was pending.
        if (!opener || opener.route !== normalizeRoute(location.hash) ||
            (target !== opener.target && target !== document.body)) return;
        finishEditing(false);
        external.open = false;
        player.reveal();
        focus(document.getElementById("toggle-play"));
      }
    };
  }
})();
