"use strict";

const en = {
  skip: "Skip to content", catalogue: "Find something to get lost in.", yourScreen: "Your next episode",
  catalogueNote: "Explore Mikai, choose your release, and watch right here.",
  search: "Search", searchPlaceholder: "Search titles or paste a Mikai link",
  popular: "Popular now", results: "Search results", discover: "Discover", back: "Back to catalogue",
  synopsis: "Synopsis", previous: "Previous", next: "Next", loading: "Loading…", empty: "No titles found. Try another name.",
  catalogueFailed: "The Mikai catalogue is unavailable. Try again in a moment.",
  invalidRequest: "The selection could not be opened.", busy: "Mikai is busy. Try again in a moment.",
  playbackBusy: "Another playback is already active. Stop it on its page, or restart Mikai Web on the PC.",
  requestConflict: "This playback request no longer matches its saved selection. Stop it, then choose the episode again.",
  storageUnavailable: "This browser cannot save the playback session. Allow site storage, then try again.",
  secureRandomUnavailable: "This browser cannot create a secure playback session. Try an up-to-date browser.",
  stopping: "Stopping on the PC…", retryStop: "Retry stop",
  stopFailed: "Stop was not confirmed by the PC. Playback is paused here. Retry stop to finish cancelling the PC job.",
  sessionEnded: "This playback session has ended. Choose Play episode to start again.",
  storageFailed: "The PC could not create a temporary media folder.",
  offline: "Mikai Web is unreachable. Check that it is still running on your PC.",
  timeout: "The PC took too long to respond. Check your connection and try again.",
  unlicensed: "No playable episodes are available for this title.",
  licensed: "This title is licensed. No playable episodes were supplied.",
  release: "Release", episode: "Episode", quality: "Source quality", upscale: "Upscaling",
  unprocessed: "Off · quick start", modelQuality: "AnimeJaNai · Quality", modelBalanced: "AnimeJaNai · Balanced",
  modelPerformance: "AnimeJaNai · Performance",
  modelMissing: "Quick start is available. To upscale, install a TensorRT environment in Mikai’s Components settings.",
  modelFull: "The PC processes the entire episode with this profile before playback. Preparation can take a while.",
  modelFast: "Start with the first ready segments. The PC continues preparing the video while you watch.",
  play: "Play episode", stop: "Stop", cancel: "Cancel preparation", nextEpisode: "Next episode",
  previousEpisode: "Previous episode", episodeLabel: "Episode", episodes: "episodes",
  resolving: "Finding the video…", downloading: "Fetching the source or encoder…",
  encoding: "Applying AnimeJaNai on the PC…", converting: "Preparing compatible video…",
  buffering: "Buffering the first segments…", pressPlay: "Ready. Tap Play in the video to start.",
  videoFailed: "This video could not be played. Try again, or choose a different release or source quality.",
  hlsUnsupported: "This browser cannot play HLS. Try Safari, Chrome, Edge, or Firefox with media support.",
  waitingForBuffer: "This point is not ready yet. The PC is still preparing the video.",
  external: "Have a video link?", directFormats: "MP4 · HLS", open: "Open",
  directNote: "Open a direct MP4 or HLS link. The source must allow playback in this browser.",
  invalidLink: "Enter a direct HTTP or HTTPS video link.", directVideo: "Direct video",
  resume: "Resume at", resumeNote: "You have a saved place in this episode.", startOver: "Start over",
  language: "Change language", searchLabel: "Search titles", playerLabel: "Episode player", directLabel: "Direct video URL",
  retry: "Try again", showPopular: "Show popular", clearHistory: "Clear history", continueWatching: "Continue watching",
  nowPlaying: "Now playing", speed: "Playback speed", pip: "Picture in picture", fullscreen: "Fullscreen",
  makeItYours: "Set up your episode", watch: "Watch", autoNext: "Play next episode automatically",
  allEpisodes: "All episodes", sessionNote: "Keep Mikai running on your PC while you watch.",
  connecting: "Connecting", connected: "Connected to PC", disconnected: "PC unreachable",
  monitorRetry: "Connection interrupted. Reconnecting to the PC…", stopped: "Playback stopped.",
  presentationFailed: "This display mode is unavailable. You can keep watching in the page.",
  elapsed: "elapsed", ready: "Ready", preparing: "Preparing your episode", finished: "Episode finished.",
  continueAt: "Continue at", chooseEpisode: "Choose an episode", qualityNote: "Requested quality is used when available."
};
const uk = {
  skip: "Перейти до вмісту", catalogue: "Знайдіть аніме для себе.", yourScreen: "Ваша наступна серія",
  catalogueNote: "Переглядайте Mikai, вибирайте реліз і дивіться просто тут.",
  search: "Пошук", searchPlaceholder: "Назва або посилання Mikai",
  popular: "Популярне зараз", results: "Результати пошуку", discover: "Відкривайте нове", back: "До каталогу",
  synopsis: "Опис", previous: "Назад", next: "Далі", loading: "Завантаження…", empty: "Тайтлів не знайдено. Спробуйте іншу назву.",
  catalogueFailed: "Каталог Mikai недоступний. Спробуйте ще раз за хвилину.",
  invalidRequest: "Не вдалося відкрити вибране.", busy: "Mikai зайнятий. Спробуйте ще раз за хвилину.",
  playbackBusy: "Інше відтворення вже активне. Зупиніть його на відповідній сторінці або перезапустіть Mikai Web на ПК.",
  requestConflict: "Цей запит більше не відповідає збереженому вибору. Зупиніть його й виберіть серію знову.",
  storageUnavailable: "Браузер не може зберегти сеанс відтворення. Дозвольте сховище сайту й спробуйте ще раз.",
  secureRandomUnavailable: "Браузер не може створити захищений сеанс відтворення. Спробуйте сучасний браузер.",
  stopping: "Зупиняємо на ПК…", retryStop: "Повторити зупинку",
  stopFailed: "ПК не підтвердив зупинку. Тут відтворення призупинено. Повторіть зупинку, щоб скасувати завдання на ПК.",
  sessionEnded: "Цей сеанс відтворення завершився. Натисніть «Відтворити серію», щоб почати знову.",
  storageFailed: "Не вдалося створити тимчасову папку на ПК.",
  offline: "Mikai Web недоступний. Перевірте, чи він ще запущений на ПК.",
  timeout: "ПК надто довго не відповідає. Перевірте з’єднання і спробуйте ще раз.",
  unlicensed: "Для цього тайтлу немає доступних серій.",
  licensed: "Цей тайтл ліцензований. Серії недоступні.",
  release: "Реліз", episode: "Серія", quality: "Якість джерела", upscale: "Апскейл",
  unprocessed: "Вимкнено · швидкий старт", modelQuality: "AnimeJaNai · Якість", modelBalanced: "AnimeJaNai · Баланс",
  modelPerformance: "AnimeJaNai · Швидкість",
  modelMissing: "Швидкий старт доступний. Для апскейлу встановіть середовище TensorRT у розділі «Компоненти» Mikai.",
  modelFull: "ПК обробить усю серію з цим профілем перед відтворенням. Підготовка може тривати певний час.",
  modelFast: "Почніть перегляд, щойно будуть готові перші сегменти. ПК продовжить підготовку під час перегляду.",
  play: "Відтворити серію", stop: "Зупинити", cancel: "Скасувати підготовку", nextEpisode: "Наступна серія",
  previousEpisode: "Попередня серія", episodeLabel: "Серія", episodes: "серій",
  resolving: "Шукаємо відео…", downloading: "Завантажуємо джерело або енкодер…",
  encoding: "Застосовуємо AnimeJaNai на ПК…", converting: "Готуємо сумісне відео…",
  buffering: "Буферизуємо перші сегменти…", pressPlay: "Готово. Натисніть «Відтворити» у відео.",
  videoFailed: "Не вдалося відтворити відео. Спробуйте ще раз або виберіть інший реліз чи якість.",
  hlsUnsupported: "Цей браузер не підтримує HLS. Спробуйте Safari, Chrome, Edge або Firefox із підтримкою медіа.",
  waitingForBuffer: "Цей момент ще не готовий. ПК продовжує підготовку відео.",
  external: "Маєте посилання на відео?", directFormats: "MP4 · HLS", open: "Відкрити",
  directNote: "Відкрийте пряме посилання MP4 або HLS. Джерело має дозволяти відтворення в цьому браузері.",
  invalidLink: "Введіть пряме посилання HTTP або HTTPS.", directVideo: "Відео за посиланням",
  resume: "Продовжити з", resumeNote: "Для цієї серії збережено місце перегляду.", startOver: "Почати спочатку",
  language: "Змінити мову", searchLabel: "Пошук за назвою", playerLabel: "Плеєр", directLabel: "Пряме посилання на відео",
  retry: "Спробувати ще раз", showPopular: "До популярного", clearHistory: "Очистити історію", continueWatching: "Продовжити перегляд",
  nowPlaying: "Зараз у плеєрі", speed: "Швидкість відтворення", pip: "Картинка в картинці", fullscreen: "На весь екран",
  makeItYours: "Налаштуйте перегляд", watch: "Дивитися", autoNext: "Автоматично відтворювати наступну серію",
  allEpisodes: "Усі серії", sessionNote: "Залишайте Mikai запущеним на ПК під час перегляду.",
  connecting: "З’єднання", connected: "Підключено до ПК", disconnected: "ПК недоступний",
  monitorRetry: "З’єднання перервано. Підключаємося до ПК…", stopped: "Відтворення зупинено.",
  presentationFailed: "Цей режим показу недоступний. Продовжуйте перегляд на сторінці.",
  elapsed: "минуло", ready: "Готово", preparing: "Готуємо вашу серію", finished: "Серію завершено.",
  continueAt: "Продовжити з", chooseEpisode: "Виберіть серію", qualityNote: "Вибрана якість використовується, якщо вона доступна."
};
const el = id => document.getElementById(id);
const video = el("video");
const screen = el("screen");
const session = el("player-session");
const release = el("release");
const episode = el("episode");
const model = el("model");
const storage = {
  read(key) { try { return localStorage.getItem(key); } catch { return null; } },
  write(key, value) { try { localStorage.setItem(key, String(value)); } catch { /* Storage can be disabled in private browsing. */ } },
  remove(key) { try { localStorage.removeItem(key); } catch { /* Storage is optional. */ } }
};
const t = key => (locale === "uk" ? uk : en)[key] || en[key] || key;
const phases = ["resolving", "downloading", "encoding", "converting", "buffering"];
const validRef = value => typeof value === "string" && /^[A-Za-z0-9][A-Za-z0-9_~.:-]{0,127}$/.test(value);
const cache = new Map();
let locale = storage.read("mikai-web-language");
if (!["uk", "en"].includes(locale)) locale = navigator.language.startsWith("uk") ? "uk" : "en";
let details = null;
let results = null;
let query = "";
let page = 1;
let lastBrowse = storage.read("mikai-web-browse") || "#";
let routeVersion = 0;
let routeController = null;
let renderedRoute = null;
let playbackVersion = 0;
let pollController = null;
let playbackId = "";
let commandQueue = Promise.resolve();
let ownedReceipt = null;
let stopping = false;
let stopInFlight = false;
let stopPromise = null;
let playing = null;
let hls = null;
let mediaUrl = "";
let mediaFinished = false;
let completionHandled = false;
let preparing = false;
let phase = "resolving";
let preparationStarted = 0;
let preparationTimer = 0;
let pendingResume = 0;
let resumeOffered = false;
let saveAt = 0;
let connection = "connecting";
let directUrl = "";
const receiptKey = "mikai-web-owner:" + location.pathname;

function rememberReceipt(receipt, required = false) {
  try { sessionStorage.setItem(receiptKey, JSON.stringify(receipt)); }
  catch { if (required) throw new Error("storageUnavailable"); }
  ownedReceipt = receipt;
  playbackId = receipt.id;
}

function forgetReceipt(expectedId = "") {
  if (expectedId && ownedReceipt?.id !== expectedId) return;
  ownedReceipt = null;
  playbackId = "";
  try { sessionStorage.removeItem(receiptKey); } catch { /* Storage is optional for browsing. */ }
}

function newRequestId() {
  const bytes = new Uint8Array(16);
  if (!window.crypto?.getRandomValues) throw new Error("secureRandomUnavailable");
  window.crypto.getRandomValues(bytes);
  return Array.from(bytes, byte => byte.toString(16).padStart(2, "0")).join("");
}

function restorePlayback() {
  let receipt;
  try { receipt = JSON.parse(sessionStorage.getItem(receiptKey) || "null"); } catch { return; }
  const selection = receipt?.selection;
  if (!receipt || typeof receipt.id !== "string" || !receipt.id || receipt.id.length > 128 ||
      !validRef(selection?.ref) || typeof selection.release !== "string" ||
      typeof selection.episode !== "string" || !Array.isArray(selection.episodes) ||
      (receipt.pending && !/^[a-f0-9]{32}$/.test(receipt.requestId || ""))) {
    forgetReceipt();
    return;
  }
  ownedReceipt = receipt;
  playbackId = receipt.id;
  playing = selection;
  if (receipt.stopping) { stopPlayback(); return; }
  recoverPlayback(receipt);
}

function watchReceipt(receipt, version, signal) {
  monitor(receipt.id, version, signal).catch(error => {
    if (version !== playbackVersion || error.name === "AbortError") return;
    if (error.message === "sessionEnded") forgetReceipt(receipt.id);
    playbackFailure(error.message);
  });
}

async function acceptReceipt(receipt) {
  if (!receipt.pending) return;
  receipt.submitted = true;
  if (ownedReceipt?.id === receipt.id) rememberReceipt(receipt, true);
  const selection = receipt.selection;
  const result = await request("play", {ref: selection.ref, release: selection.release,
    episode: selection.episode, height: selection.height, model: selection.model,
    previous: receipt.previous || "", requestId: receipt.requestId}, "POST");
  if (result.id !== receipt.id) throw new Error("invalidRequest");
  receipt.pending = false;
  receipt.previous = "";
  if (ownedReceipt?.id === receipt.id) rememberReceipt(receipt);
}

function recoverPlayback(receipt) {
  const version = ++playbackVersion;
  pollController?.abort();
  pollController = new AbortController();
  const signal = pollController.signal;
  playing = receipt.selection;
  stopping = false;
  el("retry-playback").hidden = true;
  status("player-status");
  setPreparing(true);
  placeSession();
  queueCommand(async () => {
    if (version !== playbackVersion) return;
    await acceptReceipt(receipt);
    if (version !== playbackVersion) return;
    watchReceipt(receipt, version, signal);
  }).catch(error => {
    if (version !== playbackVersion) return;
    if (error.message === "sessionEnded") forgetReceipt(receipt.id);
    playbackFailure(error.message);
  });
}

function make(tag, text = "", className = "") {
  const node = document.createElement(tag);
  if (text !== "") node.textContent = String(text);
  if (className) node.className = className;
  return node;
}

function clock(seconds) {
  seconds = Math.max(0, Math.trunc(Number(seconds) || 0));
  const hours = Math.trunc(seconds / 3600);
  const minutes = Math.trunc(seconds / 60) % 60;
  return (hours ? hours + ":" + String(minutes).padStart(2, "0") : minutes) +
    ":" + String(seconds % 60).padStart(2, "0");
}

function status(id, key = "", {raw = false, error = false} = {}) {
  const node = el(id);
  node.dataset.key = raw ? "" : key;
  node.dataset.error = String(error);
  node.textContent = key ? (raw ? key : t(key)) : "";
}

function setConnection(state) {
  connection = state;
  el("connection").dataset.state = state;
  el("connection-label").textContent = t(state === "ready" ? "connected" : state === "offline" ? "disconnected" : "connecting");
}

function applyLocale() {
  document.documentElement.lang = locale;
  document.querySelectorAll("[data-text]").forEach(node => { node.textContent = t(node.dataset.text); });
  document.querySelectorAll("[data-placeholder]").forEach(node => { node.placeholder = t(node.dataset.placeholder); });
  el("language").textContent = locale === "uk" ? "EN" : "UA";
  for (const [id, key] of [["language", "language"], ["query", "searchLabel"], ["video", "playerLabel"],
    ["external-url", "directLabel"], ["speed", "speed"], ["fullscreen", "fullscreen"]]) el(id).setAttribute("aria-label", t(key));
  el("height").title = t("qualityNote");
  document.querySelectorAll("[role=status]").forEach(node => {
    if (node.dataset.key) node.textContent = t(node.dataset.key);
  });
  setConnection(connection);
  if (results) renderResults(results);
  if (details) { renderEpisodes(episode.value); modelNote(); }
  if (playing) el("now-playing").textContent = playbackLabel();
  el("stop").textContent = t(stopInFlight ? "stopping" : stopping ? "retryStop" : preparing ? "cancel" : "stop");
  if (pendingResume) showResume();
  updatePreparation();
  renderRecent();
}

async function request(route, params = {}, method = "GET", signal = undefined) {
  const controller = new AbortController();
  const abort = () => controller.abort();
  if (signal?.aborted) controller.abort();
  else signal?.addEventListener("abort", abort, {once: true});
  let timedOut = false;
  const timer = setTimeout(() => { timedOut = true; controller.abort(); }, 15000);
  try {
    const search = new URLSearchParams(params);
    const response = await fetch("api/" + route + "?" + search, {
      method, cache: "no-store", credentials: "omit",
      headers: {"X-Mikai-Companion": "1"}, signal: controller.signal
    });
    const body = await response.json().catch(() => null);
    if (!response.ok) {
      const key = response.status === 409 && body?.error === "busy" ? "playbackBusy" :
        body?.error || (response.status === 404 ? "sessionEnded" : "invalidRequest");
      throw new Error(Object.prototype.hasOwnProperty.call(en, key) ? key : "invalidRequest");
    }
    if (!body || typeof body !== "object") throw new Error("invalidRequest");
    setConnection("ready");
    return body;
  } catch (error) {
    if (signal?.aborted) throw new DOMException("Aborted", "AbortError");
    if (timedOut) { setConnection("offline"); throw new Error("timeout"); }
    if (error instanceof TypeError || error.name === "AbortError") {
      setConnection("offline");
      throw new Error("offline");
    }
    throw error;
  } finally {
    clearTimeout(timer);
    signal?.removeEventListener("abort", abort);
  }
}

function browseRoute(search = "", number = 1) {
  return !search && number === 1 ? "#" : "#browse?" + new URLSearchParams({q: search, page: number});
}

function parseBrowse(route) {
  const params = new URLSearchParams(route.startsWith("#browse?") ? route.slice(8) : "");
  const number = Number(params.get("page") || 1);
  return {query: (params.get("q") || "").slice(0, 120), page: Number.isInteger(number) ? Math.min(100, Math.max(1, number)) : 1};
}

function go(route) {
  if ((location.hash || "#") === route) navigate(true);
  else location.hash = route;
}

function titleFromLink(text) {
  try {
    const url = new URL(text);
    if (!["www.mikai.me", "mikai.me"].includes(url.hostname) ||
        !["https:", "http:"].includes(url.protocol) || url.username || url.password) return "";
    const match = /^\/anime\/([^/]+)\/?$/.exec(url.pathname);
    const ref = match ? decodeURIComponent(match[1]) : "";
    return validRef(ref) ? ref : "";
  } catch { return ""; }
}

function renderSkeleton() {
  el("results").replaceChildren(...Array.from({length: 8}, () => {
    const card = make("div", "", "card card-skeleton");
    card.setAttribute("aria-hidden", "true");
    card.append(make("div", "", "card-image"), make("div", "", "skeleton-line"));
    return card;
  }));
}

function renderResults(data) {
  el("results-heading").textContent = t(query ? "results" : "popular");
  el("results-context").textContent = query ? "“" + query + "”" : t("discover");
  el("clear-search").hidden = !query;
  const rows = data.items.map(item => {
    const card = make("a", "", "card");
    card.href = "#title/" + encodeURIComponent(item.ref);
    const frame = make("div", "", "card-image");
    if (item.poster) {
      const img = make("img");
      img.src = item.poster;
      img.alt = "";
      img.loading = "lazy";
      img.decoding = "async";
      img.referrerPolicy = "no-referrer";
      img.addEventListener("error", () => img.remove(), {once: true});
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

async function search(version, signal, force) {
  const key = query + "\n" + page;
  el("retry-catalogue").hidden = true;
  el("clear-search").hidden = !query;
  el("results-heading").textContent = t(query ? "results" : "popular");
  el("results-context").textContent = query ? "“" + query + "”" : t("discover");
  if (!force && cache.has(key)) {
    results = cache.get(key);
    renderResults(results);
    return;
  }
  results = null;
  status("catalogue-status", "loading");
  renderSkeleton();
  el("results").setAttribute("aria-busy", "true");
  el("pages").hidden = true;
  try {
    const found = await request("search", {q: query, page}, "GET", signal);
    if (version !== routeVersion) return;
    if (!Array.isArray(found.items)) throw new Error("catalogueFailed");
    found.items = found.items.filter(item => validRef(item?.ref));
    found.page = page;
    found.pages = Math.max(page, Math.min(100, Number(found.pages) || page));
    results = found;
    cache.set(key, found);
    if (cache.size > 8) cache.delete(cache.keys().next().value);
    renderResults(found);
  } catch (error) {
    if (version !== routeVersion || error.name === "AbortError") return;
    el("results").replaceChildren();
    status("catalogue-status", error.message, {error: true});
    el("retry-catalogue").hidden = false;
  } finally {
    if (version === routeVersion) el("results").setAttribute("aria-busy", "false");
  }
}

function currentRelease() { return details?.releases.find(item => item.id === release.value); }
function currentEpisodes() { return currentRelease()?.episodes || []; }

function setTitle() {
  el("title").textContent = details.title || details.ref;
  document.title = (details.title || details.ref) + " · Mikai Web";
  el("original").textContent = details.original === details.title ? "" : details.original || "";
  el("title-meta").textContent = [details.format, details.studio].filter(Boolean).join(" · ");
  el("description").textContent = details.description || "";
  el("synopsis").hidden = !details.description;
  el("poster").hidden = !details.poster;
  if (details.poster) el("poster").src = details.poster;
  else el("poster").removeAttribute("src");
  el("title-content").hidden = false;
  el("play-form").hidden = !details.releases.length;
  status("availability", details.releases.length ? "" : details.licensed ? "licensed" : "unlicensed");
  release.replaceChildren(...details.releases.map((item, index) => {
    const option = make("option", item.name || item.kind || String(index + 1));
    option.value = item.id;
    return option;
  }));
  const savedRelease = playing?.ref === details.ref ? playing.release : storage.read("mikai-release:" + details.ref);
  if (details.releases.some(item => item.id === savedRelease)) release.value = savedRelease;
  model.value = playing?.ref === details.ref ? playing.model : "";
  if (!details.upscale) model.value = "";
  model.disabled = !details.upscale;
  renderEpisodes(playing?.ref === details.ref ? playing.episode : "");
  modelNote();
  placeSession();
}

function renderEpisodes(selected = "") {
  const episodes = currentEpisodes();
  episode.replaceChildren(...episodes.map(item => {
    const label = t("episodeLabel") + " " + item.number;
    const option = make("option", item.label && item.label !== item.number ? label + " · " + item.label : label);
    option.value = item.number;
    return option;
  }));
  if (!selected && details) selected = storage.read("mikai-episode:" + details.ref + ":" + release.value);
  if (episodes.some(item => item.number === selected)) episode.value = selected;
  el("episode-count").textContent = episodes.length ? episodes.length + " " + t("episodes") : "";
  el("episode-browser").hidden = !episodes.length;
  el("play").disabled = !episodes.length || preparing || stopping || !!ownedReceipt?.pending;
  el("episode-grid").replaceChildren(...episodes.map(item => {
    const button = make("button", item.number);
    button.type = "button";
    button.dataset.episode = item.number;
    button.title = item.label && item.label !== item.number ? item.label : t("episodeLabel") + " " + item.number;
    button.setAttribute("aria-label", t("episodeLabel") + " " + item.number);
    button.addEventListener("click", () => { episode.value = item.number; selectEpisode(); });
    return button;
  }));
  selectEpisode(false);
  updateTransport();
}

function selectEpisode(persist = true) {
  if (persist && details) storage.write("mikai-episode:" + details.ref + ":" + release.value, episode.value);
  el("selected-episode").textContent = episode.value ? t("episodeLabel") + " " + episode.value : "";
  for (const button of el("episode-grid").children) {
    button.setAttribute("aria-pressed", String(button.dataset.episode === episode.value));
    button.dataset.playing = String(!!mediaUrl && playing?.ref === details?.ref &&
      playing.release === release.value && playing.episode === button.dataset.episode);
  }
}

function modelNote() {
  el("model-note").textContent = t(!details?.upscale ? "modelMissing" : model.value ? "modelFull" : "modelFast");
  el("model-note").dataset.processing = String(!!model.value);
}

async function navigate(force = false) {
  const route = location.hash || "#";
  if (!force && renderedRoute === route) return;
  renderedRoute = route;
  const version = ++routeVersion;
  routeController?.abort();
  routeController = new AbortController();
  const isTitle = route.startsWith("#title/");
  el("catalogue").hidden = isTitle;
  el("title-view").hidden = !isTitle;
  el("retry-title").hidden = true;
  details = null;
  placeSession();
  if (!isTitle) {
    const parsed = parseBrowse(route);
    query = parsed.query;
    page = parsed.page;
    lastBrowse = browseRoute(query, page);
    storage.write("mikai-web-browse", lastBrowse);
    el("query").value = query;
    document.title = "Mikai Web";
    renderRecent();
    await search(version, routeController.signal, force);
    return;
  }
  el("back-catalogue").href = lastBrowse;
  el("title-content").hidden = true;
  status("title-status", "loading");
  window.scrollTo(0, 0);
  try {
    let ref;
    try { ref = decodeURIComponent(route.slice(7)); } catch { throw new Error("invalidRequest"); }
    if (!validRef(ref)) throw new Error("invalidRequest");
    const found = await request("title", {ref}, "GET", routeController.signal);
    if (version !== routeVersion) return;
    if (!Array.isArray(found.releases)) throw new Error("catalogueFailed");
    found.ref = ref;
    found.releases = found.releases.filter(item => item && typeof item.id === "string" && Array.isArray(item.episodes))
      .map(item => ({...item, episodes: item.episodes.filter(ep => ep && ep.number != null).map(ep => ({...ep, number: String(ep.number)}))}));
    details = found;
    status("title-status");
    setTitle();
    el("title").focus({preventScroll: true});
  } catch (error) {
    if (version !== routeVersion || error.name === "AbortError") return;
    status("title-status", error.message || "invalidRequest", {error: true});
    el("retry-title").hidden = false;
  }
}

function placeSession() {
  // Keep the live video in one DOM location. Reparenting an attached MediaSource
  // can abort playback even when the same video element is inserted immediately.
  const active = !!playing || preparing || stopping;
  session.hidden = !active;
  el("watch-dock").hidden = !active;
}

function playbackLabel() {
  return playing?.ref ? (playing.title || playing.ref) + " · " + t("episodeLabel") + " " + playing.episode : t("directVideo");
}

function updateTransport() {
  const episodes = playing?.episodes || [];
  const index = episodes.findIndex(item => item.number === playing?.episode);
  el("previous-episode").hidden = !mediaUrl || index <= 0;
  el("next-episode").hidden = !mediaUrl || index < 0 || index + 1 >= episodes.length;
  el("stop").hidden = !playing && !preparing && !stopping;
  el("stop").disabled = stopInFlight;
  el("stop").textContent = t(stopInFlight ? "stopping" : stopping ? "retryStop" : preparing ? "cancel" : "stop");
  el("play").disabled = preparing || stopping || !!ownedReceipt?.pending || !currentEpisodes().length;
  el("link-form").querySelector("button").disabled = stopping;
  selectEpisode(false);
}

function updatePreparation() {
  if (!preparing) return;
  el("preparation-title").textContent = t(phase);
  const elapsed = clock((Date.now() - preparationStarted) / 1000);
  el("preparation-note").textContent = t(playing?.model ? "modelFull" : "modelFast") + " · " + elapsed + " " + t("elapsed");
}

function setPreparing(active, state = null) {
  if (active && !preparing) {
    preparationStarted = Date.now();
    preparationTimer = setInterval(updatePreparation, 1000);
  }
  preparing = active;
  el("preparation").hidden = !active;
  if (state) {
    phase = phases[state.phase] || "resolving";
    const progress = el("preparation-progress");
    const determinate = typeof state.progress === "number" && Number.isFinite(state.progress) && state.progress >= 0;
    progress.hidden = !determinate;
    if (determinate) progress.value = Math.min(100, state.progress);
  } else {
    phase = "resolving";
    el("preparation-progress").hidden = true;
  }
  if (!active) { clearInterval(preparationTimer); preparationTimer = 0; }
  updatePreparation();
  updateTransport();
}

function detachVideo() {
  // Retire callbacks before pause/load can dispatch events for the previous source.
  mediaUrl = "";
  completionHandled = false;
  pendingResume = 0;
  resumeOffered = false;
  if (hls) { hls.destroy(); hls = null; }
  video.pause();
  video.removeAttribute("src");
  video.load();
  screen.hidden = true;
  el("resume-actions").hidden = true;
}

function queueCommand(action) {
  const work = commandQueue.then(action);
  commandQueue = work.catch(() => {});
  return work;
}

async function revoke(id) {
  if (!id) return;
  try { await request("stop", {id}, "POST"); }
  catch (error) { if (error.message !== "sessionEnded") throw error; }
}

function finishStop(version, id) {
  if (version !== playbackVersion) return false;
  if (id) forgetReceipt(id);
  playing = null;
  stopping = false;
  stopInFlight = false;
  directUrl = "";
  status("player-status");
  placeSession();
  updateTransport();
  return true;
}

function stopPlayback() {
  if (stopInFlight) return stopPromise;
  saveProgress();
  const version = ++playbackVersion;
  pollController?.abort();
  pollController = null;
  detachVideo();
  setPreparing(false);
  mediaFinished = false;
  el("retry-playback").hidden = true;
  const receipt = ownedReceipt;
  if (!receipt) return Promise.resolve(finishStop(version, ""));
  receipt.stopping = true;
  rememberReceipt(receipt);
  playing = receipt.selection;
  stopping = true;
  stopInFlight = true;
  status("player-status", "stopping");
  placeSession();
  updateTransport();
  // The server tombstones a canceled request id even if its play request has not
  // arrived. A delayed POST cannot resurrect it. Retain the previous owner too
  // when it is not yet known whether the replacement was accepted.
  stopPromise = queueCommand(async () => {
    const previous = receipt.previous;
    await revoke(receipt.id);
    if (previous && previous !== receipt.id) await revoke(previous);
    return finishStop(version, receipt.id);
  }).catch(() => {
    if (version === playbackVersion) {
      status("player-status", "stopFailed", {error: true});
      stopping = true;
      placeSession();
    }
    return false;
  }).finally(() => {
    if (version === playbackVersion) { stopInFlight = false; updateTransport(); }
  });
  return stopPromise;
}

function selectedPlayback() {
  if (!details || !episode.value || !release.value) return null;
  return {
    ref: details.ref, title: details.title || details.ref, release: release.value, episode: episode.value,
    height: el("height").value, model: model.value,
    episodes: currentEpisodes().map(item => ({number: item.number, label: item.label || ""}))
  };
}

function startEpisode(selection = selectedPlayback()) {
  if (!selection?.ref || stopping || stopInFlight) return;
  if (ownedReceipt?.pending) { recoverPlayback(ownedReceipt); return; }
  saveProgress();
  const previous = ownedReceipt?.id || playbackId;
  let receipt;
  try {
    const requestId = newRequestId();
    receipt = {id: requestId, requestId, previous, pending: true, submitted: false,
      stopping: false, selection: {...selection, episodes: selection.episodes.map(item => ({...item}))}};
    // The recoverable intent must exist before even the first request is sent.
    rememberReceipt(receipt, true);
  } catch (error) {
    status(playing ? "player-status" : "availability", error.message, {error: true});
    return;
  }
  detachVideo();
  mediaFinished = false;
  directUrl = "";
  storage.write("mikai-release:" + selection.ref, selection.release);
  storage.write("mikai-episode:" + selection.ref + ":" + selection.release, selection.episode);
  recoverPlayback(receipt);
}

function playbackFailure(message, raw = false) {
  setPreparing(false);
  status("player-status", message || "videoFailed", {raw, error: true});
  el("retry-playback").hidden = !playing || stopping;
  updateTransport();
}

async function monitor(id, version, signal) {
  let failures = 0;
  while (version === playbackVersion && !signal.aborted) {
    let state;
    try {
      state = await request("state", {id}, "GET", signal);
      failures = 0;
    } catch (error) {
      if (version !== playbackVersion || error.name === "AbortError") return;
      if (!["offline", "timeout"].includes(error.message) || ++failures > 3) throw error;
      status("player-status", "monitorRetry", {error: true});
      await new Promise(resolve => setTimeout(resolve, Math.min(4000, failures * 1000)));
      continue;
    }
    if (version !== playbackVersion) return;
    mediaFinished = state.finished === true;
    if (state.error) {
      detachVideo();
      playbackFailure(String(state.error), true);
      return;
    }
    if (state.ready) {
      if (!mediaUrl) {
        setPreparing(false);
        attachVideo(state.url, version);
      } else if (el("player-status").dataset.key === "monitorRetry") status("player-status");
    } else {
      setPreparing(true, state);
    }
    if (state.finished) {
      if (!state.ready) playbackFailure("videoFailed");
      else if (video.ended) finishEpisode();
      return;
    }
    await new Promise(resolve => setTimeout(resolve, state.ready ? 1800 : 500));
  }
}

function attachVideo(url, version) {
  const parsed = new URL(url, location.href);
  if (!["http:", "https:"].includes(parsed.protocol) || parsed.username || parsed.password) throw new Error("invalidLink");
  mediaUrl = parsed.href;
  const isHls = parsed.pathname.toLowerCase().endsWith(".m3u8");
  const nativeHls = video.canPlayType("application/vnd.apple.mpegurl");
  // Safari's native element is needed for AirPlay. Chromium can advertise
  // "maybe" for HLS yet fail to parse a growing EVENT stream; use the bundled
  // MSE player there, with native HLS as the fallback on native-only browsers.
  const nativeAirPlay = nativeHls && typeof video.webkitShowPlaybackTargetPicker === "function";
  if (isHls && !nativeAirPlay && window.Hls?.isSupported()) {
    const controller = new Hls({startPosition: playing?.ref ? 0 : -1, maxBufferLength: 24, maxMaxBufferLength: 45});
    hls = controller;
    let recovered = false;
    controller.on(Hls.Events.ERROR, (_name, error) => {
      if (version !== playbackVersion || hls !== controller || !error.fatal) return;
      if (error.type === Hls.ErrorTypes.MEDIA_ERROR && !recovered) {
        recovered = true;
        controller.recoverMediaError();
      } else playbackFailure("videoFailed");
    });
    controller.loadSource(mediaUrl);
    controller.attachMedia(video);
  } else if (isHls && !nativeHls) {
    playbackFailure("hlsUnsupported");
    return;
  } else video.src = mediaUrl;
  video.playbackRate = Number(el("speed").value) || 1;
  el("now-playing").textContent = playbackLabel();
  screen.hidden = false;
  updateTransport();
  status("player-status", "pressPlay");
  video.play().catch(error => {
    if (version !== playbackVersion || !mediaUrl || error.name === "AbortError") return;
    if (error.name === "NotAllowedError") {
      if (el("player-status").dataset.error !== "true") status("player-status", "pressPlay");
    } else playbackFailure("videoFailed");
  });
  screen.scrollIntoView({block: "nearest", behavior: "auto"});
}

function adjacentEpisode(direction) {
  const episodes = playing?.episodes || [];
  const index = episodes.findIndex(item => item.number === playing?.episode);
  const next = episodes[index + direction];
  if (index < 0 || !next || preparing) return;
  const selection = {...playing, episode: next.number};
  if (details?.ref === playing.ref && release.value === playing.release) {
    episode.value = next.number;
    selectEpisode();
  }
  startEpisode(selection);
}

function currentMedia() {
  if (!mediaUrl || !video.currentSrc) return false;
  return hls ? video.currentSrc.startsWith("blob:") : video.currentSrc === mediaUrl;
}

function tryPlay() {
  const version = playbackVersion;
  video.play().catch(error => {
    if (version !== playbackVersion || !mediaUrl || error.name === "AbortError") return;
    if (error.name === "NotAllowedError") {
      if (el("player-status").dataset.error !== "true") status("player-status", "pressPlay");
    } else playbackFailure("videoFailed");
  });
}

function finishEpisode() {
  if (!currentMedia() || !mediaFinished || completionHandled) return;
  completionHandled = true;
  if (progressKey()) storage.write(progressKey(), 0);
  remember(0);
  if (el("autoplay-next").checked && !el("next-episode").hidden) adjacentEpisode(1);
  else status("player-status", "finished");
}

function progressKey(selection = playing) {
  return selection?.ref ? "mikai-progress:" +
    [selection.ref, selection.release, selection.episode].map(encodeURIComponent).join("/") : "";
}

function recentItems() {
  try {
    const items = JSON.parse(storage.read("mikai-web-recent") || "[]");
    return Array.isArray(items) ? items.filter(item => validRef(item?.ref) && typeof item.title === "string" &&
      typeof item.release === "string" && typeof item.episode === "string" && Number.isFinite(item.offset) && item.offset >= 20).slice(0, 6) : [];
  } catch { return []; }
}

function remember(offset) {
  if (!playing?.ref) return;
  const items = recentItems().filter(item => item.ref !== playing.ref);
  if (offset >= 20) items.unshift({ref: playing.ref, title: playing.title || playing.ref,
    release: playing.release, episode: playing.episode, offset});
  storage.write("mikai-web-recent", JSON.stringify(items.slice(0, 6)));
}

function renderRecent() {
  const items = recentItems();
  el("recent").hidden = !items.length;
  el("recent-items").replaceChildren(...items.map(item => {
    const card = make("a", "", "recent-card");
    card.href = "#title/" + encodeURIComponent(item.ref);
    const mark = make("span", "▶", "recent-mark");
    mark.setAttribute("aria-hidden", "true");
    const copy = make("div", "", "recent-copy");
    copy.append(make("p", item.title, "recent-title"), make("p",
      t("episodeLabel") + " " + item.episode + " · " + t("continueAt") + " " + clock(item.offset), "recent-meta"));
    card.append(mark, copy);
    card.addEventListener("click", () => {
      storage.write("mikai-release:" + item.ref, item.release);
      storage.write("mikai-episode:" + item.ref + ":" + item.release, item.episode);
    });
    return card;
  }));
}

function showResume() {
  el("resume-note").textContent = t("resumeNote");
  el("resume").textContent = t("resume") + " " + clock(pendingResume);
  el("resume-actions").hidden = false;
}

function offerResume() {
  if (resumeOffered || !mediaUrl || !progressKey()) return;
  resumeOffered = true;
  const offset = Number(storage.read(progressKey()));
  // A growing HLS duration is only the current prepared prefix, not the episode length.
  if (offset < 20 || !Number.isFinite(offset) || (mediaFinished && Number.isFinite(video.duration) && offset >= video.duration - 3)) return;
  pendingResume = offset;
  showResume();
}

function saveProgress() {
  const key = progressKey();
  if (!key || !mediaUrl || pendingResume || completionHandled || !Number.isFinite(video.currentTime) || video.currentTime < 20) return;
  // Only an actual ended event on completed media can clear a bookmark.
  storage.write(key, video.currentTime);
  remember(video.currentTime);
}

function seekTo(offset) {
  const ranges = video.seekable;
  for (let index = 0; index < ranges.length; ++index) {
    if (offset >= ranges.start(index) && offset <= ranges.end(index)) {
      video.currentTime = offset;
      return true;
    }
  }
  return false;
}

function resumePlayback() {
  if (!pendingResume) return;
  if (!seekTo(pendingResume)) { status("player-status", "waitingForBuffer"); return; }
  pendingResume = 0;
  el("resume-actions").hidden = true;
  status("player-status");
  tryPlay();
}

function startOver() {
  pendingResume = 0;
  el("resume-actions").hidden = true;
  if (progressKey()) storage.write(progressKey(), 0);
  remember(0);
  seekTo(0);
  status("player-status");
  tryPlay();
}

async function openExternal(event) {
  event.preventDefault();
  const entered = el("external-url").value.trim();
  const ref = titleFromLink(entered);
  if (ref) { go("#title/" + encodeURIComponent(ref)); return; }
  let url;
  try { url = new URL(entered); } catch { status("external-status", "invalidLink", {error: true}); return; }
  if (!["http:", "https:"].includes(url.protocol) || url.username || url.password) {
    status("external-status", "invalidLink", {error: true});
    return;
  }
  if (!await stopPlayback()) return;
  const version = ++playbackVersion;
  playing = {direct: true};
  directUrl = url.href;
  mediaFinished = true;
  placeSession();
  status("external-status");
  try { attachVideo(url.href, version); } catch (error) { playbackFailure(error.message); }
}

el("search-form").addEventListener("submit", event => {
  event.preventDefault();
  const entered = el("query").value.trim();
  const ref = titleFromLink(entered);
  go(ref ? "#title/" + encodeURIComponent(ref) : browseRoute(entered, 1));
});
el("previous").addEventListener("click", () => { if (page > 1) go(browseRoute(query, page - 1)); });
el("next").addEventListener("click", () => { if (results && page < results.pages) go(browseRoute(query, page + 1)); });
el("clear-search").addEventListener("click", () => go("#"));
el("retry-catalogue").addEventListener("click", () => navigate(true));
el("retry-title").addEventListener("click", () => navigate(true));
el("language").addEventListener("click", () => {
  locale = locale === "uk" ? "en" : "uk";
  storage.write("mikai-web-language", locale);
  applyLocale();
});
el("clear-recent").addEventListener("click", () => {
  for (const item of recentItems()) storage.remove(progressKey(item));
  storage.remove("mikai-web-recent");
  renderRecent();
});
release.addEventListener("change", () => {
  if (details) storage.write("mikai-release:" + details.ref, release.value);
  renderEpisodes();
});
episode.addEventListener("change", () => selectEpisode());
model.addEventListener("change", modelNote);
el("height").addEventListener("change", () => storage.write("mikai-web-quality", el("height").value));
el("play-form").addEventListener("submit", event => { event.preventDefault(); startEpisode(); });
el("link-form").addEventListener("submit", openExternal);
el("stop").addEventListener("click", stopPlayback);
el("previous-episode").addEventListener("click", () => adjacentEpisode(-1));
el("next-episode").addEventListener("click", () => adjacentEpisode(1));
el("retry-playback").addEventListener("click", () => {
  if (playing?.direct && directUrl) {
    const url = directUrl;
    const version = ++playbackVersion;
    detachVideo();
    el("retry-playback").hidden = true;
    try { attachVideo(url, version); } catch (error) { playbackFailure(error.message); }
  } else if (ownedReceipt?.pending) recoverPlayback(ownedReceipt);
  else if (playing?.ref) startEpisode(playing);
});
el("autoplay-next").checked = storage.read("mikai-web-autoplay") === "true";
el("autoplay-next").addEventListener("change", () => storage.write("mikai-web-autoplay", el("autoplay-next").checked));
el("airplay").addEventListener("click", () => {
  try { video.webkitShowPlaybackTargetPicker?.(); }
  catch { status("player-status", "presentationFailed", {error: true}); }
});
el("pip").hidden = !document.pictureInPictureEnabled;
el("pip").addEventListener("click", async () => {
  try {
    if (document.pictureInPictureElement) await document.exitPictureInPicture();
    else await video.requestPictureInPicture();
  } catch { status("player-status", "presentationFailed", {error: true}); }
});
el("fullscreen").hidden = !video.requestFullscreen && !video.webkitEnterFullscreen;
el("fullscreen").addEventListener("click", async () => {
  try {
    if (document.fullscreenElement) await document.exitFullscreen();
    else if (video.requestFullscreen) await video.requestFullscreen();
    else video.webkitEnterFullscreen?.();
  } catch { status("player-status", "presentationFailed", {error: true}); }
});
el("speed").addEventListener("change", () => {
  video.playbackRate = Number(el("speed").value) || 1;
  storage.write("mikai-web-speed", el("speed").value);
});
el("resume").addEventListener("click", resumePlayback);
el("restart").addEventListener("click", startOver);
el("poster").addEventListener("error", () => { el("poster").hidden = true; });
video.addEventListener("loadedmetadata", () => {
  if (!currentMedia()) return;
  video.playbackRate = Number(el("speed").value) || 1;
  offerResume();
});
video.addEventListener("timeupdate", () => {
  if (Date.now() >= saveAt) { saveAt = Date.now() + 5000; saveProgress(); }
});
video.addEventListener("pause", saveProgress);
video.addEventListener("ended", finishEpisode);
video.addEventListener("playing", () => {
  if (!currentMedia()) return;
  el("retry-playback").hidden = true;
  status("player-status");
});
video.addEventListener("error", () => {
  if (currentMedia() && video.error && video.error.code !== 1) playbackFailure("videoFailed");
});
video.addEventListener("waiting", () => {
  if (currentMedia() && video.currentTime > 0 && !video.paused) status("player-status", "buffering");
});
el("airplay").hidden = !video.webkitShowPlaybackTargetPicker;
el("height").value = ["480", "720", "1080"].includes(storage.read("mikai-web-quality")) ? storage.read("mikai-web-quality") : "1080";
el("speed").value = ["0.75", "1", "1.25", "1.5", "2"].includes(storage.read("mikai-web-speed")) ? storage.read("mikai-web-speed") : "1";
document.querySelector(".skip-link").addEventListener("click", event => {
  event.preventDefault();
  el("main").setAttribute("tabindex", "-1");
  el("main").focus();
});
document.addEventListener("keydown", event => {
  if (event.altKey || event.ctrlKey || event.metaKey || event.target.closest("input, select, textarea, button, a, summary, [contenteditable]") || !mediaUrl) return;
  if (event.code === "Space" || event.key.toLowerCase() === "k") {
    event.preventDefault();
    if (video.paused) tryPlay();
    else video.pause();
  } else if (event.key === "ArrowLeft" || event.key === "ArrowRight") {
    event.preventDefault();
    seekTo(Math.max(0, video.currentTime + (event.key === "ArrowLeft" ? -10 : 10)));
  }
});
window.addEventListener("hashchange", () => navigate());
window.addEventListener("pagehide", saveProgress);
document.addEventListener("visibilitychange", () => { if (document.hidden) saveProgress(); });
window.addEventListener("offline", () => setConnection("offline"));
window.addEventListener("online", () => {
  if (connection === "offline") setConnection("connecting");
});
applyLocale();
restorePlayback();
navigate();
