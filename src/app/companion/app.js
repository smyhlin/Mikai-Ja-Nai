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
  modelFull: "The PC streams processed frames as soon as they are ready and keeps processing while you watch.",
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
  modelFull: "ПК передає оброблені кадри в міру готовності й продовжує обробку під час перегляду.",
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

Object.assign(en, {
  technicalDetails: "Technical details",
  reasonPlatform: "This backend is unavailable on the PC's operating system.",
  reasonRuntime: "The required native runtime is unavailable. Check its selection and installation on the PC.",
  reasonStandardRuntime: "This selection requires the Standard AnimeJaNai runtime on the PC.",
  reasonShaderFilter: "The selected runtime cannot encode this Anime4K shader chain.",
  reasonStreamingBackend: "This TensorRT for RTX runtime does not support progressive web processing. Select TensorRT or DirectML, or use a shader-only native chain.",
  reasonShaderUpload: "This DirectML runtime cannot pass Anime4K output to a later AI stage in a web stream. Select TensorRT, or place Anime4K after the AI stages.",
  reasonPreparedStreaming: "This Prepared Native runtime cannot yet stream processed frames from the beginning.",
  reasonRecipeBackend: "This recipe requires a different backend. Select the backend stored in its definition.",
  reasonBackend: "The selected backend cannot run this native selection.",
  reasonUnknownShader: "This Anime4K shader is no longer available. Refresh the choices from the PC.",
  reasonUnknownSelection: "This native selection is no longer available. Refresh the choices from the PC.",
  reasonMissingModel: "A required model is missing. Install or repair it in the PC's model manager, then refresh.",
  reasonInvalidModel: "A required model did not pass validation. Repair it in the PC's model manager.",
  reasonInstallation: "The selected backend is not installed correctly. Check its setup on the PC.",
  reasonUnsupportedGpu: "The selected backend does not support the PC's GPU.",
  reasonHeavyRife: "The installed runtime does not support this heavy RIFE model.",
  reasonProfile: "This native profile cannot be applied to the source. Review its stages and source conditions on the PC.",
  reasonMissingShader: "A required Anime4K shader is missing or invalid. Repair the PC installation.",
  reasonSelectionUnavailable: "This processing selection is unavailable. Review the PC's model and profile manager.",
  reasonDecoder: "The PC could not decode this source for the selected processing.",
  reasonEncoder: "The PC could not encode the processed video.",
  reasonPreparation: "The selected processing pipeline could not be prepared.",
  reasonSpace: "The PC does not have enough free space for this processing job.",
  reasonTimeout: "The processing pipeline timed out before producing usable video.",
  reasonSource: "The PC could not read the video source.",
  reasonHdr: "This processing selection cannot handle this HDR source.",
  reasonOutput: "The PC could not produce a verified playable stream.",
  unavailableChoice: "Unavailable", processingBackendMissing: "This saved backend is no longer offered. Choose another backend.",
  categoryBuiltin: "Built-in profiles", categoryProfile: "Custom profiles", categorySpatial: "Spatial models",
  categoryCustom: "Registered custom models", categoryRife: "RIFE interpolation", categoryUpscaler: "Upscaling models", categoryRecipe: "Saved recipes",
  sceneEnhanced: "Enhanced scene detection", temporalAutomatic: "Automatic temporal window", pixels: "pixels",
  preparingProcessing: "Preparing the selected pipeline…", startingProcessing: "Starting the PC pipeline…",
  seekableRange: "Seekable", seekProducedNote: "Seeking is available within the stream already produced.",
  appliedStages: "Configured native stages", selectedProcessing: "Selected native plan", sourceRule: "Source rule",
  processing: "Picture processing", processingIntro: "Choose what your PC applies before sending the video.",
  processingFamily: "Processing mode", processingSelection: "Profile, model or recipe", processingBackend: "Backend",
  anime4kScale: "Anime4K output scale", anime4kFinish: "Anime4K finish", refreshProcessing: "Refresh from PC", configureProcessing: "Configure picture processing",
  processingDetails: "Stages and source conditions", processingOriginal: "Original · compatible stream",
  processingStandard: "AnimeJaNai · profiles and models", processingNative: "Prepared Native · recipes",
  anime4kOff: "Off", capabilitiesFailed: "Processing choices could not be loaded. Refresh from PC to try again.",
  selectionChanged: "This processing selection changed on the PC. Refresh its choices, review the stages, then press Play.",
  processingUnavailable: "This processing selection is unavailable on the PC.",
  processingMissing: "This saved selection is no longer available. Choose another profile or model.",
  processingValidate: "The PC will validate this selection for the video's resolution and frame rate.",
  processingNoBackend: "This shader chain does not require an AI backend.",
  processingApply: "Changes apply when you start playback again.",
  processingStream: "Processed frames play as they become ready. Playback may buffer if the PC needs more time.",
  processingNone: "The PC prepares a compatible stream without picture enhancement.",
  browserOriginal: "Play the original directly in this browser",
  directNote: "The PC applies your processing selection and streams the result. Direct browser playback is available only with processing off.",
  directProcessing: "Direct video uses", chain: "Chain", sourceConditions: "Source conditions",
  stageOnnx: "ONNX model", stageAnime4k: "Anime4K", stageRife: "RIFE interpolation",
  stageTemporal: "Temporal restoration", inputResize: "Input resize", outputScale: "Output scale",
  temporalFrames: "Temporal window", frames: "frames", sceneThreshold: "Scene threshold",
  frameFactor: "Frame factor", beforeSpatial: "Before upscaling", afterSpatial: "After upscaling",
  ensemble: "Ensemble", requiredSetup: "Required setup", preparingModels: "Preparing the selected models…",
  buildingEngine: "Building the inference engine…", processingVideo: "Processing video on the PC…",
  processingComplete: "Processing complete", processedReady: "Ready through", bufferedAhead: "Buffered ahead",
  sourceArriving: "Source is still arriving", bufferProcessed: "Buffering processed video…",
  requestedProcessing: "Requested processing", activeProcessing: "Processing active", output: "Output",
  percentComplete: "of this stage", stageFailed: "Processing failed", processingOffRequired: "Turn picture processing off to play the original directly.",
  processingLoading: "Loading processing choices from the PC…", backendUnavailable: "Choose an available backend for this selection."
});
Object.assign(uk, {
  technicalDetails: "Технічні подробиці",
  reasonPlatform: "Цей рушій недоступний в операційній системі ПК.",
  reasonRuntime: "Потрібний нативний рушій недоступний. Перевірте його вибір та встановлення на ПК.",
  reasonStandardRuntime: "Для цього варіанта потрібен рушій Standard AnimeJaNai на ПК.",
  reasonShaderFilter: "Вибраний рушій не може закодувати цей ланцюжок шейдерів Anime4K.",
  reasonStreamingBackend: "Цей рушій TensorRT for RTX не підтримує потокову обробку для браузера. Виберіть TensorRT або DirectML чи скористайтеся ланцюжком лише з шейдерами.",
  reasonShaderUpload: "Цей рушій DirectML не може передати результат Anime4K наступному етапу ШІ у вебпотоці. Виберіть TensorRT або розмістіть Anime4K після етапів ШІ.",
  reasonPreparedStreaming: "Цей рушій Prepared Native ще не може передавати оброблені кадри від початку потоку.",
  reasonRecipeBackend: "Рецепт потребує іншого рушія. Виберіть рушій, збережений у його визначенні.",
  reasonBackend: "Вибраний рушій не може виконати цю нативну обробку.",
  reasonUnknownShader: "Цей шейдер Anime4K більше недоступний. Оновіть варіанти з ПК.",
  reasonUnknownSelection: "Ця нативна обробка більше недоступна. Оновіть варіанти з ПК.",
  reasonMissingModel: "Потрібної моделі немає. Встановіть або відновіть її в менеджері моделей на ПК й оновіть варіанти.",
  reasonInvalidModel: "Потрібна модель не пройшла перевірку. Відновіть її в менеджері моделей на ПК.",
  reasonInstallation: "Вибраний рушій встановлено неправильно або не повністю. Перевірте налаштування на ПК.",
  reasonUnsupportedGpu: "Вибраний рушій не підтримує графічний процесор ПК.",
  reasonHeavyRife: "Встановлений рушій не підтримує цю важку модель RIFE.",
  reasonProfile: "Цей нативний профіль не можна застосувати до джерела. Перевірте його етапи й умови джерела на ПК.",
  reasonMissingShader: "Потрібний шейдер Anime4K відсутній або некоректний. Відновіть встановлення на ПК.",
  reasonSelectionUnavailable: "Ця обробка недоступна. Перевірте менеджер моделей і профілів на ПК.",
  reasonDecoder: "ПК не вдалося декодувати джерело для вибраної обробки.",
  reasonEncoder: "ПК не вдалося закодувати оброблене відео.",
  reasonPreparation: "Не вдалося підготувати вибраний ланцюжок обробки.",
  reasonSpace: "На ПК недостатньо вільного місця для цієї обробки.",
  reasonTimeout: "Час очікування обробки минув до появи придатного відео.",
  reasonSource: "ПК не вдалося прочитати джерело відео.",
  reasonHdr: "Ця обробка не підтримує вибране HDR-джерело.",
  reasonOutput: "ПК не вдалося створити перевірений придатний потік.",
  unavailableChoice: "Недоступно", processingBackendMissing: "Збережений рушій більше недоступний для цього варіанта. Виберіть інший.",
  categoryBuiltin: "Вбудовані профілі", categoryProfile: "Власні профілі", categorySpatial: "Просторові моделі",
  categoryCustom: "Зареєстровані власні моделі", categoryRife: "Інтерполяція RIFE", categoryUpscaler: "Моделі апскейлу", categoryRecipe: "Збережені рецепти",
  sceneEnhanced: "Розширене виявлення сцен", temporalAutomatic: "Автоматичне часове вікно", pixels: "пікселів",
  preparingProcessing: "Готуємо вибраний ланцюжок обробки…", startingProcessing: "Запускаємо обробку на ПК…",
  seekableRange: "Доступне перемотування", seekProducedNote: "Перемотування доступне в межах уже підготовленого потоку.",
  appliedStages: "Налаштовані нативні етапи", selectedProcessing: "Вибраний нативний план", sourceRule: "Правило джерела",
  processing: "Обробка зображення", processingIntro: "Виберіть обробку на ПК перед передаванням відео.",
  processingFamily: "Режим обробки", processingSelection: "Профіль, модель або рецепт", processingBackend: "Рушій",
  anime4kScale: "Вихідний масштаб Anime4K", anime4kFinish: "Фінальна обробка Anime4K", refreshProcessing: "Оновити з ПК", configureProcessing: "Налаштувати обробку зображення",
  processingDetails: "Етапи й умови джерела", processingOriginal: "Оригінал · сумісний потік",
  processingStandard: "AnimeJaNai · профілі й моделі", processingNative: "Prepared Native · рецепти",
  anime4kOff: "Вимкнено", capabilitiesFailed: "Не вдалося завантажити варіанти обробки. Оновіть їх із ПК.",
  selectionChanged: "Вибрану обробку змінено на ПК. Оновіть варіанти, перевірте етапи й натисніть «Відтворити».",
  processingUnavailable: "Вибрана обробка недоступна на ПК.",
  processingMissing: "Збережений варіант більше недоступний. Виберіть інший профіль або модель.",
  processingValidate: "ПК перевірить цей варіант для роздільності й частоти кадрів відео.",
  processingNoBackend: "Для цього ланцюжка шейдерів не потрібен рушій ШІ.",
  processingApply: "Зміни застосуються під час наступного запуску відтворення.",
  processingStream: "Оброблені кадри відтворюються в міру готовності. Якщо ПК потрібно більше часу, можливі паузи для буферизації.",
  processingNone: "ПК готує сумісний потік без покращення зображення.",
  browserOriginal: "Відтворювати оригінал безпосередньо в цьому браузері",
  directNote: "ПК застосує вибрану обробку й передасть результат. Пряме відтворення в браузері доступне лише з вимкненою обробкою.",
  directProcessing: "Обробка відео за посиланням", chain: "Ланцюжок", sourceConditions: "Умови джерела",
  stageOnnx: "Модель ONNX", stageAnime4k: "Anime4K", stageRife: "Інтерполяція RIFE",
  stageTemporal: "Часове відновлення", inputResize: "Розмір входу", outputScale: "Вихідний масштаб",
  temporalFrames: "Часове вікно", frames: "кадрів", sceneThreshold: "Поріг зміни сцени",
  frameFactor: "Множник частоти", beforeSpatial: "Перед апскейлом", afterSpatial: "Після апскейлу",
  ensemble: "Ансамбль", requiredSetup: "Потрібна підготовка", preparingModels: "Готуємо вибрані моделі…",
  buildingEngine: "Збираємо рушій обробки…", processingVideo: "Обробляємо відео на ПК…",
  processingComplete: "Обробку завершено", processedReady: "Готово до", bufferedAhead: "У буфері попереду",
  sourceArriving: "Джерело ще завантажується", bufferProcessed: "Буферизуємо оброблене відео…",
  requestedProcessing: "Запитана обробка", activeProcessing: "Обробка активна", output: "Результат",
  percentComplete: "цього етапу", stageFailed: "Помилка обробки", processingOffRequired: "Вимкніть обробку зображення для прямого відтворення оригіналу.",
  processingLoading: "Завантажуємо варіанти обробки з ПК…", backendUnavailable: "Виберіть доступний рушій для цього варіанта."
});

const processingReasonKeys = {
  "animejanai.provision.platformUnsupported": "reasonPlatform",
  "animejanai.installation.platformMismatch": "reasonPlatform",
  "processing.runtimeUnavailable": "reasonRuntime", "processing.runtime": "reasonRuntime",
  "native.runtimeUnavailable": "reasonRuntime", "processing.standardRuntimeRequired": "reasonStandardRuntime",
  "processing.shaderFilterUnavailable": "reasonShaderFilter",
  "processing.streamingBackendUnsupported": "reasonStreamingBackend",
  "processing.shaderUploadUnavailable": "reasonShaderUpload",
  "processing.preparedStreamingUnavailable": "reasonPreparedStreaming", "processing.preparedNative": "reasonPreparedStreaming",
  "processing.recipeBackendMismatch": "reasonRecipeBackend", "processing.backendUnavailable": "reasonBackend",
  "native.backendUnsupported": "reasonBackend", "processing.unknownShader": "reasonUnknownShader",
  "processing.unknownSelection": "reasonUnknownSelection", "processing.selectionUnavailable": "reasonSelectionUnavailable",
  "animejanai.model.missing": "reasonMissingModel", "animejanai.model.catalogueMissing": "reasonMissingModel",
  "animejanai.model.pinMissing": "reasonMissingModel", "processing.modelMissing": "reasonMissingModel",
  "animejanai.model.invalid": "reasonInvalidModel", "animejanai.model.provenance": "reasonInvalidModel",
  "animejanai.installation.recordMissing": "reasonInstallation", "animejanai.installation.incomplete": "reasonInstallation",
  "animejanai.installation.invalid": "reasonInstallation", "animejanai.installation.fileInvalid": "reasonInstallation",
  "animejanai.installation.abiInvalid": "reasonInstallation", "animejanai.runtime.trtexecMissing": "reasonInstallation",
  "animejanai.provision.gpuUnsupported": "reasonUnsupportedGpu", "animejanai.installation.gpuUnsupported": "reasonUnsupportedGpu",
  "animejanai.preset.rifeHeavyUnsupported": "reasonHeavyRife",
  "animejanai.config.invalid": "reasonProfile", "animejanai.profile.noChain": "reasonProfile",
  "animejanai.profile.chainEmpty": "reasonProfile", "animejanai.profile.stepUnsupported": "reasonProfile",
  "animejanai.profile.temporalShapeUnknown": "reasonProfile", "animejanai.profile.modelEmpty": "reasonMissingModel",
  "animejanai.shader.missing": "reasonMissingShader", "animejanai.shader.directory": "reasonMissingShader",
  "animejanai.shader.ownership": "reasonMissingShader",
  "processing.shaderMissing": "reasonMissingShader", "animejanai.model.stage": "reasonInvalidModel",
  "animejanai.preset.invalid": "reasonProfile", "animejanai.source.required": "reasonSource",
  "animejanai.runtime.rtxUnsupported": "reasonBackend", "animejanai.installation.recordInvalid": "reasonInstallation",
  "processing.decoder": "reasonDecoder", "processing.encoder": "reasonEncoder",
  "processing.preparation": "reasonPreparation", "processing.space": "reasonSpace",
  "processing.timeout": "reasonTimeout", "processing.source": "reasonSource",
  "processing.hdr": "reasonHdr", "processing.output": "reasonOutput"
};
function localizedErrorKey(key) {
  return processingReasonKeys[key] || (Object.prototype.hasOwnProperty.call(en, key) ? key : "");
}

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
let capabilities = null;
let capabilitiesLoading = false;
let capabilitiesVersion = 0;
let processingChoice = null;
let producerState = null;
let effectiveProcessing = null;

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
  const legacy = validRef(selection?.ref) && typeof selection.release === "string" &&
    typeof selection.episode === "string";
  if (!receipt || typeof receipt.id !== "string" || !receipt.id || receipt.id.length > 128 ||
      !(validPlaybackSource(selection?.source) || legacy) || !Array.isArray(selection.episodes) ||
      (receipt.payload && (receipt.payload.schema !== "mikai.companion.play/2" ||
        receipt.payload.requestId !== receipt.requestId || !validPlaybackSource(receipt.payload.source))) ||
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
  const result = await request("play", receipt.payload || {
    ref: selection.ref, release: selection.release, episode: selection.episode,
    height: selection.height, model: selection.model, previous: receipt.previous || "",
    requestId: receipt.requestId
  }, "POST");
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
  if (id === "player-status") {
    el("player-error-details").hidden = true;
    el("player-error-detail").textContent = "";
  }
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
  if (details) renderEpisodes(episode.value);
  renderProcessing();
  renderActiveProcessing();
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
    const jsonRequest = method === "POST" && params.schema === "mikai.companion.play/2";
    const search = jsonRequest ? "" : "?" + new URLSearchParams(params);
    const response = await fetch("api/" + route + search, {
      method, cache: "no-store", credentials: "omit",
      headers: {"X-Mikai-Companion": "1", ...(jsonRequest ? {"Content-Type": "application/json"} : {})},
      ...(jsonRequest ? {body: JSON.stringify(params)} : {}),
      signal: controller.signal
    });
    const body = await response.json().catch(() => null);
    if (!response.ok) {
      const key = response.status === 409 && body?.error === "busy" ? "playbackBusy" :
        body?.error || (response.status === 404 ? "sessionEnded" : "invalidRequest");
      throw new Error(localizedErrorKey(key) || "invalidRequest");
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
  renderEpisodes(playing?.ref === details.ref ? playing.episode : "");
  renderProcessing();
  placeProcessing();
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
  el("play").disabled = !episodes.length || preparing || stopping || !!ownedReceipt?.pending || !processingAdmission().ok;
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


function translated(value, fallback = "") {
  if (typeof value === "string") return value;
  return value && typeof value === "object" ? String(value[locale] || value.en || fallback) : fallback;
}

function familyLabel(id) {
  return t({none: "processingOriginal", standard: "processingStandard", "prepared-native": "processingNative"}[id] || "processing");
}

function originalProcessing(value = processingChoice) {
  return (!value || value.family === "none") && !value?.anime4kId;
}

function selectedNativeChoice() {
  return capabilities?.selections.find(item => item.family === processingChoice?.family &&
    item.id === processingChoice?.selectionId);
}

function processingIssue(row, fallback) {
  const key = localizedErrorKey(row?.reasonKey);
  const raw = translated(row?.reason);
  return {reason: key ? t(key) : raw || t(fallback), reasonKey: key,
    detail: key && raw && raw !== en[key] ? raw : ""};
}

function processingAdmission() {
  if (!capabilities || capabilitiesLoading) return {ok: false, reason: t(capabilitiesLoading ? "processingLoading" : "capabilitiesFailed")};
  const choice = processingChoice;
  if (!choice || !capabilities.families.some(item => item.id === choice.family)) {
    return {ok: false, reason: t("processingMissing")};
  }
  if (choice.anime4kId) {
    const shader = capabilities.anime4k.find(item => item.id === choice.anime4kId);
    if (!shader || shader.status !== "selectable") return {
      ok: false, ...processingIssue(shader, "processingMissing")
    };
  }
  if (choice.family === "none") return {ok: true};
  const selection = selectedNativeChoice();
  if (!selection) return {ok: false, reason: t("processingMissing")};
  const backend = selection.backends.find(item => item.id === choice.backend);
  if (!backend || backend.status !== "selectable") return {
    ok: false, ...processingIssue(backend, backend ? "backendUnavailable" : "processingBackendMissing")
  };
  return {ok: true, selection, backend};
}

function processingSnapshot() {
  const verdict = processingAdmission();
  if (!verdict.ok) throw new Error("processingUnavailable");
  return {
    family: processingChoice.family,
    selectionId: processingChoice.family === "none" ? "" : processingChoice.selectionId,
    selectionRevision: originalProcessing() ? "" : capabilities.revision,
    backend: processingChoice.family === "none" ? null : processingChoice.backend,
    anime4kId: processingChoice.anime4kId || "",
    anime4kScale: processingChoice.anime4kId ? Number(processingChoice.anime4kScale) || 2 : 1
  };
}

function processingLabel(value = processingChoice) {
  if (!value) return familyLabel("none");
  const labels = [];
  if (value.family !== "none") {
    const selection = capabilities?.selections.find(item => item.family === value.family && item.id === value.selectionId);
    labels.push(translated(value.label, translated(selection?.label, value.selectionId || familyLabel(value.family))));
  }
  if (value.anime4kId) {
    const shader = capabilities?.anime4k.find(item => item.id === value.anime4kId);
    labels.push("Anime4K · " + translated(shader?.label, value.anime4kId) + " · " + (value.anime4kScale || 2) + "×");
  }
  return labels.length ? labels.join(" + ") : familyLabel("none");
}

function processingOption(value, label, disabled = false) {
  const option = make("option", label);
  option.value = value;
  option.disabled = disabled;
  return option;
}

function inspectableOption(value, label, availability) {
  const unavailable = availability?.status === "unavailable";
  const option = processingOption(value, label + (unavailable ? " · " + t("unavailableChoice") : ""));
  // Unavailable entries remain inspectable. Admission disables Play and gives
  // the reason beside the controls instead of hiding the native inventory.
  if (unavailable) option.title = processingIssue(availability, "processingUnavailable").reason;
  return option;
}

function categoryLabel(value, family) {
  const key = {builtin: "categoryBuiltin", profile: "categoryProfile", spatial: "categorySpatial",
    custom: "categoryCustom", rife: "categoryRife", upscaler: "categoryUpscaler", recipe: "categoryRecipe"}[value];
  return key ? t(key) : translated(value, familyLabel(family));
}

function renderProcessing() {
  const controls = [el("processing-family"), model, el("processing-backend"), el("anime4k"), el("anime4k-scale")];
  if (!capabilities) {
    controls.forEach(control => { control.disabled = true; });
    status("processing-availability", capabilitiesLoading ? "processingLoading" : "capabilitiesFailed",
      {error: !capabilitiesLoading});
    el("processing-details").hidden = true;
    el("refresh-processing").disabled = capabilitiesLoading;
    modelNote();
    return;
  }
  processingChoice ||= {family: "none", selectionId: "", backend: null, anime4kId: ""};
  const choice = processingChoice;
  const family = el("processing-family");
  family.replaceChildren(...capabilities.families.map(item => inspectableOption(item.id, familyLabel(item.id), item)));
  if (!capabilities.families.some(item => item.id === choice.family)) {
    family.append(processingOption(choice.family, t("processingMissing") + " · " + choice.family, true));
  }
  family.value = choice.family;
  family.disabled = capabilitiesLoading;
  const selections = capabilities.selections.filter(item => item.family === choice.family);
  if (choice.family !== "none" && !choice.selectionId) {
    const first = selections.find(item => item.backends.some(backend => backend.status === "selectable")) || selections[0];
    choice.selectionId = first?.id || "";
  }
  model.replaceChildren();
  const groups = new Map();
  for (const item of selections) {
    const category = categoryLabel(item.category, item.family);
    if (!groups.has(category)) {
      const group = make("optgroup");
      group.label = category;
      groups.set(category, group);
      model.append(group);
    }
    const available = item.backends.some(backend => backend.status === "selectable");
    groups.get(category).append(inspectableOption(item.id, translated(item.label, item.id), {
      status: available ? "selectable" : "unavailable", reason: item.backends[0]?.reason, reasonKey: item.backends[0]?.reasonKey
    }));
  }
  if (choice.selectionId && !selections.some(item => item.id === choice.selectionId)) {
    model.append(processingOption(choice.selectionId, t("processingMissing") + " · " + choice.selectionId, true));
  }
  model.value = choice.selectionId || "";
  model.disabled = capabilitiesLoading || choice.family === "none" || !selections.length;
  el("processing-selection-field").hidden = choice.family === "none";
  const selection = selectedNativeChoice();
  const offered = selection?.backends || [];
  const backend = el("processing-backend");
  if (!choice.backend) {
    choice.backend = offered.find(item => item.status === "selectable")?.id || offered[0]?.id || null;
  }
  backend.replaceChildren(...offered.map(item => {
    const meta = capabilities.backends.find(entry => entry.id === item.id);
    return inspectableOption(item.id, translated(meta?.label, item.id), item);
  }));
  if (choice.backend && !offered.some(item => item.id === choice.backend)) {
    backend.append(processingOption(choice.backend, t("unavailableChoice") + " · " + choice.backend, true));
  }
  backend.value = choice.backend || "";
  backend.disabled = capabilitiesLoading || choice.family === "none" || !offered.length;
  el("processing-backend-field").hidden = choice.family === "none";
  const shader = el("anime4k");
  shader.replaceChildren(processingOption("", t("anime4kOff")),
    ...capabilities.anime4k.filter(item => item.id && item.id !== "off").map(item =>
      inspectableOption(item.id, translated(item.label, item.id), item)));
  if (choice.anime4kId && !capabilities.anime4k.some(item => item.id === choice.anime4kId)) {
    shader.append(processingOption(choice.anime4kId, t("processingMissing") + " · " + choice.anime4kId, true));
  }
  shader.value = choice.anime4kId || "";
  shader.disabled = capabilitiesLoading;
  const scale = [1, 2, 4].includes(Number(choice.anime4kScale)) ? Number(choice.anime4kScale) : 2;
  choice.anime4kScale = scale;
  el("anime4k-scale").value = String(scale);
  el("anime4k-scale").disabled = capabilitiesLoading;
  el("anime4k-scale-field").hidden = !choice.anime4kId;
  el("refresh-processing").disabled = capabilitiesLoading;
  renderProcessingStages(selection);
  modelNote();
}

function stageRow(stage) {
  const names = {onnx: "stageOnnx", aji: "stageOnnx", anime4k: "stageAnime4k", rife: "stageRife", temporal: "stageTemporal"};
  const label = translated(stage.label, stage.id || "");
  const kind = t(names[stage.kind] || "processing");
  const item = make("li");
  item.append(make("strong", label ? kind + " · " + label : kind));
  const parts = [];
  if (Number.isFinite(stage.scale) && stage.scale > 0) parts.push(t("outputScale") + " " + stage.scale + "×");
  if (stage.preResizeEnabled !== false) {
    if (Number.isFinite(stage.preResizeHeight) && stage.preResizeHeight > 0) {
      parts.push(t("inputResize") + " " + (stage.preResizeWidth > 0 ?
        stage.preResizeWidth + "×" + stage.preResizeHeight : stage.preResizeHeight + "p"));
    }
    if (Number.isFinite(stage.preResizePercent) && stage.preResizePercent !== 100) parts.push(t("inputResize") + " " + stage.preResizePercent + "%");
  }
  if (Number.isFinite(stage.frames) && stage.kind === "onnx") parts.push(stage.frames > 0 ?
    t("temporalFrames") + " " + stage.frames + " " + t("frames") : t("temporalAutomatic"));
  if (stage.factorNumerator > 0 && stage.factorDenominator > 0) parts.push(
    t("frameFactor") + " " + stage.factorNumerator + "/" + stage.factorDenominator);
  if (stage.ensemble) parts.push(t("ensemble"));
  if (stage.sceneDetectEnhanced) parts.push(t("sceneEnhanced"));
  if (Number.isFinite(stage.sceneThreshold) && (stage.frames > 1 || stage.kind === "rife" || stage.kind === "temporal")) {
    parts.push(t("sceneThreshold") + " " + stage.sceneThreshold);
  }
  if (parts.length) item.append(make("span", parts.join(" · ")));
  return item;
}

function renderProcessingStages(selection) {
  const content = el("processing-stages");
  content.replaceChildren();
  const chains = Array.isArray(selection?.chains) && selection.chains.length ? selection.chains :
    selection?.stages?.length ? [{stages: selection.stages}] : [];
  for (const [index, chain] of chains.entries()) {
    const section = make("section", "", "processing-chain");
    const conditions = [];
    if (chain.minResolution && chain.minResolution !== "0x0") conditions.push("≥ " + chain.minResolution.replace("x", "×"));
    if (chain.maxResolution && chain.maxResolution !== "0x0") conditions.push("≤ " + chain.maxResolution.replace("x", "×"));
    if (chain.minPixels > 0) conditions.push("≥ " + new Intl.NumberFormat(locale).format(chain.minPixels) + " " + t("pixels"));
    if (chain.maxPixels > 0) conditions.push("≤ " + new Intl.NumberFormat(locale).format(chain.maxPixels) + " " + t("pixels"));
    if (chain.minFps > 0) conditions.push("≥ " + chain.minFps + " FPS");
    if (chain.maxFps > 0) conditions.push("≤ " + chain.maxFps + " FPS");
    section.append(make("p", (chains.length > 1 ? t("chain") + " " + (chain.number || index + 1) + " · " : "") +
      (conditions.length ? t("sourceConditions") + ": " + conditions.join(", ") : translated(selection?.label, ""))));
    const admission = Array.isArray(chain.backends) ?
      chain.backends.find(backend => backend.id === processingChoice?.backend) : null;
    if (admission) section.dataset.available = String(admission.status === "selectable");
    if (admission?.status === "unavailable") {
      const issue = processingIssue(admission, "processingUnavailable");
      const note = make("p", t("unavailableChoice") + ": " + issue.reason, "processing-chain-availability");
      note.dataset.unavailable = "true";
      section.append(note);
      if (issue.detail) {
        const details = make("details");
        details.append(make("summary", t("technicalDetails")), make("p", issue.detail));
        section.append(details);
      }
    }
    const list = make("ol");
    const steps = Array.isArray(chain.stages) ? chain.stages : [];
    const rife = chain.rife;
    const rifeRow = () => {
      const row = make("li");
      row.append(make("strong", t("stageRife") + " · " + String(rife.model || "RIFE")));
      row.append(make("span", [
        t("frameFactor") + " " + rife.factorNumerator + "/" + rife.factorDenominator,
        t(rife.beforeUpscale ? "beforeSpatial" : "afterSpatial"),
        rife.ensemble ? t("ensemble") : "",
        rife.sceneDetectEnhanced ? t("sceneEnhanced") : "",
        Number.isFinite(rife.sceneThreshold) ? t("sceneThreshold") + " " + rife.sceneThreshold : ""
      ].filter(Boolean).join(" · ")));
      return row;
    };
    const hasSeparateRife = rife?.enabled && !steps.some(step => step.kind === "rife");
    if (hasSeparateRife && rife.beforeUpscale) list.append(rifeRow());
    for (const stage of steps) list.append(stageRow(stage));
    if (hasSeparateRife && !rife.beforeUpscale) list.append(rifeRow());
    section.append(list);
    content.append(section);
  }
  if (processingChoice?.anime4kId) {
    const shader = capabilities.anime4k.find(item => item.id === processingChoice.anime4kId);
    const section = make("section", "", "processing-chain");
    section.append(make("p", t("anime4kFinish")), make("p", translated(shader?.label, processingChoice.anime4kId) +
      " · " + t("outputScale") + " " + (processingChoice.anime4kScale || 2) + "×"));
    content.append(section);
  }
  el("processing-details").hidden = !content.childElementCount;
}

function placeProcessing() {
  const inTitle = !!details?.releases.length && !el("title-view").hidden;
  const target = el(inTitle ? "processing-title-slot" : "processing-direct-slot");
  const panel = el("processing-panel");
  if (panel.parentElement !== target) target.append(panel);
  el("configure-processing").hidden = !inTitle;
  el("direct-processing-summary").hidden = !inTitle;
}

function modelNote() {
  const verdict = processingAdmission();
  const selected = verdict.selection || selectedNativeChoice();
  const note = [t(originalProcessing() ? "processingNone" : "processingStream")];
  if (verdict.ok && (selected?.sourceDependent || verdict.backend?.validationRequired)) note.push(t("processingValidate"));
  const shaderOnly = selected?.chains?.length ? selected.chains.every(chain => chain.requiresAji === false) :
    selected?.requiresAji === false;
  if (verdict.ok && shaderOnly && verdict.backend?.requiresAji === false) note.push(t("processingNoBackend"));
  if (playing) note.push(t("processingApply"));
  el("model-note").textContent = note.join(" ");
  el("model-note").dataset.processing = String(!originalProcessing());
  if (capabilities) status("processing-availability", verdict.ok ? "" : verdict.reason, {raw: true, error: !verdict.ok && !capabilitiesLoading});
  el("processing-reason-details").hidden = verdict.ok || !verdict.detail;
  el("processing-reason-detail").textContent = verdict.detail || "";
  el("direct-processing-summary").textContent = t("directProcessing") + ": " + processingLabel();
  const original = el("direct-original");
  if (!originalProcessing()) original.checked = false;
  original.disabled = !originalProcessing();
  original.title = original.disabled ? t("processingOffRequired") : "";
  updateTransport();
}

async function loadCapabilities() {
  const version = ++capabilitiesVersion;
  capabilitiesLoading = true;
  renderProcessing();
  try {
    const found = await request("capabilities");
    if (version !== capabilitiesVersion) return;
    if (found.schema !== "mikai.companion.capabilities/1" || typeof found.revision !== "string" ||
        !Array.isArray(found.families) || !Array.isArray(found.backends) ||
        !Array.isArray(found.selections) || !Array.isArray(found.anime4k)) throw new Error("capabilitiesFailed");
    found.families = found.families.filter(item => ["none", "standard", "prepared-native"].includes(item?.id));
    found.backends = found.backends.filter(item => typeof item?.id === "string");
    found.selections = found.selections.filter(item => typeof item?.id === "string" &&
      typeof item.family === "string" && Array.isArray(item.backends));
    found.anime4k = found.anime4k.filter(item => typeof item?.id === "string");
    capabilities = found;
    if (!processingChoice) {
      let saved;
      try { saved = JSON.parse(storage.read("mikai-web-processing") || "null"); } catch { /* Use the PC selection. */ }
      const initial = saved && typeof saved.family === "string" ? saved : found.current;
      processingChoice = initial && ["none", "standard", "prepared-native"].includes(initial.family) ? {
        family: initial.family, selectionId: String(initial.selectionId || ""),
        backend: typeof initial.backend === "string" ? initial.backend : null,
        anime4kId: initial.anime4kId === "off" ? "" : String(initial.anime4kId || ""),
        anime4kScale: [1, 2, 4].includes(Number(initial.anime4kScale)) ? Number(initial.anime4kScale) : 2
      } : {family: "none", selectionId: "", backend: null, anime4kId: ""};
    }
  } catch {
    if (version !== capabilitiesVersion) return;
    capabilities = null;
  } finally {
    if (version === capabilitiesVersion) {
      capabilitiesLoading = false;
      renderProcessing();
    }
  }
}

function changeProcessing(field, value) {
  processingChoice ||= {family: "none", selectionId: "", backend: null, anime4kId: ""};
  processingChoice[field] = value;
  if (field === "family") { processingChoice.selectionId = ""; processingChoice.backend = null; }
  if (field === "selectionId" && !selectedNativeChoice()?.backends.some(item => item.id === processingChoice.backend)) {
    processingChoice.backend = null;
  }
  renderProcessing();
  storage.write("mikai-web-processing", JSON.stringify(processingChoice));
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
  placeProcessing();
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
  const allowed = processingAdmission().ok;
  el("play").disabled = preparing || stopping || !!ownedReceipt?.pending || !currentEpisodes().length || !allowed;
  el("link-form").querySelector("button").disabled = stopping || stopInFlight ||
    (!!ownedReceipt?.pending && preparing) || !(allowed || (el("direct-original").checked && originalProcessing()));
  selectEpisode(false);
}


function producerStageLabel(stage) {
  const key = {
    resolving: "resolving", starting: "startingProcessing", downloading: "downloading",
    source: "downloading", "fetching-source": "downloading", "downloading-source": "downloading",
    "downloading-models": "preparingModels", models: "preparingModels", preparing: "preparingProcessing",
    "preparing-models": "preparingModels", "building-engine": "buildingEngine",
    "building-engines": "buildingEngine", building: "buildingEngine",
    encoding: "processingVideo", processing: "processingVideo", animejanai: "processingVideo",
    converting: "converting", buffering: "buffering", finished: "processingComplete",
    complete: "processingComplete"
  }[stage];
  return t(key || "processingVideo");
}

function bufferedAhead() {
  if (!mediaUrl || !Number.isFinite(video.currentTime)) return 0;
  for (let index = 0; index < video.buffered.length; ++index) {
    if (video.currentTime >= video.buffered.start(index) - 0.1 &&
        video.currentTime <= video.buffered.end(index)) {
      return Math.max(0, video.buffered.end(index) - video.currentTime);
    }
  }
  return 0;
}

function updateProducerMetrics() {
  const lines = [];
  if (Number.isFinite(producerState?.producedUntilSeconds) && producerState.producedUntilSeconds >= 0) {
    lines.push(t("processedReady") + " " + clock(producerState.producedUntilSeconds) +
      (Number.isFinite(producerState.sourceDurationSeconds) && producerState.sourceDurationSeconds > 0 ?
        " / " + clock(producerState.sourceDurationSeconds) : ""));
  }
  if (mediaUrl) {
    if (video.seekable.length) {
      const ranges = Array.from({length: video.seekable.length}, (_, index) =>
        clock(video.seekable.start(index)) + "–" + clock(video.seekable.end(index)));
      lines.push(t("seekableRange") + " " + ranges.join(", "));
    }
    lines.push(t("bufferedAhead") + " " + clock(bufferedAhead()));
  }
  if (producerState?.sourceFetchComplete === false) lines.push(t("sourceArriving"));
  el("producer-metrics").textContent = lines.join(" · ");
}

function renderActiveProcessing() {
  const node = el("active-processing");
  node.hidden = !playing || (!playing.processing && !effectiveProcessing);
  const appliedDetails = el("active-processing-details");
  appliedDetails.hidden = true;
  if (node.hidden) { node.textContent = ""; return; }
  const effective = effectiveProcessing;
  const label = translated(effective?.label, playing.processingLabel || processingLabel(playing.processing));
  const facts = [label];
  if (effective?.backend) {
    const backend = capabilities?.backends.find(item => item.id === effective.backend);
    facts.push(translated(backend?.label, effective.backend));
  }
  if (Number.isInteger(effective?.selectedChain)) facts.push(t("chain") + " " + effective.selectedChain);
  if (Number.isInteger(effective?.sourceMatchedChain)) facts.push(t("sourceRule") + " " + effective.sourceMatchedChain);
  const output = effective?.output;
  if (output?.width > 0 && output?.height > 0) facts.push(output.width + "×" + output.height);
  const observedFps = output?.fpsNumerator > 0 && output?.fpsDenominator > 0 ?
    output.fpsNumerator / output.fpsDenominator : output?.measuredFps;
  if (Number.isFinite(observedFps) && observedFps > 0) {
    facts.push(new Intl.NumberFormat(locale, {maximumFractionDigits: 3}).format(observedFps) + " FPS");
  }
  const applied = effective?.nativeProcessingConfirmed === true;
  node.dataset.effective = String(applied);
  node.textContent = t(applied ? "activeProcessing" : effective ? "selectedProcessing" : "requestedProcessing") + ": " + facts.join(" · ");
  if (effective?.note) node.textContent += ". " + translated(effective.note);
  const stages = Array.isArray(effective?.stages) ? effective.stages.filter(stage => stage && typeof stage === "object") : [];
  if (stages.length) {
    el("active-processing-stages").replaceChildren(...stages.map(stageRow));
    appliedDetails.hidden = false;
  }
}

function updatePreparation() {
  const panel = el("preparation");
  panel.hidden = !playing || stopping || (!preparing && !producerState);
  if (panel.hidden) return;
  const complete = producerState?.processingComplete === true;
  const failed = producerState?.failed === true;
  panel.dataset.playing = String(!!mediaUrl);
  panel.dataset.complete = String(complete || failed);
  panel.dataset.failed = String(failed);
  el("preparation-title").textContent = failed ? t("stageFailed") :
    complete ? t("processingComplete") : producerStageLabel(producerState?.stage || phase);
  const elapsed = clock((Date.now() - preparationStarted) / 1000);
  el("preparation-note").textContent = [
    t(originalProcessing(playing.processing || {family: playing.model ? "standard" : "none"}) ? "processingNone" : "processingStream"),
    complete || failed ? "" : elapsed + " " + t("elapsed"),
    !complete && !failed && mediaUrl ? t("seekProducedNote") : ""
  ].filter(Boolean).join(" · ");
  const percent = producerState?.progress;
  const determinate = Number.isFinite(percent) && percent >= 0 && !failed;
  const progress = el("preparation-progress");
  progress.hidden = !determinate;
  if (determinate) {
    progress.value = Math.min(100, percent);
    progress.setAttribute("aria-label", el("preparation-title").textContent);
    progress.setAttribute("aria-valuetext", Math.round(progress.value) + "% " + t("percentComplete"));
  }
  updateProducerMetrics();
}

function updateProducer(state) {
  const reported = state.producer && typeof state.producer === "object" ? state.producer : {};
  producerState = {
    ...reported,
    stage: typeof reported.stage === "string" ? reported.stage : phases[state.phase] || "resolving",
    progress: Object.prototype.hasOwnProperty.call(reported, "progress") ? reported.progress : state.progress,
    ready: state.ready === true,
    processingComplete: reported.processingComplete === true || state.finished === true,
    failed: !!state.error
  };
  effectiveProcessing = state.effectiveProcessing || null;
  renderActiveProcessing();
  updatePreparation();
}

function setPreparing(active, state = null) {
  if (active && !preparing && !producerState) preparationStarted = Date.now();
  preparing = active;
  if (state) updateProducer(state);
  else if (active) phase = "resolving";
  const ongoing = active || (producerState && !producerState.processingComplete && !producerState.failed);
  if (ongoing && !preparationTimer) preparationTimer = setInterval(updatePreparation, 1000);
  if (!ongoing) { clearInterval(preparationTimer); preparationTimer = 0; }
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
  renderActiveProcessing();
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
  producerState = null;
  effectiveProcessing = null;
  setPreparing(false);
  renderActiveProcessing();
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


function validPlaybackSource(source) {
  if (!source || typeof source !== "object") return false;
  if (source.kind === "catalogue") return validRef(source.ref) &&
    typeof source.release === "string" && typeof source.episode === "string";
  if (source.kind !== "direct" || typeof source.url !== "string" || source.url.length > 4096) return false;
  try {
    const url = new URL(source.url);
    return ["http:", "https:"].includes(url.protocol) && !url.username && !url.password;
  } catch { return false; }
}

function selectedPlayback() {
  if (!details || !episode.value || !release.value || !processingAdmission().ok) return null;
  const processing = processingSnapshot();
  return {
    ref: details.ref, title: details.title || details.ref, release: release.value, episode: episode.value,
    height: el("height").value, model: processing.selectionId,
    source: {kind: "catalogue", ref: details.ref, release: release.value, episode: episode.value,
      height: Number(el("height").value)},
    processing, processingLabel: processingLabel(processing),
    episodes: currentEpisodes().map(item => ({number: item.number, label: item.label || ""}))
  };
}

function startEpisode(selection = selectedPlayback()) {
  if ((!selection?.source && !selection?.ref) || stopping || stopInFlight) return;
  if (ownedReceipt?.pending) { recoverPlayback(ownedReceipt); return; }
  saveProgress();
  const previous = ownedReceipt?.id || playbackId;
  let receipt;
  try {
    const requestId = newRequestId();
    const source = selection.source || {kind: "catalogue", ref: selection.ref,
      release: selection.release, episode: selection.episode, height: Number(selection.height) || 1080};
    if (!validPlaybackSource(source)) throw new Error("invalidRequest");
    const processing = selection.processing || processingSnapshot();
    const snapshot = JSON.parse(JSON.stringify({...selection, source, processing,
      episodes: selection.episodes || []}));
    receipt = {id: requestId, requestId, previous, pending: true, submitted: false,
      stopping: false, selection: snapshot,
      payload: {schema: "mikai.companion.play/2", requestId, previous, source: snapshot.source,
        processing: snapshot.processing}};
    // Persist the complete immutable request before sending it. Replay must not
    // pick up a newly edited PC profile or a different selection being browsed.
    rememberReceipt(receipt, true);
  } catch (error) {
    status(playing ? "player-status" : selection?.direct ? "external-status" : "availability",
      error.message, {error: true});
    return;
  }
  detachVideo();
  mediaFinished = false;
  directUrl = "";
  producerState = null;
  effectiveProcessing = null;
  if (selection.ref) {
    storage.write("mikai-release:" + selection.ref, selection.release);
    storage.write("mikai-episode:" + selection.ref + ":" + selection.release, selection.episode);
  }
  recoverPlayback(receipt);
}

function playbackFailure(message, raw = false, detail = "") {
  setPreparing(false);
  status("player-status", message || "videoFailed", {raw, error: true});
  if (detail && detail !== en[message]) {
    el("player-error-detail").textContent = detail;
    el("player-error-details").hidden = false;
  }
  el("retry-playback").hidden = !playing || stopping || message === "selectionChanged";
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
    updateProducer(state);
    if (state.error) {
      detachVideo();
      const known = localizedErrorKey(state.errorKey);
      playbackFailure(known || String(state.error), !known, known ? String(state.error) : "");
      return;
    }
    if (state.ready) {
      setPreparing(false, state);
      if (!mediaUrl) attachVideo(state.url, version);
      else if (el("player-status").dataset.key === "monitorRetry") status("player-status");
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
    // Every owned PC job is an episode-like EVENT stream, including direct
    // inputs. Only an explicit browser-original live link starts at its edge.
    const startPosition = ownedReceipt || playing?.ref ? 0 : -1;
    const controller = new Hls({startPosition, maxBufferLength: 24, maxMaxBufferLength: 45});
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
  const selection = {...playing, episode: next.number,
    ...(playing.source?.kind === "catalogue" ? {source: {...playing.source, episode: next.number}} : {})};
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
  const source = {kind: "direct", url: entered};
  if (!validPlaybackSource(source)) { status("external-status", "invalidLink", {error: true}); return; }
  source.url = new URL(entered).href;
  if (el("direct-original").checked) {
    if (!originalProcessing()) { status("external-status", "processingOffRequired", {error: true}); return; }
    if (!await stopPlayback()) return;
    const version = ++playbackVersion;
    playing = {direct: true, source, episodes: [], processing: {family: "none", anime4kId: ""}};
    directUrl = source.url;
    mediaFinished = true;
    placeSession();
    status("external-status");
    renderActiveProcessing();
    try { attachVideo(source.url, version); } catch (error) { playbackFailure(error.message); }
    return;
  }
  if (!processingAdmission().ok) { status("external-status", "processingUnavailable", {error: true}); return; }
  status("external-status");
  const processing = processingSnapshot();
  startEpisode({direct: true, source, episodes: [], processing, processingLabel: processingLabel(processing)});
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
el("processing-family").addEventListener("change", event => changeProcessing("family", event.target.value));
model.addEventListener("change", event => changeProcessing("selectionId", event.target.value));
el("processing-backend").addEventListener("change", event => changeProcessing("backend", event.target.value));
el("anime4k").addEventListener("change", event => changeProcessing("anime4kId", event.target.value));
el("anime4k-scale").addEventListener("change", event => changeProcessing("anime4kScale", Number(event.target.value)));
el("refresh-processing").addEventListener("click", loadCapabilities);
el("direct-original").addEventListener("change", updateTransport);
el("configure-processing").addEventListener("click", () => {
  el("processing-panel").scrollIntoView({behavior: "smooth", block: "center"});
  el("processing-family").focus({preventScroll: true});
});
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
  else if (playing?.ref || playing?.source) startEpisode(playing);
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
  if (producerState) updateProducerMetrics();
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
  if (currentMedia() && video.currentTime > 0 && !video.paused &&
      el("player-status").dataset.error !== "true") status("player-status", "bufferProcessed");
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
    if (!seekTo(Math.max(0, video.currentTime + (event.key === "ArrowLeft" ? -10 : 10)))) {
      status("player-status", "waitingForBuffer");
    }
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
loadCapabilities();
navigate();
