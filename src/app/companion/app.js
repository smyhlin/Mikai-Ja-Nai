"use strict";
const en = {
  catalogue: "Browse anime", search: "Search", searchPlaceholder: "Search titles or paste a Mikai link",
  popular: "Popular", results: "Search results", back: "Back to catalogue", synopsis: "Synopsis",
  previous: "Previous", next: "Next", loading: "Loading…", empty: "No titles found.",
  catalogueFailed: "The Mikai catalogue is unavailable. Try again in a moment.",
  invalidRequest: "The selection could not be opened.", busy: "Mikai is busy. Try again in a moment.",
  sessionEnded: "This playback session has ended.", storageFailed: "The PC could not create a temporary media folder.",
  offline: "Mikai Web is unreachable. Check that it is still running on your PC.",
  unlicensed: "No playable episodes are available for this title.",
  licensed: "This title is licensed. No playable episodes were supplied.",
  release: "Release", episode: "Episode", quality: "Source quality", upscale: "Upscaling",
  unprocessed: "Off", modelQuality: "AnimeJaNai · Quality", modelBalanced: "AnimeJaNai · Balanced",
  modelPerformance: "AnimeJaNai · Performance",
  modelMissing: "Install a TensorRT environment in Mikai’s Components settings to use AnimeJaNai.",
  modelFull: "The PC processes the entire episode with this profile before playback.",
  modelFast: "Playback can start as soon as the first segments are ready.",
  play: "Play episode", stop: "Stop", nextEpisode: "Next episode", episodeLabel: "Episode",
  resolving: "Finding the video…", downloading: "Fetching the source or encoder…",
  encoding: "Applying AnimeJaNai on the PC…", converting: "Preparing compatible video…",
  buffering: "Buffering the first segments…", pressPlay: "Ready. Tap Play in the video.",
  videoFailed: "The browser could not play this video. Try a different release or source quality.",
  external: "Open a video link", open: "Open",
  directNote: "Open a direct MP4 or HLS link in this browser.",
  invalidLink: "Enter a direct HTTP or HTTPS video link.", directVideo: "Direct video",
  resume: "Resume at", language: "Change language", searchLabel: "Search titles", playerLabel: "Episode player"
};
const uk = {
  catalogue: "Каталог аніме", search: "Пошук", searchPlaceholder: "Назва або посилання Mikai",
  popular: "Популярне", results: "Результати пошуку", back: "До каталогу", synopsis: "Опис",
  previous: "Назад", next: "Далі", loading: "Завантаження…", empty: "Тайтлів не знайдено.",
  catalogueFailed: "Каталог Mikai недоступний. Спробуйте ще раз за хвилину.",
  invalidRequest: "Не вдалося відкрити вибране.", busy: "Mikai зайнятий. Спробуйте ще раз за хвилину.",
  sessionEnded: "Цей сеанс відтворення завершився.", storageFailed: "Не вдалося створити тимчасову папку на ПК.",
  offline: "Mikai Web недоступний. Перевірте, чи він ще запущений на ПК.",
  unlicensed: "Для цього тайтлу немає доступних серій.",
  licensed: "Цей тайтл ліцензований. Серії недоступні.",
  release: "Реліз", episode: "Серія", quality: "Якість джерела", upscale: "Апскейл",
  unprocessed: "Вимкнено", modelQuality: "AnimeJaNai · Якість", modelBalanced: "AnimeJaNai · Баланс",
  modelPerformance: "AnimeJaNai · Швидкість",
  modelMissing: "Встановіть середовище TensorRT у розділі «Компоненти» в Mikai.",
  modelFull: "ПК підготує всю серію з вибраним профілем перед відтворенням.",
  modelFast: "Відтворення доступне одразу після підготовки перших сегментів.",
  play: "Відтворити серію", stop: "Зупинити", nextEpisode: "Наступна серія", episodeLabel: "Серія",
  resolving: "Шукаємо відео…", downloading: "Завантажуємо джерело або енкодер…",
  encoding: "Застосовуємо AnimeJaNai на ПК…", converting: "Готуємо сумісне відео…",
  buffering: "Буферизуємо перші сегменти…", pressPlay: "Готово. Натисніть «Відтворити» у відео.",
  videoFailed: "Браузеру не вдалося відтворити відео. Спробуйте інший реліз або якість.",
  external: "Відкрити посилання на відео", open: "Відкрити",
  directNote: "Відкрийте пряме посилання MP4 або HLS у цьому браузері.",
  invalidLink: "Введіть пряме посилання HTTP або HTTPS.", directVideo: "Відео за посиланням",
  resume: "Продовжити з", language: "Змінити мову", searchLabel: "Пошук за назвою", playerLabel: "Плеєр"
};
const el = id => document.getElementById(id);
const video = el("video");
const screen = el("screen");
const screenHome = el("playback");
const release = el("release");
const episode = el("episode");
const model = el("model");
const stop = el("stop");
const nextEpisode = el("next-episode");
const storage = {
  read(key) { try { return localStorage.getItem(key); } catch { return null; } },
  write(key, value) { try { localStorage.setItem(key, value); } catch { /* private browser */ } }
};
let locale = storage.read("mikai-web-language") || (navigator.language.startsWith("uk") ? "uk" : "en");
let details = null;
let results = null;
let query = "";
let page = 1;
let routeVersion = 0;
let playbackVersion = 0;
let playbackId = "";
let playing = null;
let hls = null;
let mediaUrl = "";
let saveAt = 0;
let renderedRoute = null;
const t = key => (locale === "uk" ? uk : en)[key] || en[key] || key;

function applyLocale() {
  document.documentElement.lang = locale;
  el("language").textContent = locale === "uk" ? "EN" : "UA";
  el("language").setAttribute("aria-label", t("language"));
  el("query").setAttribute("aria-label", t("searchLabel"));
  video.setAttribute("aria-label", t("playerLabel"));
  document.querySelectorAll("[data-text]").forEach(node => { node.textContent = t(node.dataset.text); });
  document.querySelectorAll("[data-placeholder]").forEach(node => { node.placeholder = t(node.dataset.placeholder); });
  if (results) renderResults(results);
  if (details) {
    modelNote();
    renderEpisodes(episode.value);
  }
  for (const id of ["catalogue-status", "title-status", "player-status", "external-status"]) {
    const node = el(id);
    if (node.dataset.key) node.textContent = t(node.dataset.key);
  }
  if (playing) el("now-playing").textContent = playbackLabel();
}

function status(id, key = "", raw = false) {
  const node = el(id);
  node.dataset.key = raw ? "" : key;
  node.textContent = key ? (raw ? key : t(key)) : "";
}

async function request(route, params = {}, method = "GET") {
  const query = Object.entries(params).map(([key, value]) =>
    encodeURIComponent(key) + "=" + encodeURIComponent(value)).join("&");
  let response;
  try {
    response = await fetch("api/" + route + "?" + query, {
      method, cache: "no-store", credentials: "omit", headers: {"X-Mikai-Companion": "1"}
    });
  } catch { throw new Error("offline"); }
  const body = await response.json().catch(() => ({}));
  if (!response.ok) throw new Error(body.error || "invalidRequest");
  return body;
}

function make(tag, text, className) {
  const node = document.createElement(tag);
  if (text) node.textContent = text;
  if (className) node.className = className;
  return node;
}

function renderResults(data) {
  el("results-heading").textContent = t(query ? "results" : "popular");
  const rows = data.items.map(item => {
    const card = make("a", "", "card");
    card.href = "#title/" + encodeURIComponent(item.ref);
    const frame = make("div", "", "card-image");
    if (item.poster) {
      const img = make("img");
      img.src = item.poster;
      img.alt = "";
      img.loading = "lazy";
      img.addEventListener("error", () => img.remove());
      frame.append(img);
    }
    const copy = make("div", "", "card-copy");
    copy.append(make("p", item.title || item.ref, "card-title"));
    if (item.year) copy.append(make("p", item.year, "card-year"));
    card.append(frame, copy);
    return card;
  });
  el("results").replaceChildren(...rows);
  el("pages").hidden = data.pages < 2;
  el("page").textContent = data.page + " / " + data.pages;
  el("previous").disabled = data.page <= 1;
  el("next").disabled = data.page >= data.pages;
  status("catalogue-status", data.items.length ? "" : "empty");
}

async function search() {
  const version = ++routeVersion;
  status("catalogue-status", "loading");
  el("results").replaceChildren();
  el("pages").hidden = true;
  results = null;
  try {
    const found = await request("search", {q: query, page});
    if (version !== routeVersion) return;
    results = found;
    renderResults(found);
  } catch (error) {
    if (version === routeVersion) status("catalogue-status", error.message);
  }
}

function titleFromLink(text) {
  try {
    const url = new URL(text);
    if (!["www.mikai.me", "mikai.me"].includes(url.hostname) ||
        !["https:", "http:"].includes(url.protocol) || url.username || url.password) return "";
    const match = /^\/anime\/([^/]+)\/?$/.exec(url.pathname);
    return match ? decodeURIComponent(match[1]) : "";
  } catch { return ""; }
}

function setTitle() {
  el("title").textContent = details.title || details.ref;
  el("original").textContent = details.original === details.title ? "" : details.original;
  el("title-meta").textContent = [details.format, details.studio].filter(Boolean).join(" · ");
  el("description").textContent = details.description;
  el("synopsis").hidden = !details.description;
  el("poster").hidden = !details.poster;
  if (details.poster) el("poster").src = details.poster;
  else el("poster").removeAttribute("src");
  el("title-content").hidden = false;
  el("play-form").hidden = !details.releases.length;
  if (!details.releases.length) status("player-status", details.licensed ? "licensed" : "unlicensed");
  else status("player-status");
  release.replaceChildren(...details.releases.map((item, index) => {
    const option = make("option", item.name || item.kind || String(index + 1));
    option.value = item.id;
    return option;
  }));
  const savedRelease = storage.read("mikai-release:" + details.ref);
  if (savedRelease && details.releases.some(item => item.id === savedRelease)) release.value = savedRelease;
  model.value = "";
  model.disabled = !details.upscale;
  renderEpisodes();
  modelNote();
}

function currentRelease() { return details?.releases.find(item => item.id === release.value); }
function currentEpisodes() { return currentRelease()?.episodes || []; }

function renderEpisodes(selected = "") {
  const episodes = currentEpisodes();
  episode.replaceChildren(...episodes.map(item => {
    const label = t("episodeLabel") + " " + item.number;
    const option = make("option", item.label && item.label !== item.number ? label + " · " + item.label : label);
    option.value = item.number;
    return option;
  }));
  if (!selected && details) selected = storage.read("mikai-episode:" + details.ref + ":" + release.value);
  if (selected && episodes.some(item => item.number === selected)) episode.value = selected;
  updateNext();
}

function modelNote() {
  el("model-note").textContent = t(!details?.upscale ? "modelMissing" : model.value ? "modelFull" : "modelFast");
}

async function navigate() {
  const route = location.hash;
  if (renderedRoute === route) return;
  renderedRoute = route;
  const isTitle = route.startsWith("#title/");
  el("catalogue").hidden = isTitle;
  el("title-view").hidden = !isTitle;
  const version = ++routeVersion;
  if (playing?.ref) { saveProgress(); clearPlayback(true); }
  details = null;
  el("play").disabled = false;
  if (!isTitle) {
    if (results) renderResults(results);
    else await search();
    return;
  }
  el("title-content").hidden = true;
  status("title-status", "loading");
  window.scrollTo(0, 0);
  try {
    const ref = decodeURIComponent(route.slice(7));
    const found = await request("title", {ref});
    if (version !== routeVersion) return;
    details = found;
    status("title-status");
    setTitle();
    el("title").setAttribute("tabindex", "-1");
    el("title").focus({preventScroll: true});
  } catch (error) {
    if (version === routeVersion) status("title-status", error.message || "invalidRequest");
  }
}

function updateNext() {
  const episodes = currentEpisodes();
  const index = episodes.findIndex(item => item.number === playing?.episode);
  nextEpisode.hidden = !playing?.ref || playing.release !== release.value || index < 0 ||
    index + 1 >= episodes.length || !mediaUrl;
}

function playbackLabel() {
  if (!playing?.ref) return t("directVideo");
  return (details?.title || playing.ref) + " · " + t("episodeLabel") + " " + playing.episode;
}

function detachVideo() {
  if (hls) { hls.destroy(); hls = null; }
  video.pause();
  video.removeAttribute("src");
  video.load();
  screen.hidden = true;
  el("resume").hidden = true;
  mediaUrl = "";
}

function clearPlayback(revoke) {
  ++playbackVersion;
  if (revoke && playbackId) request("stop", {id: playbackId}, "POST").catch(() => {});
  detachVideo();
  playbackId = "";
  playing = null;
  stop.hidden = true;
  nextEpisode.hidden = true;
}

function attachVideo(url, statusId) {
  const nativeHls = video.canPlayType("application/vnd.apple.mpegurl");
  if (new URL(url).pathname.toLowerCase().endsWith(".m3u8") && !nativeHls && window.Hls?.isSupported()) {
    hls = new Hls({startPosition: playing?.ref ? 0 : -1, maxBufferLength: 24, maxMaxBufferLength: 45});
    hls.on(Hls.Events.ERROR, (_name, error) => {
      if (error.fatal) status(statusId, "videoFailed");
    });
    hls.loadSource(url);
    hls.attachMedia(video);
  } else {
    video.src = url;
  }
  el("now-playing").textContent = playbackLabel();
  mediaUrl = url;
  screen.hidden = false;
  updateNext();
  status(statusId, "pressPlay");
  video.play().catch(() => {});
  screen.scrollIntoView({block: "nearest"});
}

async function startEpisode() {
  if (!details || !episode.value || !release.value) return;
  saveProgress();
  const previous = playbackId;
  const selection = {ref: details.ref, release: release.value, episode: episode.value,
    height: el("height").value, model: model.value, previous};
  const version = ++playbackVersion;
  detachVideo();
  screenHome.prepend(screen);
  playing = selection;
  nextEpisode.hidden = true;
  stop.hidden = false;
  el("play").disabled = true;
  status("player-status", "resolving");
  try {
    const result = await request("play", selection, "POST");
    if (version !== playbackVersion) {
      request("stop", {id: result.id}, "POST").catch(() => {});
      return;
    }
    playbackId = result.id;
    storage.write("mikai-release:" + selection.ref, selection.release);
    storage.write("mikai-episode:" + selection.ref + ":" + selection.release, selection.episode);
    await monitor(result.id, version);
  } catch (error) {
    if (version === playbackVersion) status("player-status", error.message);
  } finally {
    if (version === playbackVersion) el("play").disabled = false;
  }
}

async function monitor(id, version) {
  const phases = ["resolving", "downloading", "encoding", "converting", "buffering"];
  while (version === playbackVersion) {
    const state = await request("state", {id});
    if (version !== playbackVersion) return;
    if (state.error) {
      detachVideo();
      status("player-status", state.error, true);
      return;
    }
    if (state.ready) {
      if (!mediaUrl) {
        attachVideo(state.url, "player-status");
        el("play").disabled = false;
      }
    } else {
      status("player-status", phases[state.phase] || "resolving");
    }
    if (state.finished) return;
    await new Promise(resolve => setTimeout(resolve, state.ready ? 1800 : 500));
  }
}

function progressKey() {
  if (!playing?.ref) return "";
  return "mikai-progress:" + [playing.ref, playing.release, playing.episode].map(encodeURIComponent).join("/");
}

function offerResume() {
  if (!progressKey()) return;
  const offset = Number(storage.read(progressKey()));
  if (offset < 20 || !Number.isFinite(offset)) return;
  const resume = el("resume");
  const seconds = Math.trunc(offset);
  resume.textContent = t("resume") + " " + Math.trunc(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0");
  resume.hidden = false;
}

function saveProgress() {
  const key = progressKey();
  if (!key || !Number.isFinite(video.currentTime) || video.currentTime < 20 ||
      !el("resume").hidden || !mediaUrl) return;
  const done = Number.isFinite(video.duration) && video.duration - video.currentTime < 8;
  storage.write(key, done ? 0 : video.currentTime);
}

function openExternal(event) {
  event.preventDefault();
  const entered = el("external-url").value.trim();
  const ref = titleFromLink(entered);
  if (ref) { location.hash = "#title/" + encodeURIComponent(ref); return; }
  let url;
  try { url = new URL(entered); } catch { status("external-status", "invalidLink"); return; }
  if (!["http:", "https:"].includes(url.protocol) || url.username || url.password) {
    status("external-status", "invalidLink");
    return;
  }
  clearPlayback(true);
  el("play").disabled = false;
  playing = {};
  el("external").append(screen);
  attachVideo(url.href, "external-status");
}

el("search-form").addEventListener("submit", event => {
  event.preventDefault();
  const entered = el("query").value.trim();
  const ref = titleFromLink(entered);
  if (ref) { location.hash = "#title/" + encodeURIComponent(ref); return; }
  query = entered;
  page = 1;
  search();
});
el("previous").addEventListener("click", () => { if (page > 1) { --page; search(); } });
el("next").addEventListener("click", () => { if (results && page < results.pages) { ++page; search(); } });
el("language").addEventListener("click", () => {
  locale = locale === "uk" ? "en" : "uk";
  storage.write("mikai-web-language", locale);
  applyLocale();
});
release.addEventListener("change", () => renderEpisodes());
model.addEventListener("change", modelNote);
el("play-form").addEventListener("submit", event => { event.preventDefault(); startEpisode(); });
el("link-form").addEventListener("submit", openExternal);
stop.addEventListener("click", () => {
  saveProgress();
  clearPlayback(true);
  el("play").disabled = false;
  status("player-status");
});
nextEpisode.addEventListener("click", () => {
  const episodes = currentEpisodes();
  const index = episodes.findIndex(item => item.number === playing?.episode);
  if (index < 0 || index + 1 >= episodes.length) return;
  saveProgress();
  episode.value = episodes[index + 1].number;
  startEpisode();
});
el("airplay").addEventListener("click", () => video.webkitShowPlaybackTargetPicker?.());
el("resume").addEventListener("click", () => {
  const offset = Number(storage.read(progressKey()));
  const ranges = video.seekable;
  if (!ranges.length || offset < ranges.start(0) || offset > ranges.end(ranges.length - 1)) {
    status("player-status", "buffering");
    return;
  }
  video.currentTime = offset;
  el("resume").hidden = true;
  video.play().catch(() => {});
});
video.addEventListener("loadedmetadata", offerResume);
video.addEventListener("timeupdate", () => {
  if (Date.now() >= saveAt) { saveAt = Date.now() + 5000; saveProgress(); }
});
video.addEventListener("pause", saveProgress);
video.addEventListener("ended", () => { if (progressKey()) storage.write(progressKey(), 0); });
video.addEventListener("playing", () => status(playing?.ref ? "player-status" : "external-status"));
video.addEventListener("error", () => { if (mediaUrl) status(playing?.ref ? "player-status" : "external-status", "videoFailed"); });
el("airplay").hidden = !video.webkitShowPlaybackTargetPicker;
window.addEventListener("hashchange", navigate);
applyLocale();
navigate();
