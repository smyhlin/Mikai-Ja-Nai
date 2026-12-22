"use strict";

const en = {
  skip: "Skip to content", catalogue: "Find something to get lost in.", yourScreen: "Your next episode",
  catalogueNote: "Explore Mikai, choose your release, and watch right here.",
  search: "Search", searchPlaceholder: "Search titles or paste a Mikai link",
  popular: "Popular now", results: "Search results", discover: "Discover", back: "Back to catalogue",
  synopsis: "Synopsis", previous: "Previous", next: "Next", loading: "Loading…", empty: "No titles found. Try another name.",
  catalogueFailed: "The Mikai catalogue is unavailable. Try again in a moment.",
  invalidRequest: "The selection could not be opened.", busy: "Mikai is busy. Try again in a moment.",
  playbackBusy: "Another stream is active on the PC. You can stop it and start your selection here.",
  playbackRecoveryHeading: "Another stream is active",
  playbackRecoveryNote: "Stopping the previous stream also stops it on the other screen. Your selection will start here.",
  playbackRecoveryAction: "Stop it and play here",
  playbackAvailable: "The previous stream has ended. Try again to start your selection.",
  recoveryChanged: "Playback changed on the PC. Review the current stream before continuing here.",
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
  completionSyncFailed: "Episode finished, but Mikai Web could not confirm it was marked watched on your PC.",
  continueAt: "Continue at", chooseEpisode: "Choose an episode", qualityNote: "Requested quality is used when available."
};
Object.assign(en, {
  streamEncoding: "Stream encoding", encodingPreset: "Encoding preset",
  encodingSpeed: "Speed", encodingBalanced: "Balanced", encodingQuality: "Quality",
  deliveryBudget: "Delivery budget", deliveryNative: "Native output",
  encodingQualityValue: "CRF / CQ", encodingDefault: "Automatic", bitrateCeiling: "Maximum video bitrate",
  segmentDuration: "HLS segment duration", cpuThreads: "CPU encoder threads", encodingAutoThreads: "Auto",
  deliveryNote: "Delivery limits apply after picture processing; they do not change the selected neural graph.",
  processingSpeed: "Processing speed", processingFps: "Processing FPS", streamBitrate: "Stream bitrate",
  hardwareFrames: "Direct GPU frames",
  videoEncoder: "Video encoder", encoderAuto: "Auto · efficient default", encoderCpu: "CPU · H.264 (x264)", encoderGpu: "NVIDIA GPU · H.264 (NVENC)",
  encoderAutoNote: "Auto uses NVENC when available for processed streams, otherwise x264; compatible video may be copied without encoding.",
  encoderCpuNote: "Encode on the CPU to leave GPU encoding resources free for AI. The neural backend is unchanged; frame transfer and CPU speed may limit throughput.",
  encoderGpuNote: "Use NVIDIA’s hardware H.264 encoder. If unavailable, playback reports an error instead of silently switching to CPU.",
  encoderActual: "Encoder", encoderCopy: "Stream copy", encoderPending: "Requested encoder",
  transportPlay: "Play", transportPause: "Pause", transportBack: "Back 10 seconds", transportForward: "Forward 10 seconds",
  transportMute: "Mute", transportUnmute: "Unmute", transportVolume: "Volume", timelineLabel: "Playback position",
  timelineProduced: "Processed", timelineSeekable: "Seekable", timelineBuffered: "Buffered", timelineRemaining: "Not ready",
  timelineWait: "That part is not ready yet. You can seek within the available range.",
  timelineUnknown: "Total duration unknown"
});
const uk = {
  skip: "Перейти до вмісту", catalogue: "Знайдіть аніме для себе.", yourScreen: "Ваша наступна серія",
  catalogueNote: "Переглядайте Mikai, вибирайте реліз і дивіться просто тут.",
  search: "Пошук", searchPlaceholder: "Назва або посилання Mikai",
  popular: "Популярне зараз", results: "Результати пошуку", discover: "Відкривайте нове", back: "До каталогу",
  synopsis: "Опис", previous: "Назад", next: "Далі", loading: "Завантаження…", empty: "Тайтлів не знайдено. Спробуйте іншу назву.",
  catalogueFailed: "Каталог Mikai недоступний. Спробуйте ще раз за хвилину.",
  invalidRequest: "Не вдалося відкрити вибране.", busy: "Mikai зайнятий. Спробуйте ще раз за хвилину.",
  playbackBusy: "На ПК уже запущено інший потік. Можна зупинити його й запустити вибране тут.",
  playbackRecoveryHeading: "Інший потік ще активний",
  playbackRecoveryNote: "Зупинка попереднього потоку завершить його відтворення й на іншому екрані. Вибране відео запуститься тут.",
  playbackRecoveryAction: "Зупинити його й дивитися тут",
  playbackAvailable: "Попередній потік уже завершено. Спробуйте ще раз запустити вибране відео.",
  recoveryChanged: "Відтворення на ПК змінилося. Перевірте поточний потік перед переходом сюди.",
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
  completionSyncFailed: "Серію завершено, але Mikai Web не вдалося підтвердити, що її позначено переглянутою на ПК.",
  continueAt: "Продовжити з", chooseEpisode: "Виберіть серію", qualityNote: "Вибрана якість використовується, якщо вона доступна."
};

Object.assign(uk, {
  streamEncoding: "Кодування потоку", encodingPreset: "Пресет кодування",
  encodingSpeed: "Швидкість", encodingBalanced: "Баланс", encodingQuality: "Якість",
  deliveryBudget: "Обмеження потоку", deliveryNative: "Роздільність обробки",
  encodingQualityValue: "CRF / CQ", encodingDefault: "Автоматично", bitrateCeiling: "Максимальний бітрейт відео",
  segmentDuration: "Тривалість HLS-сегмента", cpuThreads: "Потоки CPU-кодувальника", encodingAutoThreads: "Авто",
  deliveryNote: "Обмеження застосовуються після обробки зображення і не змінюють вибрану нейромережу.",
  processingSpeed: "Швидкість обробки", processingFps: "FPS обробки", streamBitrate: "Бітрейт потоку",
  hardwareFrames: "Прямі GPU-кадри",
  videoEncoder: "Відеокодувальник", encoderAuto: "Авто · оптимальний вибір", encoderCpu: "CPU · H.264 (x264)", encoderGpu: "NVIDIA GPU · H.264 (NVENC)",
  encoderAutoNote: "Авто використовує NVENC для оброблених потоків, якщо доступний, інакше x264. Сумісне відео може передаватися без перекодування.",
  encoderCpuNote: "Кодування на CPU звільняє ресурси GPU для AI. Рушій нейромережі не змінюється; передавання кадрів і швидкість CPU можуть обмежувати продуктивність.",
  encoderGpuNote: "Апаратний H.264-кодувальник NVIDIA. Якщо недоступний, буде показано помилку без прихованого переходу на CPU.",
  encoderActual: "Кодувальник", encoderCopy: "Без перекодування", encoderPending: "Вибраний кодувальник",
  transportPlay: "Відтворити", transportPause: "Пауза", transportBack: "Назад на 10 секунд", transportForward: "Вперед на 10 секунд",
  transportMute: "Вимкнути звук", transportUnmute: "Увімкнути звук", transportVolume: "Гучність", timelineLabel: "Позиція відтворення",
  timelineProduced: "Оброблено", timelineSeekable: "Доступно", timelineBuffered: "Буфер", timelineRemaining: "Ще не готово",
  timelineWait: "Цей фрагмент ще не готовий. Перемотування доступне в готовому діапазоні.",
  timelineUnknown: "Повна тривалість невідома"
});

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
  processingReset: "Reset to Balanced",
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
  processingReset: "Скинути до Balanced",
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
const tvMode = window.MikaiTv?.enabled === true;
const defaultDelivery = tvMode ? "1080p30" : "native";
let tvRemote = null;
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
let mediaAttachment = 0;
let tvNativeHls = false;
let mediaFinished = false;
let completionHandled = false;
let completionAdvancePending = false;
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
let playbackRecovery = null;
let effectiveProcessing = null;
let timelineScrubbing = false;
let queuedSeek = null;
let queuedSeekPlayIntent = null;
let failedResume = null;
let directRetrySeek = null;
let pendingReloadSeek = null;
let stopFocusOwned = false;
let pendingPlaybackLink = null;
let queuedProgress = null;
let queuedProgressScheduled = false;
let sharedContinueEntries = [];
const continuePages = new Map();
let lastContinuePage = 1;
let queuedRemoteCommands = [];
let playbackProvider = "";
let pendingHistoryRewind = null;
let seekTarget = null;
let desiredPlaying = true;
let rememberedDuration = 0;
let sharedRecent = [];
let sharedHistoryReady = false;
const histories = new Map();
let historyRefresh = null;
let lastProgressReport = "";
let progressPending = false;
Object.assign(en, {homeTitle:"Watch something great.", homeSubtitle:"Pick up where you left off on your PC.",
  refreshHistory:"Refresh from PC", recentlyOpened:"Recently opened", sharedHistory:"Synced with PC",
  watched:"Watched", historyUnavailable:"PC history unavailable"});
Object.assign(uk, {homeTitle:"Час дивитися аніме", homeSubtitle:"Продовжуйте перегляд з того місця, де зупинилися на ПК.",
  refreshHistory:"Оновити з ПК", recentlyOpened:"Нещодавно відкриті", sharedHistory:"Синхронізовано з ПК",
  watched:"Переглянуто", historyUnavailable:"Історія ПК недоступна"});
function streamOrigin() {
  return ownedReceipt ? Math.max(0, Number(producerState?.streamStartSeconds ?? playing?.startSeconds) || 0) : 0;
}
function absolutePosition() {
  if (!mediaUrl && seekTarget !== null) return seekTarget;
  return streamOrigin() + (mediaUrl && Number.isFinite(video.currentTime) ? video.currentTime : 0);
}
Object.assign(en, {
  seekOutOfRange: "This position is outside the available episode.",
  retiring: "Replacing the previous stream…",
  seekingAt: "Preparing playback from", seekRestart: "Seek anywhere. The PC restarts processing if needed.",
  timelineWait: "This position is unavailable in the current live stream.",
  encodingAdvanced: "Advanced encoding", processingAdvanced: "Advanced picture settings",
  timelineProduced: "Ready on PC", timelineRemaining: "On demand",
  encodingReset: "Reset encoding", pictureSummary: "Picture", streamSummary: "Stream",
  processingStream: "Your PC processes the video as you watch.",
  seekProducedNote: "Seek anywhere — the PC prepares the new position."
});
Object.assign(uk, {
  seekOutOfRange: "Ця позиція за межами доступного епізоду.",
  retiring: "Заміна попереднього потоку…",
  seekingAt: "Підготовка відтворення з", seekRestart: "Перемотуйте куди завгодно. За потреби ПК почне обробку з нової позиції.",
  timelineWait: "Ця позиція недоступна в поточному прямому ефірі.",
  encodingAdvanced: "Розширене кодування", processingAdvanced: "Розширені налаштування зображення",
  timelineProduced: "Готово на ПК", timelineRemaining: "За запитом",
  encodingReset: "Скинути кодування", pictureSummary: "Зображення", streamSummary: "Потік",
  processingStream: "ПК обробляє відео під час перегляду.",
  seekProducedNote: "Перемотуйте куди завгодно — ПК підготує нову позицію."
});
const encodingControls = {
  preset: ["encoding-preset", false],
  quality: ["encoding-quality", true],
  maxBitrateKbps: ["encoding-bitrate", true],
  segmentSeconds: ["encoding-segment", true],
  cpuThreads: ["encoding-threads", true],
  delivery: ["delivery-budget", false]
};
function streamEncodingChoice() {
  return Object.fromEntries(Object.entries(encodingControls).map(([key, [id, numeric]]) =>
    [key, numeric ? Number(el(id).value) : el(id).value]));
}
const videoEncoderChoice = () => ["cpu", "nvenc"].includes(el("video-encoder").value) ? el("video-encoder").value : "auto";
function encoderLabel(value) {
  return t(({auto: "encoderAuto", cpu: "encoderCpu", libx264: "encoderCpu",
    nvenc: "encoderGpu", h264_nvenc: "encoderGpu", copy: "encoderCopy"})[value] || "encoderAuto");
}
function renderEncoderNote() {
  el("cpu-threads-field").hidden = videoEncoderChoice() === "nvenc";
  el("encoder-note").textContent = t(({auto: "encoderAutoNote", cpu: "encoderCpuNote", nvenc: "encoderGpuNote"})[videoEncoderChoice()]);
  renderSettingsSummary();
}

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
  if (receipt.recoveryToken != null && (typeof receipt.recoveryToken !== "string" ||
      !/^[a-f0-9]{32}$/.test(receipt.recoveryToken))) delete receipt.recoveryToken;
  ownedReceipt = receipt;
  playbackId = receipt.id;
  playing = selection;
  if (receipt.stopping) { stopPlayback(); return; }
  recoverPlayback(receipt);
}

function watchReceipt(receipt, version, signal) {
  monitor(receipt.id, version, signal).catch(error => {
    if (version !== playbackVersion || error.name === "AbortError") return;
    if (error.message === "sessionEnded") {
      rememberFailedPlayhead();
      if (failedResume && failedResume.version === playbackVersion) failedResume.ended = true;
      forgetReceipt(receipt.id);
    }
    playbackFailure(error.message);
  });
}

async function acceptReceipt(receipt) {
  if (!receipt.pending) return;
  receipt.submitted = true;
  if (ownedReceipt?.id === receipt.id) rememberReceipt(receipt, true);
  const selection = receipt.selection;
  const payload = receipt.payload || {
    ref: selection.ref, release: selection.release, episode: selection.episode,
    height: selection.height, model: selection.model, previous: receipt.previous || "",
    requestId: receipt.requestId
  };
  let result;
  for (let attempt = 0; ; ++attempt) {
    try { result = await request("play", payload, "POST"); break; }
    catch (error) {
      // Retrying a receipt uses exactly the same immutable request. Never
      // mistake a different tab's ownership conflict for a retiring producer.
      if (error.message !== "retiring" || attempt >= 40 ||
          ownedReceipt?.id !== receipt.id || ownedReceipt.stopping) throw error;
      await new Promise(resolve => setTimeout(resolve, 250));
    }
  }
  if (result.id !== receipt.id) throw new Error("invalidRequest");
  receipt.pending = false;
  receipt.previous = "";
  if (ownedReceipt?.id === receipt.id) rememberReceipt(receipt);
}

function recoverPlayback(receipt) {
  clearPlaybackRecovery();
  const version = ++playbackVersion;
  pollController?.abort();
  pollController = new AbortController();
  const signal = pollController.signal;
  playing = receipt.selection;
  rememberedDuration = Number(playing.durationHint) || rememberedDuration;
  seekTarget = playing.explicitSeek ? Number(playing.startSeconds) || 0 : null;
  const savedCheckpoint = Number(receipt.resumePosition);
  const originSeconds = Number(playing.startSeconds) || 0;
  pendingReloadSeek = Number.isFinite(savedCheckpoint) && savedCheckpoint > originSeconds + 1
    ? {id: receipt.id, position: savedCheckpoint} : null;
  desiredPlaying = typeof receipt.paused === "boolean" ? !receipt.paused : playing.playAfterSeek !== false;
  stopping = false;
  el("retry-playback").hidden = true;
  status("player-status");
  if (seekTarget !== null) {
    screen.hidden = false;
    el("now-playing").textContent = playbackLabel();
  }
  setPreparing(true);
  placeSession();
  if (receipt.recoveryToken) { phase = "retiring"; updatePreparation(); }
  queueCommand(async () => {
    if (version !== playbackVersion) return;
    // Consent is saved before cancellation. A lost response/reload repeats only
    // this exact generation token, never a newly discovered playback.
    if (receipt.recoveryToken) {
      const stopped = await request("stop-active", {recoveryToken: receipt.recoveryToken}, "POST", signal);
      if (stopped.stopped !== true) throw new Error("invalidRequest");
      if (version !== playbackVersion || ownedReceipt?.id !== receipt.id || receipt.stopping) return;
      delete receipt.recoveryToken;
      rememberReceipt(receipt, true);
    }
    await acceptReceipt(receipt);
    if (version !== playbackVersion) return;
    if (queuedSeek !== null) {
      const target = queuedSeek;
      const intent = queuedSeekPlayIntent;
      queuedSeek = queuedSeekPlayIntent = null;
      restartAt(target, intent);
      return;
    }
    watchReceipt(receipt, version, signal);
  }).catch(error => {
    if (version !== playbackVersion) return;
    if (error.message === "recoveryChanged") {
      delete receipt.recoveryToken;
      if (ownedReceipt?.id === receipt.id) rememberReceipt(receipt);
    }
    if (error.message === "sessionEnded") {
      rememberFailedPlayhead();
      if (failedResume && failedResume.version === playbackVersion) failedResume.ended = true;
      forgetReceipt(receipt.id);
    }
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
    if (error) setPlayerSize(false);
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
    ["external-url", "directLabel"], ["speed", "speed"], ["fullscreen", "fullscreen"],
    ["app-navigation", "mainNavLabel"], ["pages", "cataloguePagesLabel"],
    ["playback", "episodeSelectionLabel"], ["watch-dock", "activePlayerLabel"],
    ["player-panel-tabs", "playerOptions"]]) el(id)?.setAttribute("aria-label", t(key));
  el("height").title = t("qualityNote");
  for (const [id,key] of [["nav-open-link","openLink"],["player-focus","playerFocus"]]) el(id)?.setAttribute("aria-label",t(key));
  el("player-more")?.querySelector("summary")?.setAttribute("aria-label",t("playerOptions"));
  renderEncoderNote();
  updatePlayerChrome();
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
  if (["home","browse"].includes(currentView)) { updateNavigation(currentView); refreshCatalogueTools(); }
  if (details) renderTitleExtras();
  renderTrackControls(); updatePlayerLink();
  setPlayerSize(el("watch-dock").dataset.playerSize === "compact");
  updateIntegratedPlayerLabels();
}

async function request(route, params = {}, method = "GET", signal = undefined) {
  const controller = new AbortController();
  const abort = () => controller.abort();
  if (signal?.aborted) controller.abort();
  else signal?.addEventListener("abort", abort, {once: true});
  let timedOut = false;
  const terminalProgress = route === "progress" && params.finished === "1";
  const deadline = route === "metadata" ? 45000 : terminalProgress ? 5000 : 15000;
  const timer = setTimeout(() => { timedOut = true; controller.abort(); }, deadline);
  try {
    const jsonRequest = method === "POST" && (params.schema === "mikai.companion.play/2" ||
      ["history-action","url-history-action","desktop-action","account-action","favourite-action","stop-active"].includes(route));
    const search = jsonRequest ? "" : "?" + new URLSearchParams(params);
    const response = await fetch("api/" + route + search, {
      method, cache: "no-store", credentials: "omit",
      headers: {"X-Mikai-Companion": "1", ...(jsonRequest ? {"Content-Type": "application/json"} : {})},
      ...(jsonRequest ? {body: JSON.stringify(params)} : {}),
      signal: controller.signal
    });
    const body = await response.json().catch(error => {
      // A connection can drop after headers but before the JSON body arrives.
      // Preserve that transport failure instead of treating it as bad JSON.
      if (terminalProgress && response.ok && (error instanceof TypeError || error.name === "AbortError")) throw error;
      return null;
    });
    if (!response.ok) {
      const key = route.startsWith("account") && [401,403].includes(response.status) ? "accountAccessFailed" :
        response.status === 429 ? "rateLimited" : response.status === 409 && body?.error === "busy" ? "playbackBusy" :
        body?.error || (response.status === 404 ? "sessionEnded" : "invalidRequest");
      const error=new Error(localizedErrorKey(key)||"invalidRequest");error.status=response.status;throw error;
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

function browseRoute(search = "", number = 1, filters = browseFilters) {
  const values = {q: search, page: number, ...filters};
  return "#browse?" + new URLSearchParams(Object.entries(values).filter(([, value]) => value !== "" && value != null));
}

function parseBrowse(route) {
  const params = new URLSearchParams(route.startsWith("#browse?") ? route.slice(8) : "");
  const number = Number(params.get("page") || 1);
  return {query: (params.get("q") || "").slice(0, 120), page: Number.isInteger(number) ? Math.min(100, Math.max(1, number)) : 1,
    filters: readFilters(params)};
}

function go(route) {
  if ((location.hash || "#") === route) navigate(true);
  else location.hash = route;
}

function normalizeProviderKey(value) {
  const key = String(value || "").trim().toLowerCase();
  return key === "moonanime" ? "moon" : key;
}

function parsePlaybackLink(text) {
  try {
    const url = new URL(text);
    if (url.protocol === "mikai-janai:" && url.hostname === "play") {
      const ref = (url.searchParams.get("ref") || "").trim();
      if (!validRef(ref)) return null;
      const team = (url.searchParams.get("team") || "").trim();
      const rawProvider = (url.searchParams.get("provider") || url.searchParams.get("p") || "").trim();
      const provider = normalizeProviderKey(rawProvider);
      const episodeNum = (url.searchParams.get("episode") || url.searchParams.get("ep") || "").trim();
      const releaseId = (url.searchParams.get("release") || "").trim();
      const rawTime = url.searchParams.get("t");
      let timeSec = null;
      if (rawTime !== null && rawTime.trim() !== "") {
        const parsedTime = Number(rawTime);
        if (Number.isFinite(parsedTime) && parsedTime >= 0 && parsedTime <= 86400) timeSec = parsedTime;
      }
      return {ref, team, provider, rawProvider, episode: episodeNum, release: releaseId, timeSec, playback: true};
    }
    if (!["www.mikai.me", "mikai.me"].includes(url.hostname) ||
        !["https:", "http:"].includes(url.protocol) || url.username || url.password) return null;
    const match = /^\/anime\/([^/]+)\/?$/.exec(url.pathname);
    const ref = match ? decodeURIComponent(match[1]) : "";
    return validRef(ref) ? {ref, playback: false} : null;
  } catch { return null; }
}

function titleFromLink(text) {
  return parsePlaybackLink(text)?.ref || "";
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
  const filtered = Object.keys(browseFilters).length > 0;
  el("results-heading").textContent = t(query || filtered ? "results" : currentView === "browse" ? "allTitles" : "popular");
  el("results-context").textContent = query ? "“" + query + "”" : t("discover");
  el("clear-search").hidden = !query && !filtered;
  el("results").replaceChildren(...data.items.map(item => animeCard(item)));
  el("pages").hidden = data.pages < 2;
  el("page").textContent = data.page + " / " + data.pages;
  el("previous").disabled = data.page <= 1;
  el("next").disabled = data.page >= data.pages;
  status("catalogue-status", data.items.length ? "" : "empty");
}

async function search(version, signal, force) {
  const aliases = {genres_exclude:"genresExclude",tags_exclude:"tagsExclude",genres_match:"genresMatch",tags_match:"tagsMatch",year_from:"yearFrom",year_to:"yearTo",license_holders:"licenseHolders",license_platforms:"licensePlatforms"};
  const params = {q:query,page,...(currentView === "browse" && !browseFilters.sort ? {sort:"name"} : {}),...Object.fromEntries(Object.entries(browseFilters).map(([key,value]) => [aliases[key] || key,value]))};
  if (params.licensesMatch === "all") params.licensesMatch = "exact";
  const key = JSON.stringify(params);
  el("retry-catalogue").hidden = true;
  el("clear-search").hidden = !query && !Object.keys(browseFilters).length;
  el("results-heading").textContent = t(query || Object.keys(browseFilters).length ? "results" : currentView === "browse" ? "allTitles" : "popular");
  el("results-context").textContent = query ? "“" + query + "”" : t("discover");
  if (!force && cache.has(key)) {
    el("results").setAttribute("aria-busy", "false");
    results = cache.get(key);
    renderResults(results);
    return;
  }
  results = null;
  status("catalogue-status", "loading"); renderSkeleton();
  el("results").setAttribute("aria-busy", "true"); el("pages").hidden = true;
  try {
    const found = await request("search", params, "GET", signal);
    if (version !== routeVersion) return;
    if (!Array.isArray(found.items)) throw new Error("catalogueFailed");
    found.items = found.items.filter(item => validRef(item?.ref));
    found.page = page; found.pages = Math.max(page, Math.min(100, Number(found.pages) || page));
    results = found; cache.set(key, found);
    if (cache.size > 12) cache.delete(cache.keys().next().value);
    renderResults(found);
  } catch (error) {
    if (version !== routeVersion || error.name === "AbortError") return;
    el("results").replaceChildren(); status("catalogue-status", error.message, {error:true}); el("retry-catalogue").hidden = false;
  } finally { if (version === routeVersion) el("results").setAttribute("aria-busy", "false"); }
}

function currentRelease() { return details?.releases.find(item => item.id === release.value); }
function currentEpisodes() { return currentRelease()?.episodes || []; }

function setTitle() {
  const title = rowTitle(details) || details.ref;
  el("title").textContent = title;
  document.title = title + " · Mikai Web";
  el("original").textContent = details.original === title ? "" : details.original || "";
  el("title-meta").textContent = [details.format ? enumLabel("format",details.format) : "", details.studio].filter(Boolean).join(" · ");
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
  const playable = details.releases.filter(item => item.episodes?.length);
  const active = playing?.ref === details.ref ? playing.release : "";
  const saved = storage.read("mikai-release:" + details.ref);
  const preferred = playable.filter(item => releaseMatchesFavourite(item));
  if (pendingPlaybackLink && pendingPlaybackLink.ref === details.ref) {
    const link = pendingPlaybackLink;
    pendingPlaybackLink = null;
    const matchTeam = item => !link.team || item.teams?.some(team =>
      String(team.slug || "").toLowerCase() === link.team.toLowerCase() ||
      String(team.name || "").toLowerCase() === link.team.toLowerCase());
    const matchProvider = item => !link.provider ||
      (link.episode
        ? item.episodes?.some(ep => ep.number === link.episode &&
            (ep.providers || item.providers || []).some(p => normalizeProviderKey(p) === link.provider))
        : (item.providers?.some(p => normalizeProviderKey(p) === link.provider) ||
            item.episodes?.some(ep => ep.providers?.some(p => normalizeProviderKey(p) === link.provider))));
    const matchEpisode = item => !link.episode || item.episodes?.some(ep => ep.number === link.episode);
    const matched = (link.release && playable.find(item => item.id === link.release)) ||
      playable.find(item => matchTeam(item) && matchProvider(item) && matchEpisode(item)) ||
      (link.team ? playable.find(item => matchTeam(item) && matchEpisode(item)) : null) ||
      (link.team ? playable.find(item => matchTeam(item)) : null) ||
      (!link.team && link.provider ? playable.find(item => matchProvider(item) && matchEpisode(item)) : null) ||
      (!link.team && !link.provider && link.episode ? playable.find(item => matchEpisode(item)) : null);
    details.opening = {
      release: matched?.id || "__unavailable__",
      episode: link.episode || "",
      provider: link.provider || "",
      timeSec: link.timeSec
    };
  }
  const intent = details.opening;
  const requested = intent && playable.find(item => item.id === intent.release);
  const requestedEpisode = requested?.episodes.find(item => item.number === intent.episode);
  const advertised = (requestedEpisode?.providers || requested?.providers || []).map(normalizeProviderKey);
  const opening = requested || playable.find(item => item.id === active) ||
    playable.find(item => item.id === saved) ||
    preferred.find(item => item.id === currentFavourite?.releaseId) ||
    preferred[0] || playable[0];
  if (opening) release.value = opening.id;
  if (details.history && typeof details.history === "object") histories.set(details.ref, details.history);
  const history = histories.get(details.ref);
  const current = history?.current;
  renderEpisodes(requestedEpisode?.number || (playing?.ref === details.ref ? playing.episode : current || ""));
  if (intent && (!requested || intent.episode && !requestedEpisode ||
      intent.provider && !advertised.includes(normalizeProviderKey(intent.provider)))) {
    status("availability", "updateSourceUnavailable");
  } else if (intent?.provider) {
    const availability = el("availability");
    status("availability");
    availability.textContent = t("updateSourceProvider") + " " + intent.provider;
    availability.hidden = false;
  }
  renderProcessing();
  placeProcessing();
  placeSession();
  renderTitleExtras();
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
    button.addEventListener("click", () => { episode.value = item.number; selectEpisode(); renderTitleExtras(); });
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
    const watched = histories.get(details?.ref)?.watched;
    button.dataset.watched = String(Array.isArray(watched) && watched.includes(button.dataset.episode));
    button.title = t("episodeLabel") + " " + button.dataset.episode + (button.dataset.watched === "true" ? " · " + t("watched") : "");
    button.setAttribute("aria-label", button.title);
  }
}


function translated(value, fallback = "") {
  if (typeof value === "string") return value;
  return value && typeof value === "object" ? String(value[locale] || value.en || fallback) : fallback;
}

function familyLabel(id) {
  return t({none: "processingOriginal", standard: "processingStandard", "prepared-native": "processingNative"}[id] || "processing");
}

function normalizedProcessingChoice(value) {
  if (!value || !["none", "standard", "prepared-native"].includes(value.family)) return null;
  const shader = typeof value.anime4kId === "string" && value.anime4kId !== "off" ? value.anime4kId : "";
  return {
    family: value.family,
    selectionId: value.family === "none" ? "" : String(value.selectionId || ""),
    backend: value.family !== "none" && typeof value.backend === "string" ? value.backend : null,
    anime4kId: shader,
    anime4kScale: [1, 2, 4].includes(Number(value.anime4kScale)) ? Number(value.anime4kScale) : shader ? 2 : 1
  };
}

function defaultProcessingChoice(inventory = capabilities) {
  const declared = normalizedProcessingChoice(inventory?.defaultSelection);
  if (declared) return declared;
  // Older capability responses have no explicit default. Balanced is still the
  // requested default; a missing model stays visible instead of becoming Original.
  const balanced = inventory?.selections?.find(item => item.family === "standard" && item.id === "builtin1002");
  const offered = balanced?.backends || [];
  const current = offered.find(item => item.id === inventory?.current?.backend && item.status === "selectable");
  return {
    family: "standard", selectionId: "builtin1002",
    backend: current?.id || offered.find(item => item.status === "selectable")?.id || offered[0]?.id || null,
    anime4kId: "", anime4kScale: 1
  };
}

function resetProcessingChoice() {
  if (!capabilities || capabilitiesLoading) return;
  processingChoice = defaultProcessingChoice();
  storage.write("mikai-web-processing", JSON.stringify(processingChoice));
  renderProcessing();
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
    if (el("reset-processing")) el("reset-processing").disabled = true;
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
    const balanced = choice.family === "standard" ? selections.find(item => item.id === "builtin1002") : null;
    const first = balanced || selections.find(item => item.backends.some(backend => backend.status === "selectable")) || selections[0];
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
  if (el("reset-processing")) el("reset-processing").disabled = capabilitiesLoading;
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
  const inTitle = !!details?.releases?.length && !el("title-view").hidden;
  const inPlayer = !!playing && !!el("player-processing-slot");
  const target = el(inPlayer ? "player-processing-slot" : inTitle ? "processing-title-slot" : "processing-direct-slot");
  const panel = el("processing-panel");
  if (panel.parentElement !== target) target.append(panel);
  for (const id of ["processing-title-slot", "processing-direct-slot"]) {
    const slot = el(id), link = slot.querySelector("[data-player-settings-link]");
    if (inPlayer && !link) {
      const button = actionButton(t("playerSettingsInside"), () => openPlayerPanel("processing"), "text-button");
      button.dataset.playerSettingsLink = "true";
      slot.append(button);
    } else if (!inPlayer) link?.remove();
  }
  placePlayerAutoplay(inPlayer);
  el("configure-processing").hidden = !inTitle && !inPlayer;
  el("direct-processing-summary").hidden = !inTitle && !inPlayer;
}

function renderSettingsSummary() {
  const preset = el("encoding-preset").selectedOptions[0]?.textContent || "";
  const budget = el("delivery-budget").selectedOptions[0]?.textContent || "";
  el("stream-summary").textContent = [encoderLabel(videoEncoderChoice()), preset, budget].filter(Boolean).join(" · ");
  el("picture-summary").textContent = processingChoice ? processingLabel() : "";
  updatePlayerSettingsState();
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
  el("direct-processing-summary").textContent = t("directProcessing") + ": " + processingLabel() + " · " + encoderLabel(videoEncoderChoice());
  renderSettingsSummary();
  const original = el("direct-original");
  if (!originalProcessing()) original.checked = false;
  original.disabled = !originalProcessing();
  original.title = original.disabled ? t("processingOffRequired") : "";
  updateTransport();
}

async function loadCapabilities(usePcSelection = false) {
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
    const imported = usePcSelection ? normalizedProcessingChoice(found.current) : null;
    if (usePcSelection && !imported) throw new Error("capabilitiesFailed");
    capabilities = found;
    if (imported) {
      processingChoice = imported;
      storage.write("mikai-web-processing", JSON.stringify(processingChoice));
    } else if (!processingChoice) {
      let saved;
      try { saved = JSON.parse(storage.read("mikai-web-processing") || "null"); } catch { /* Use the declared Web default. */ }
      processingChoice = normalizedProcessingChoice(saved) || defaultProcessingChoice(found);
    }
    return true;
  } catch (error) {
    if (version !== capabilitiesVersion) return;
    if (usePcSelection) throw error;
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
  routeController?.abort(); routeController = new AbortController();
  const signal = routeController.signal;
  if (!playerPanelIsOpen("desktop")) clearTimeout(remotePollTimer);
  el("main").removeAttribute("data-theater");
  el("player-focus")?.setAttribute("aria-pressed","false");
  const view = route.startsWith("#title/") ? "title" : route.startsWith("#library") ? "library" :
    route.startsWith("#explore/") || route.startsWith("#entity/") ? "explore" : route.startsWith("#browse") ? "browse" : "home";
  if (pendingPlaybackLink && !route.startsWith("#title/" + encodeURIComponent(pendingPlaybackLink.ref))) {
    pendingPlaybackLink = null;
  }
  updateNavigation(view);
  el("retry-title").hidden = true;
  details = null; placeProcessing(); placeSession();
  if (view === "library") { window.scrollTo(0,0); await renderLibrary(route,version,signal); return; }
  if (view === "explore") { window.scrollTo(0,0); await renderExplore(route,version,signal); return; }
  if (view !== "title") {
    const parsed = parseBrowse(route); query = parsed.query; page = parsed.page; browseFilters = parsed.filters;
    lastBrowse = view === "home" ? "#" : browseRoute(query,page,browseFilters); storage.write("mikai-web-browse",lastBrowse);
    el("query").value = query; document.title = "Mikai Web";
    renderCatalogueTools(); renderRecent(); refreshHistory();
    await search(version,signal,force);
    if (version === routeVersion) tvRemote?.restoreCatalogueFocus();
    return;
  }
  el("back-catalogue").href = lastBrowse;
  el("title-content").hidden = true; status("title-status","loading"); window.scrollTo(0,0);
  try {
    const [path, search] = route.slice(7).split("?", 2);
    let ref; try { ref = decodeURIComponent(path); } catch { throw new Error("invalidRequest"); }
    if (!validRef(ref)) throw new Error("invalidRequest");
    const params = new URLSearchParams(search);
    const found = await request("title",{ref},"GET",signal);
    if (version !== routeVersion) return;
    if (!Array.isArray(found.releases)) throw new Error("catalogueFailed");
    found.ref = ref;
    found.releases = normalizedPlayerReleases(found);
    if (params.has("release")) {
      found.opening = {release:params.get("release"), episode:params.get("episode") || "", provider:params.get("provider") || ""};
    }
    details = found; currentFavourite = found.favourite || null; status("title-status"); setTitle(); refreshHistory();
    el("title").focus({preventScroll:true});
  } catch (error) {
    if (version !== routeVersion || error.name === "AbortError") return;
    status("title-status",error.message || "invalidRequest",{error:true}); el("retry-title").hidden=false;
  }
}

function placeSession() {
  // Keep the live video in one DOM location. Reparenting an attached MediaSource
  // can abort playback even when the same video element is inserted immediately.
  const active = !!playing || preparing || stopping;
  session.hidden = !active;
  el("watch-dock").hidden = !active;
  updatePlayerLink();
  syncPlayerContext();
  placeProcessing();
  if (!active) { closePlayerPanel(false); leavePlayerImmersive(); setPlayerSize(false); el("main").removeAttribute("data-theater"); el("player-focus")?.setAttribute("aria-pressed","false"); }
}

function playbackLabel() {
  return playing?.ref ? rowTitle(playing) + " · " + t("episodeLabel") + " " + playing.episode : t("directVideo");
}

function episodesForProvider(episodes, provider, activeEpisode = "") {
  if (!provider) return episodes;
  const want = normalizeProviderKey(provider);
  return episodes.filter(item => item.number === activeEpisode ||
    Array.isArray(item.providers) && item.providers.some(p => normalizeProviderKey(p) === want));
}

function activePlaybackEpisodes() {
  const provider = playing?.source?.provider;
  const confirmedRelease = provider && playerSourceKey === activePlayerSourceKey()
    ? playerSourceData?.releases.find(row => row.id === playing.release) : null;
  return episodesForProvider(confirmedRelease?.episodes || playing?.episodes || [], provider, playing?.episode);
}

function updateTransport() {
  const episodes = activePlaybackEpisodes();
  const index = episodes.findIndex(item => item.number === playing?.episode);
  el("previous-episode").hidden = !mediaUrl || index <= 0;
  el("next-episode").hidden = !mediaUrl || index < 0 || index + 1 >= episodes.length;
  el("stop").hidden = !playing && !preparing && !stopping;
  el("stop").disabled = stopInFlight;
  el("stop").textContent = t(stopInFlight ? "stopping" : stopping ? "retryStop" : preparing ? "cancel" : "stop");
  el("stop").title = el("stop").textContent;
  el("stop").setAttribute("aria-label", el("stop").textContent);
  const allowed = processingAdmission().ok;
  el("play").disabled = preparing || stopping || !!ownedReceipt?.pending || !currentEpisodes().length || !allowed;
  el("link-form").querySelector("button").disabled = stopping || stopInFlight ||
    (!!ownedReceipt?.pending && preparing) || !(allowed || (el("direct-original").checked && originalProcessing()));
  selectEpisode(false);
  updatePlayerSettingsState();
  updatePlayerSourceAction();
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
        clock(streamOrigin() + video.seekable.start(index)) + "–" + clock(streamOrigin() + video.seekable.end(index)));
      lines.push(t("seekableRange") + " " + ranges.join(", "));
    }
    lines.push(t("bufferedAhead") + " " + clock(bufferedAhead()));
  }
  if (producerState?.sourceFetchComplete === false) lines.push(t("sourceArriving"));
  if (Number.isFinite(producerState?.processingSpeed) && !producerState.processingComplete)
    lines.push(t("processingSpeed") + " " + producerState.processingSpeed.toFixed(2) + "×");
  if (Number.isFinite(producerState?.processingFps) && !producerState.processingComplete)
    lines.push(t("processingFps") + " " + producerState.processingFps.toFixed(1));
  if (Number.isFinite(producerState?.bitrateKbps) && producerState.bitrateKbps > 0)
    lines.push(t("streamBitrate") + " " + (producerState.bitrateKbps / 1000).toFixed(2) + " Mbps");
  el("producer-metrics").textContent = lines.join(" · ");
  updatePlayerChrome();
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
  if (effective?.videoEncoder) facts.push(t("encoderActual") + ": " + encoderLabel(effective.videoEncoder));
  else if (playing.videoEncoder) facts.push(t("encoderPending") + ": " + encoderLabel(playing.videoEncoder));
  if (effective?.hardwareFrames === true) facts.push(t("hardwareFrames"));
  if (effective?.streamEncoding?.preset) {
    const presets = {speed: "encodingSpeed", balanced: "encodingBalanced", quality: "encodingQuality"};
    if (presets[effective.streamEncoding.preset]) facts.push(t(presets[effective.streamEncoding.preset]));
  }
  if (effective?.maxBitrateKbps > 0) facts.push("≤ " + (effective.maxBitrateKbps / 1000) + " Mbps");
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
  const stage = el("player-stage-status");
  panel.hidden = !playing || stopping || (!preparing && !producerState);
  if (panel.hidden) { if(stage)stage.hidden=true; updatePlayerChrome(); return; }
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
  if(stage){
    stage.hidden=!preparing||!!mediaUrl||seekTarget!==null||failed;
    el("player-stage-title").textContent=el("preparation-title").textContent;
    el("player-stage-note").textContent=el("preparation-note").textContent;
  }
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
  if (Number.isFinite(reported.sourceDurationSeconds) && reported.sourceDurationSeconds > 0)
    rememberedDuration = reported.sourceDurationSeconds;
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
  directRetrySeek = null;
  pendingHistoryRewind = null;
  timelineScrubbing = false;
  el("timeline-message").hidden = true;
  el("timeline-message").textContent = "";
  // Retire callbacks before pause/load can dispatch events for the previous source.
  mediaUrl = "";
  ++mediaAttachment;
  tvNativeHls = false;
  completionHandled = completionAdvancePending = false;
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
  const dock = el("watch-dock") || screen;
  const hadPlayerFocus = stopFocusOwned || !!(dock && dock.contains(document.activeElement));
  stopFocusOwned = false;
  if (id) forgetReceipt(id);
  playing = null;
  stopping = false;
  stopInFlight = false;
  directUrl = "";
  status("player-status");
  renderActiveProcessing();
  placeSession();
  updateTransport();
  tvRemote?.restoreAfterPlaybackStop(hadPlayerFocus);
  return true;
}

function stopPlayback() {
  if (stopInFlight) return stopPromise;
  const dock = el("watch-dock") || screen;
  stopFocusOwned = !!(dock && dock.contains(document.activeElement));
  clearPlaybackRecovery();
  saveProgress();
  clearExternalSubtitles();
  playbackProvider = "";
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
  seekTarget = queuedSeek = queuedSeekPlayIntent = null;
  failedResume = null;
  rememberedDuration = 0;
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
  const intent = details.opening;
  const episodes = currentEpisodes();
  const ep = episodes.find(item => item.number === episode.value);
  const available = (ep?.providers || currentRelease()?.providers || []);
  const wantProvider = normalizeProviderKey(intent?.provider);
  const matchedProvider = intent?.release === release.value && wantProvider
    ? (available.find(p => normalizeProviderKey(p) === wantProvider) || "")
    : "";
  const provider = matchedProvider ? normalizeProviderKey(matchedProvider) : "";
  const useIntentTime = intent?.release === release.value &&
    (!intent.episode || intent.episode === episode.value) &&
    Number.isFinite(intent?.timeSec) && intent.timeSec >= 0;
  const startSeconds = useIntentTime ? intent.timeSec : 0;
  if (useIntentTime) intent.timeSec = null;
  return {
    ref: details.ref, title: details.title || details.ref, titles: details.titles || details.names, release: release.value, episode: episode.value,
    height: el("height").value, model: processing.selectionId, videoEncoder: videoEncoderChoice(), streamEncoding: streamEncodingChoice(),
    ...(useIntentTime ? {startSeconds, explicitSeek: true, resumePositioned: true} : {}),
    source: {kind: "catalogue", ref: details.ref, release: release.value, episode: episode.value,
      height: Number(el("height").value), ...(provider ? {provider} : {})},
    processing, processingLabel: processingLabel(processing),
    episodes: episodesForProvider(episodes, matchedProvider || provider, episode.value)
  };
}

function startEpisode(selection = selectedPlayback()) {
  if ((!selection?.source && !selection?.ref) || stopping || stopInFlight) return;
  if (ownedReceipt?.pending) { recoverPlayback(ownedReceipt); return; }
  if (!selection.explicitSeek) {
    setPlayerSize(false);
    saveProgress();
  }
  const previous = ownedReceipt?.id || playbackId;
  let receipt;
  try {
    const requestId = newRequestId();
    const source = selection.source || {kind: "catalogue", ref: selection.ref,
      release: selection.release, episode: selection.episode, height: Number(selection.height) || 1080};
    if (!validPlaybackSource(source)) throw new Error("invalidRequest");
    const processing = selection.processing || processingSnapshot();
    const videoEncoder = ["auto", "cpu", "nvenc"].includes(selection.videoEncoder) ? selection.videoEncoder : videoEncoderChoice();
    const streamEncoding = selection.streamEncoding || streamEncodingChoice();
    const startSeconds = Math.max(0, Math.min(86400, Number(selection.startSeconds) || 0));
    const snapshot = JSON.parse(JSON.stringify({...selection, source, processing, videoEncoder, streamEncoding,
      startSeconds, clearHistoryAtStart:selection.clearHistoryAtStart === true, episodes: selection.episodes || []}));
    receipt = {id: requestId, requestId, previous, pending: true, submitted: false,
      stopping: false, paused: snapshot.playAfterSeek === false, selection: snapshot,
      payload: {schema: "mikai.companion.play/2", requestId, previous, source: snapshot.source,
        processing: snapshot.processing, videoEncoder: snapshot.videoEncoder, streamEncoding: snapshot.streamEncoding,
        startSeconds: snapshot.startSeconds}};
    // Persist the complete immutable request before sending it. Replay must not
    // pick up a newly edited PC profile or a different selection being browsed.
    rememberReceipt(receipt, true);
  } catch (error) {
    status(playing ? "player-status" : selection?.direct ? "external-status" : "availability",
      error.message, {error: true});
    return;
  }
  const previousProvider = playbackProvider || playing?.source?.provider || "";
  const requestedProvider = receipt.selection.source.provider || "";
  const sameEpisodeSource = playing && playing.ref === selection.ref && playing.release === selection.release &&
    playing.episode === selection.episode && playing.source?.url === receipt.selection.source.url;
  if (!sameEpisodeSource || (requestedProvider && previousProvider !== requestedProvider)) clearExternalSubtitles();
  playbackProvider = requestedProvider || (sameEpisodeSource ? previousProvider : "");
  failedResume = null;
  detachVideo();
  mediaFinished = false;
  directUrl = "";
  producerState = null;
  effectiveProcessing = null;
  rememberedDuration = Number(selection.durationHint) || 0;
  tvRemote?.preparePlayback();
  if (selection.ref) {
    storage.write("mikai-release:" + selection.ref, selection.release);
    storage.write("mikai-episode:" + selection.ref + ":" + selection.release, selection.episode);
  }
  recoverPlayback(receipt);
}

function clearPlaybackRecovery() {
  playbackRecovery = null;
  if (el("playback-recovery")) el("playback-recovery").hidden = true;
  if (el("playback-recovery-title")) el("playback-recovery-title").textContent = "";
  updateLivePlayerStatus();
}

async function offerPlaybackRecovery(receipt, version) {
  if (!receipt?.pending || receipt.stopping || stopping) return;
  setPlayerSize(false);
  closePlayerPanel(false);
  const focusOrigin = document.activeElement;
  try {
    const state = await request("active-playback", {}, "GET", pollController?.signal);
    if (version !== playbackVersion || ownedReceipt?.id !== receipt.id ||
        !ownedReceipt.pending || ownedReceipt.stopping || stopping) return;
    if (state.schema !== "mikai.companion.active-playback/1" || typeof state.active !== "boolean") return;
    if (!state.active) {
      status("player-status", "playbackAvailable");
      el("retry-playback").hidden = false;
      return;
    }
    if (typeof state.recoveryToken !== "string" || !/^[a-f0-9]{32}$/.test(state.recoveryToken)) return;
    playbackRecovery = {receiptId: receipt.id, version, token: state.recoveryToken};
    el("playback-recovery-title").textContent = typeof state.title === "string" ? state.title.slice(0, 300) : "";
    const focus = document.activeElement;
    const reveal = focus === focusOrigin || focus === el("retry-playback") || focus === document.body;
    el("playback-recovery").hidden = false;
    el("retry-playback").hidden = true;
    updateLivePlayerStatus();
    if (reveal) {
      // Announce the choice, never focus or trigger the destructive action.
      // A user who moved elsewhere while discovery was pending keeps their focus.
      const heading = el("playback-recovery-heading");
      heading.tabIndex = -1;
      heading.focus({preventScroll: true});
      heading.scrollIntoView({block: "nearest", inline: "nearest"});
    }
    showPlayerChrome();
  } catch { /* Keep ordinary retry available if discovery is interrupted. */ }
}

function continuePlaybackHere() {
  const receipt = ownedReceipt, recovery = playbackRecovery;
  if (!receipt?.pending || receipt.stopping || stopping || !recovery ||
      recovery.receiptId !== receipt.id || recovery.version !== playbackVersion) return;
  receipt.recoveryToken = recovery.token;
  try { rememberReceipt(receipt, true); }
  catch (error) {
    delete receipt.recoveryToken;
    playbackFailure(error.message);
    return;
  }
  recoverPlayback(receipt);
}

function directVodSeekable(position) {
  if (!currentMedia() || !Number.isFinite(video.duration) || video.duration <= 0) return false;
  if (hls && hls.levels?.[hls.currentLevel >= 0 ? hls.currentLevel : hls.loadLevel]?.details?.live !== false) return false;
  for (let i = 0; i < video.seekable.length; ++i) {
    // Native HLS may expose a finite duration for a sliding live window.
    if (i === 0 && video.seekable.start(i) > 0 &&
        new URL(directUrl).pathname.toLowerCase().endsWith(".m3u8") && !hls) return false;
    if (position >= video.seekable.start(i) && position <= video.seekable.end(i)) return true;
  }
  return false;
}

function rememberFailedPlayhead() {
  if (!playing || !mediaUrl || ownedReceipt?.pending) return;
  const identity = directUrl || ownedReceipt?.id;
  if (!identity) return;
  const ready = video.readyState > 0;
  const position = absolutePosition();
  const canResume = ready && Number.isFinite(position) && position >= 0 &&
    (!directUrl || directVodSeekable(position));
  if (!canResume && failedPlaybackCheckpoint()?.position != null) return;
  if (canResume || directUrl)
    failedResume = {identity, version:playbackVersion, attachment:mediaAttachment,
      position:directRetrySeek?.position ?? (canResume ? position : null),
      play:ready ? !video.paused : desiredPlaying};
}

function failedPlaybackCheckpoint() {
  const identity = directUrl || ownedReceipt?.id;
  if (failedResume?.ended && failedResume.version === playbackVersion &&
      (!directUrl || failedResume.attachment === mediaAttachment)) return failedResume;
  return identity && failedResume?.identity === identity &&
    failedResume.version === playbackVersion &&
    (!directUrl || failedResume.attachment === mediaAttachment) ? failedResume : null;
}

function currentPlaybackCheckpoint() {
  return failedPlaybackCheckpoint() ||
    {position:absolutePosition(), play:mediaUrl ? !video.paused : desiredPlaying};
}

function restoreDirectRetrySeek() {
  if (!directRetrySeek || directRetrySeek.version !== playbackVersion || directRetrySeek.url !== directUrl ||
      !directVodSeekable(directRetrySeek.position)) return;
  const {position} = directRetrySeek;
  directRetrySeek = null;
  video.currentTime = position;
}

function playbackFailure(message, raw = false, detail = "") {
  rememberFailedPlayhead();
  clearPlaybackRecovery();
  seekTarget = queuedSeek = queuedSeekPlayIntent = null;
  setPreparing(false);
  status("player-status", message || "videoFailed", {raw, error: true});
  if (detail && detail !== en[message]) {
    el("player-error-detail").textContent = detail;
    el("player-error-details").hidden = false;
  }
  el("retry-playback").hidden = !playing || stopping || message === "selectionChanged";
  updateTransport();
  if (["playbackBusy", "recoveryChanged"].includes(message))
    offerPlaybackRecovery(ownedReceipt, playbackVersion);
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
    const provider = state.sourceProvider;
    if (typeof provider === "string" && provider && provider !== playbackProvider) {
      if (playbackProvider) {
        clearExternalSubtitles();
        renderTrackControls();
      }
      playbackProvider = provider;
    }
    updateProducer(state);
    if (state.error) {
      rememberFailedPlayhead();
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

function attachVideo(url, version, allowTvNative = true) {
  const parsed = new URL(url, location.href);
  if (!["http:", "https:"].includes(parsed.protocol) || parsed.username || parsed.password) throw new Error("invalidLink");
  mediaUrl = parsed.href;
  ++mediaAttachment;
  const isHls = parsed.pathname.toLowerCase().endsWith(".m3u8");
  const nativeHls = video.canPlayType("application/vnd.apple.mpegurl") ||
    (tvMode && video.canPlayType("application/x-mpegURL"));
  tvNativeHls = isHls && tvMode && allowTvNative && !!nativeHls;
  // Keep native playback for AirPlay and prefer the TV's own HLS decoder.
  // Desktop Chromium uses MSE for growing EVENT streams.
  const nativeAirPlay = nativeHls && typeof video.webkitShowPlaybackTargetPicker === "function";
  if (isHls && !tvNativeHls && (!nativeAirPlay || tvMode && !allowTvNative) && window.Hls?.isSupported()) {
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
  updatePlayerChrome();
  updateTransport();
  if (desiredPlaying) tryPlay();
  else status("player-status");
  if (!playing?.explicitSeek) {
    screen.scrollIntoView({block: "nearest", behavior: "auto"});
    tvRemote?.showPlayback();
  }
}

function retryTvHls() {
  if (!tvNativeHls || video.src !== mediaUrl || !window.Hls?.isSupported()) return false;
  attachVideo(mediaUrl, playbackVersion, false);
  return true;
}

function adjacentEpisode(direction) {
  const episodes = activePlaybackEpisodes();
  const index = episodes.findIndex(item => item.number === playing?.episode);
  const next = episodes[index + direction];
  if (index < 0 || !next || preparing) return;
  const selection = {...playing, episode: next.number, startSeconds: 0, durationHint: 0,
    explicitSeek: false, resumePositioned: false, playAfterSeek: true,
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
  completionAdvancePending = false;
  const version = playbackVersion, attachment = mediaAttachment;
  video.play().catch(error => {
    if (version !== playbackVersion || attachment !== mediaAttachment || !mediaUrl || error.name === "AbortError") return;
    if (error.name === "NotSupportedError" && retryTvHls()) return;
    if (error.name === "NotAllowedError") {
      if (el("player-status").dataset.error !== "true") status("player-status", "pressPlay");
    } else playbackFailure("videoFailed");
  });
}

function setPlaybackIntent(play) {
  desiredPlaying = play;
  if (!mediaUrl) {
    if (queuedSeek !== null) queuedSeekPlayIntent = play;
    if (ownedReceipt && ownedReceipt.paused !== !play) {
      ownedReceipt.paused = !play;
      rememberReceipt(ownedReceipt);
    }
    updatePlayerChrome();
  } else if (play && (video.paused || video.ended)) tryPlay();
  else if (!play && !video.paused) video.pause();
}

async function finishEpisode() {
  if (!currentMedia() || !video.ended || !mediaFinished || completionHandled) return;
  completionHandled = true;
  if (playing?.ref) {
    // Replay can cancel advance without cancelling the accepted history update.
    completionAdvancePending = true;
    const version = playbackVersion, attachment = mediaAttachment;
    const synced = await reportProgress(absolutePosition(), {finished:true});
    if (version !== playbackVersion || attachment !== mediaAttachment) return;
    const stayedAtEnd = completionAdvancePending && video.ended && !video.seeking;
    completionAdvancePending = false;
    if (!synced) {
      status("player-status", "completionSyncFailed", {error:true});
      return;
    }
    if (!stayedAtEnd) return;
  }
  if (el("autoplay-next").checked && !el("next-episode").hidden) adjacentEpisode(1);
  else status("player-status", "finished");
}

function progressKey(selection = playing) {
  return selection?.ref ? "mikai-progress:" +
    [selection.ref, selection.release, selection.episode].map(encodeURIComponent).join("/") : "";
}

function localRecentItems() {
  try {
    const items = JSON.parse(storage.read("mikai-web-recent") || "[]");
    return Array.isArray(items) ? items.filter(item => validRef(item?.ref) && typeof item.title === "string" &&
      typeof item.release === "string" && typeof item.episode === "string" && Number.isFinite(item.offset) && item.offset >= 20).slice(0, 6) : [];
  } catch { return []; }
}

function recentItems() {
  if (!sharedHistoryReady) return localRecentItems();
  const baseEntries = sharedContinueEntries.length ? sharedContinueEntries : sharedEntries;
  const recentRefs = new Set(sharedRecent.map(item => item.ref));
  const entries = [...sharedRecent, ...baseEntries.filter(item => !recentRefs.has(item.ref))];
  return entries.flatMap(item => {
    const h = histories.get(item.ref) || item.history || {};
    const episode = h.current;
    const offset = Number(h.offsets?.[episode]);
    if (!episode || !Number.isFinite(offset) || offset < 30 || h.watched?.includes(episode)) return [];
    return [{...item, episode, offset, duration: Number(h.durations?.[episode]) || 0,
      release: storage.read("mikai-release:" + item.ref) || ""}];
  }).slice(0, currentView === "library" ? 100 : 8);
}

function remember(offset) {
  if (!playing?.ref) return;
  const items = localRecentItems().filter(item => item.ref !== playing.ref);
  if (offset >= 20) items.unshift({ref: playing.ref, title: playing.title || playing.ref,
    release: playing.release, episode: playing.episode, offset});
  storage.write("mikai-web-recent", JSON.stringify(items.slice(0, 6)));
}

function requestedHistoryPage() {
  return currentView === "library" && (libraryTab === "history" || libraryTab === "continue")
    ? Math.max(1, Math.min(100000, Number(new URLSearchParams(location.hash.split("?")[1]).get("page")) || 1))
    : 1;
}

function applyHistorySnapshot(data, ref, requestedPage, updated = null, view = "") {
  if (!Array.isArray(data.recent) || !Array.isArray(data.entries)) return false;
  const page = Number(data.page) || requestedPage;
  const pages = Math.max(1, Number(data.pages) || 1);
  const resolvedView = data.view || view;
  sharedRecent = data.recent.filter(row => validRef(row?.ref) && typeof row.title === "string").slice(0, 12);
  const entries = data.entries.filter(row => validRef(row?.ref));
  if (resolvedView === "continue") {
    continuePages.delete(page);
    continuePages.set(page, {entries, pages});
    if (continuePages.size > 8) continuePages.delete(continuePages.keys().next().value);
    lastContinuePage = page;
    if (page === 1) sharedContinueEntries = entries;
  } else {
    historyPages.delete(page);
    historyPages.set(page, {entries, pages});
    if (historyPages.size > 8) historyPages.delete(historyPages.keys().next().value);
    lastHistoryPage = page;
    if (page === 1) sharedEntries = entries;
  }
  for (const rows of [entries, sharedRecent])
    for (const row of rows)
      if (row.history && !updated?.has(row.ref)) histories.set(row.ref, row.history);
  if (ref && data.history && !updated?.has(ref)) histories.set(ref, data.history);
  sharedHistoryReady = true;
  return true;
}

async function refreshHistory() {
  const refresh = historyRefresh = {updated:null};
  const ref = details?.ref || "";
  const requested = requestedHistoryPage();
  const view = (currentView === "home" || (currentView === "library" && libraryTab === "continue"))
    ? "continue" : "";
  const route = routeVersion;
  try {
    const data = await request("history", {...(ref ? {ref} : {}), ...(view ? {view} : {}), page:requested, limit:100});
    if (refresh !== historyRefresh || route !== routeVersion ||
        !applyHistorySnapshot(data, ref, requested, refresh.updated, view)) return false;
    if (currentView === "library" && ["continue","history","recent"].includes(libraryTab)) {
      const section = el("library-section");
      const clampedPage = libraryTab === "history" ? lastHistoryPage
        : libraryTab === "continue" ? lastContinuePage : requested;
      if (section && (libraryTab === "history" || libraryTab === "continue") && clampedPage !== requested &&
          !section.querySelector('[data-confirm="true"]')) {
        location.replace(libraryRoute(libraryTab, {page:clampedPage}));
        renderHistoryLibrary(section, libraryTab);
      } else if (section && clampedPage === requested &&
          !section.querySelector('[data-confirm="true"]') && !section.contains(document.activeElement)) {
        renderHistoryLibrary(section, libraryTab);
      }
    }
    if (details?.ref === ref && ref) { selectEpisode(false); paintTitleHistoryActions(); }
    renderRecent();
    refreshFavourite();
    return true;
  } catch { return false; }
  finally { if (historyRefresh === refresh) historyRefresh = null; }
}

function sendProgressTask(id, ref, position, {finished=false, reset=false, target, receipt}) {
  const payload = {id, position: reset ? 0 : position.toFixed(3),
    finished: finished ? "1" : "0", reset: reset ? "1" : "0"};
  const version = playbackVersion, attachment = mediaAttachment;
  const signal = finished ? pollController?.signal : undefined;
  const current = finished
    ? () => version === playbackVersion && attachment === mediaAttachment && ownedReceipt === receipt
    : null;
  return async () => {
    let response;
    for (let attempt = 0; ; ++attempt) {
      if (current && !current()) return false;
      try {
        response = await request("progress", payload, "POST", signal);
        break;
      } catch (error) {
        if (!finished) {
          lastProgressReport = "";
          progressPending = false;
          return false;
        }
        if (attempt > 0 || !current() ||
            !(["offline", "timeout"].includes(error.message) || error.status >= 500 || [408, 429].includes(error.status)))
          return false;
        await new Promise(resolve => setTimeout(resolve, 250));
      }
    }
    if (finished) {
      if (!current() || response.episode !== target.episode || !response.history) return false;
      storage.write(progressKey(target), 0);
      remember(0);
    } else progressPending = false;
    if (response.history) {
      // A snapshot already in flight can still supply other titles on its page,
      // but cannot regress a title whose progress or completion was acknowledged.
      if (historyRefresh) (historyRefresh.updated ??= new Set()).add(ref);
      histories.set(ref, response.history);
      if (details?.ref === ref) {
        selectEpisode(false);
        paintTitleHistoryActions();
      }
      renderRecent();
    }
    return true;
  };
}

function reportProgress(position, {finished=false, reset=false} = {}) {
  const target = playing, receipt = ownedReceipt;
  const id = receipt?.id, ref = target?.ref;
  if (!id || !ref || receipt.pending || !mediaUrl || !Number.isFinite(position) ||
      position < 0 || (!finished && !reset && position < 30)) return;
  if (!finished) {
    const signature = id + ":" + Math.floor(position) + ":" + reset;
    if (!reset && signature === lastProgressReport) return;
    if (!reset && progressPending) {
      queuedProgress = {id, ref, position, reset: false, target, receipt};
      if (!queuedProgressScheduled) {
        queuedProgressScheduled = true;
        queueCommand(async () => {
          queuedProgressScheduled = false;
          const next = queuedProgress;
          queuedProgress = null;
          if (!next) return false;
          const sig = next.id + ":" + Math.floor(next.position) + ":" + next.reset;
          if (sig === lastProgressReport) return false;
          lastProgressReport = sig;
          progressPending = true;
          return sendProgressTask(next.id, next.ref, next.position, next)();
        });
      }
      return;
    }
    if (reset) queuedProgress = null;
    lastProgressReport = signature;
    progressPending = true;
  } else {
    queuedProgress = null;
  }
  // Writes precede queued replacements/stops. Only completion retries; never
  // send its payload against (or act on its response in) a newer generation.
  return queueCommand(sendProgressTask(id, ref, position, {finished, reset, target, receipt}));
}

function renderRecent() {
  const focused = document.activeElement;
  const rail = focused?.closest?.("#recent-items,#recent-opened-items");
  const focusState = rail ? {id:rail.id,href:focused.closest("a")?.getAttribute("href"),index:Array.from(rail.children).indexOf(focused.closest("a"))} : null;
  const items = recentItems();
  el("recent").hidden = !items.length || currentView !== "home";
  el("recent-items").replaceChildren(...items.map(item => {
    const card = make("a", "", "recent-card");
    card.href = "#title/" + encodeURIComponent(item.ref);
    let mark;
    if (item.poster) {
      mark = make("img", "", "recent-poster");
      mark.src = item.poster; mark.alt = ""; mark.loading = "lazy"; mark.referrerPolicy = "no-referrer";
    } else { mark = make("span", "▶", "recent-mark"); mark.setAttribute("aria-hidden", "true"); }
    const copy = make("div", "", "recent-copy");
    copy.append(make("p", item.title || item.ref, "recent-title"), make("p",
      t("episodeLabel") + " " + item.episode + " · " + t("continueAt") + " " + clock(item.offset), "recent-meta"));
    if (item.duration > 0) {
      const track = make("div", "", "recent-progress"), bar = make("i");
      bar.style.width = Math.min(100, 100 * item.offset / item.duration) + "%";
      track.append(bar); copy.append(track);
    }
    card.append(mark, copy);
    card.addEventListener("click", () => {
      if (item.release) {
        storage.write("mikai-release:" + item.ref, item.release);
        storage.write("mikai-episode:" + item.ref + ":" + item.release, item.episode);
      }
    });
    return card;
  }));
  el("recent-opened").hidden = !sharedRecent.length || currentView !== "home";
  el("recent-opened-items").replaceChildren(...sharedRecent.map(item => {
    const card = make("a", "", "card");
    card.href = "#title/" + encodeURIComponent(item.ref);
    const frame = make("div", "", "card-image");
    if (item.poster) {
      const img = make("img"); img.src = item.poster; img.alt = "";
      img.loading = "lazy"; img.referrerPolicy = "no-referrer";
      img.addEventListener("error", () => img.remove(), {once:true});
      frame.append(img);
    }
    card.append(frame, make("p", item.title || item.ref, "card-title"));
    return card;
  }));
  if (focusState) {
    const rail = el(focusState.id);
    const next = Array.from(rail.children).find(node => node.getAttribute("href") === focusState.href) || rail.children[Math.min(Math.max(0,focusState.index),rail.children.length-1)];
    if (next) next.focus({preventScroll:true});
  }
}

function showResume() {
  el("resume-note").textContent = t("resumeNote");
  el("resume").textContent = t("resume") + " " + clock(pendingResume);
  el("resume-actions").hidden = false;
}

function offerResume() {
  if (resumeOffered || !mediaUrl || !progressKey() || playing?.explicitSeek || playing?.resumePositioned) return;
  resumeOffered = true;
  const history = histories.get(playing.ref);
  const offset = history ? Number(history.offsets?.[playing.episode]) || 0 : Number(storage.read(progressKey()));
  // A growing HLS duration is only the current prepared prefix, not the episode length.
  const {total, known} = timelineExtent();
  if (offset < 20 || !Number.isFinite(offset) || (known && offset >= total - 3)) return;
  pendingResume = offset;
  showResume();
}

function saveProgress() {
  const key = progressKey();
  const position = absolutePosition();
  if (!key || !mediaUrl || completionHandled || !Number.isFinite(position) || position < 20) return;
  if (pendingResume) {
    if (position <= pendingResume) return;
    // Viewer watched past the old saved checkpoint without clicking Resume/Start over.
    pendingResume = 0;
    el("resume-actions").hidden = true;
  }
  // The browser media clock restarts at zero for every new HLS generation.
  storage.write(key, position);
  remember(position);
  if (ownedReceipt && ownedReceipt.id === playbackId && !ownedReceipt.stopping) {
    ownedReceipt.resumePosition = position;
    rememberReceipt(ownedReceipt);
  }
  reportProgress(position);
}

// Source duration and produced/seekable/browser-buffered ranges are different
// quantities. A growing HLS EVENT media.duration is not the episode duration.
function timelineExtent() {
  const origin = streamOrigin();
  const source = producerState?.sourceDurationSeconds ?? rememberedDuration;
  const known = Number.isFinite(source) && source > 0;
  const observed = mediaUrl && Number.isFinite(video.duration) && video.duration > 0 ? origin + video.duration : 0;
  const end = mediaUrl && video.seekable.length ? origin + video.seekable.end(video.seekable.length - 1) : origin;
  const produced = Math.max(origin, Number(producerState?.producedUntilSeconds) || 0);
  const total = known ? source : Math.max(observed, end, produced);
  const complete = !ownedReceipt || mediaFinished || producerState?.processingComplete;
  return {total, known: known || (!!complete && observed > 0), produced, origin};
}
function paintTimelineRanges(element, ranges, total, origin = 0) {
  const children = [];
  for (let i = 0; i < ranges.length; ++i) {
    const start = Math.max(0, Math.min(total, origin + ranges.start(i)));
    const end = Math.max(start, Math.min(total, origin + ranges.end(i)));
    if (end <= start) continue;
    const bar = document.createElement("i");
    bar.style.left = 100 * start / total + "%";
    bar.style.width = 100 * (end - start) / total + "%";
    children.push(bar);
  }
  element.replaceChildren(...children);
}
function updatePlayerChrome() {
  const slider = el("timeline");
  const {total, known, produced, origin} = timelineExtent();
  const position = queuedSeek ?? absolutePosition();
  const hasMedia = !!mediaUrl;
  const validTotal = !!playing && Number.isFinite(total) && total > 0;
  const max = validTotal ? total : 1;
  slider.max = String(max);
  slider.disabled = !validTotal || stopping || !(hasMedia && video.seekable.length || ownedReceipt && known);
  const previewing = timelineScrubbing || slider.hasAttribute("data-tv-editing");
  if (!previewing) slider.value = String(Math.min(position, max));
  const preview = previewing ? Number(slider.value) : position;
  el("timeline-current").textContent = clock(preview);
  el("timeline-total").textContent = validTotal && known ? clock(total) : "—";
  el("timeline-total").title = known ? "" : t("timelineUnknown");
  slider.setAttribute("aria-label", t("timelineLabel"));
  slider.setAttribute("aria-valuetext", clock(preview) + " / " + (known ? clock(total) : t("timelineUnknown")));
  el("timeline-produced").style.left = (validTotal ? origin / total * 100 : 0) + "%";
  el("timeline-produced").style.width = (validTotal ? Math.min(100, Math.max(0, produced - origin) / total * 100) : 0) + "%";
  el("timeline-played").style.left = (validTotal ? origin / total * 100 : 0) + "%";
  el("timeline-played").style.width = (validTotal ? Math.min(100, Math.max(0, position - origin) / total * 100) : 0) + "%";
  paintTimelineRanges(el("timeline-seekable"), video.seekable, max, origin);
  paintTimelineRanges(el("timeline-buffered"), video.buffered, max, origin);
  el("timeline-legend").hidden = !ownedReceipt || !producerState;
  const overlay = el("seek-overlay");
  overlay.hidden = seekTarget === null || (!!mediaUrl && video.readyState >= 2);
  el("seek-overlay-label").textContent = seekTarget === null ? "" : t("seekingAt") + " " + clock(queuedSeek ?? seekTarget);
  el("seek-hint").hidden = !previewing;
  el("seek-hint").textContent = clock(preview);
  const label = (hasMedia ? video.paused || video.ended : !desiredPlaying) ? "transportPlay" : "transportPause";
  const playButton = el("toggle-play");
  playButton.setAttribute("aria-label", t(label));
  playButton.title = t(label);
  playButton.querySelector("use").setAttribute("href", label === "transportPlay" ? "#icon-play" : "#icon-pause");
  playButton.disabled = !hasMedia && seekTarget === null;
  for (const [id, key] of [["seek-back", "transportBack"], ["seek-forward", "transportForward"], ["pip", "pip"], ["fullscreen", "fullscreen"]]) {
    el(id).title = t(key);
    el(id).setAttribute("aria-label", t(key));
  }
  el("seek-back").disabled = el("seek-forward").disabled = slider.disabled;
  const muted = video.muted || video.volume === 0;
  el("mute").setAttribute("aria-label", t(muted ? "transportUnmute" : "transportMute"));
  el("mute").title = t(muted ? "transportUnmute" : "transportMute");
  el("mute").querySelector("use").setAttribute("href", muted ? "#icon-muted" : "#icon-volume");
  el("volume").setAttribute("aria-label", t("transportVolume"));
  if (!el("volume").hasAttribute("data-tv-editing")) el("volume").value = String(video.volume);
  updateFullscreenLabel();
  updateLivePlayerStatus();
}
function marksHistoryRewind(target, playIntent) {
  const key = progressKey();
  if (!key || !ownedReceipt) return false;
  const saved = Number(histories.get(playing?.ref)?.offsets?.[playing?.episode]) ||
    Number(storage.read(key)) || 0;
  return playIntent !== true && target < 30 && (absolutePosition() >= 30 || saved >= 30);
}

function settleHistoryRewind() {
  const receipt = ownedReceipt;
  if (!receipt || receipt.pending || !mediaUrl || video.readyState < 2 || video.seeking) return;
  const requested = pendingHistoryRewind?.id === receipt.id &&
    pendingHistoryRewind.attachment === mediaAttachment ? pendingHistoryRewind.position :
    receipt.selection?.clearHistoryAtStart ? receipt.selection.startSeconds : null;
  if (requested === null) return;
  const position = absolutePosition();
  if (!Number.isFinite(position) || Math.abs(position - requested) > 1) return;
  pendingHistoryRewind = null;
  if (receipt.selection?.clearHistoryAtStart) {
    receipt.selection.clearHistoryAtStart = false;
    rememberReceipt(receipt);
  }
  if (position >= 30) return;
  const key = progressKey();
  if (key) storage.remove(key);
  if (receipt.resumePosition) {
    receipt.resumePosition = 0;
    rememberReceipt(receipt);
  }
  reportProgress(position, {reset:true});
}

function restartAt(offset, playIntent = null) {
  if (!ownedReceipt || !playing || stopping || stopInFlight) return false;
  const extent = timelineExtent();
  if (!extent.known || !Number.isFinite(offset)) return false;
  const target = Math.max(0, Math.min(offset, extent.total - .25, 86400));
  if (ownedReceipt.pending) {
    // Coalesce rapid scrubs while the receipt is awaiting its server response.
    // Never let a new request lose the previous ownership token.
    queuedSeek = target;
    queuedSeekPlayIntent = playIntent;
    seekTarget = target;
    updatePlayerChrome();
    return true;
  }
  const playAfterSeek = playIntent ?? (desiredPlaying && (mediaUrl ? !video.paused : true));
  pendingResume = 0;
  el("resume-actions").hidden = true;
  queuedSeek = queuedSeekPlayIntent = null;
  startEpisode({...playing, startSeconds: target, durationHint: extent.total,
    explicitSeek: true, playAfterSeek, clearHistoryAtStart:marksHistoryRewind(target, playIntent)});
  return true;
}
function seekFromChrome(offset, playIntent = null) {
  const message = el("timeline-message");
  const accepted = seekTo(Math.max(0, offset), playIntent);
  message.hidden = accepted;
  message.textContent = accepted ? "" : t("timelineWait");
  timelineScrubbing = false;
  updatePlayerChrome();
  return accepted;
}
function seekTo(offset, playIntent = null) {
  if (!Number.isFinite(offset) || !playing || stopping) return false;
  const {total, known, origin} = timelineExtent();
  if (known) offset = Math.min(offset, Math.max(0, total - .25));
  const local = offset - origin;
  const ranges = video.seekable;
  if (mediaUrl && !ownedReceipt?.pending && queuedSeek === null) {
    for (let index = 0; index < ranges.length; ++index) {
      if (local >= ranges.start(index) - 0.05 && local <= ranges.end(index)) {
        const target = Math.max(ranges.start(index), local);
        directRetrySeek = null;
        pendingHistoryRewind = ownedReceipt && marksHistoryRewind(origin + target, playIntent)
          ? {id:ownedReceipt.id, attachment:mediaAttachment, position:origin + target} : null;
        completionAdvancePending = false;
        video.currentTime = target;
        if (!video.seeking) settleHistoryRewind();
        pendingResume = 0;
        el("resume-actions").hidden = true;
        return true;
      }
    }
  }
  return restartAt(offset, playIntent);
}

function resumePlayback() {
  if (!pendingResume) return;
  const target = pendingResume;
  desiredPlaying = true;
  if (ownedReceipt) { ownedReceipt.paused = false; rememberReceipt(ownedReceipt); }
  if (!seekFromChrome(target, true)) return;
  pendingResume = 0;
  el("resume-actions").hidden = true;
  status("player-status");
  desiredPlaying = true;
  if (mediaUrl) tryPlay();
}

function startOver() {
  pendingResume = 0;
  el("resume-actions").hidden = true;
  if (progressKey()) storage.write(progressKey(), 0);
  remember(0);
  reportProgress(0, {reset:true});
  seekFromChrome(0);
  status("player-status");
  desiredPlaying = true;
  if (mediaUrl) tryPlay();
}


async function openExternal(event) {
  event.preventDefault();
  const entered = el("external-url").value.trim();
  const parsed = parsePlaybackLink(entered);
  if (parsed?.ref) {
    if (parsed.playback) pendingPlaybackLink = parsed;
    if (tvMode) el("external").open = false;
    go("#title/" + encodeURIComponent(parsed.ref));
    return;
  }
  const source = {kind: "direct", url: entered};
  if (!validPlaybackSource(source)) { status("external-status", "invalidLink", {error: true}); return; }
  source.url = new URL(entered).href;
  if (el("direct-original").checked) {
    if (!originalProcessing()) { status("external-status", "processingOffRequired", {error: true}); return; }
    tvRemote?.preparePlayback();
    if (!await stopPlayback()) return;
    const version = ++playbackVersion;
    desiredPlaying = true;
    rememberedDuration = 0;
    playing = {direct: true, browserOriginal: true, source, episodes: [],
      processing: processingSnapshot(), videoEncoder: videoEncoderChoice(), streamEncoding: streamEncodingChoice()};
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
  startEpisode({direct: true, source, episodes: [], processing, videoEncoder: videoEncoderChoice(), streamEncoding: streamEncodingChoice(), processingLabel: processingLabel(processing)});
}

// Desktop-backed library and discovery. Remote data is rendered as text or
// through the deliberately small article allow-list; never as trusted HTML.
Object.assign(en, {
  navHome: "Home", navBrowse: "Browse", navLibrary: "Library", openLink: "Open video link",
  tvRemoteGuide: "Use the pointer or arrows. OK selects or adjusts. Back returns.",
  homeTitle: "Your watchlist, within reach.", homeSubtitle: "Continue on this screen. Your place stays with Mikai.",
  libraryTitle: "Your library", librarySubtitle: "Viewing history and saved titles from your PC.",
  exploreTitle: "Explore Mikai", exploreSubtitle: "The people, releases, and stories behind your next watch.",
  playerFocus: "Theater mode", playerOptions: "Player options", keyboardHelp: "Keyboard shortcuts",
  shortcutPlay: "Play or pause", shortcutSeek: "Seek 10 seconds", pictureSettings: "Picture processing",
  streamSettings: "Stream encoding", sourceSettings: "Source", closePanel: "Close",
  filters: "Filters", applyFilters: "Apply filters", clearFilters: "Reset filters", any: "Any",
  activeFilters: "Active filters", genres: "Genres", excludeGenres: "Exclude genres", tags: "Tags",
  excludeTags: "Exclude tags", matchAll: "Match all", matchAny: "Match any", matchMode: "Matching",
  format: "Format", titleStatus: "Status", season: "Season", studio: "Studio", studios: "Studios",
  yearFrom: "From year", yearTo: "To year", sort: "Sort by", sortOrder: "Order",
  reversedYearRange: "From year must be earlier than or equal to To year.",
  ascending: "Ascending", descending: "Descending", licensedFilter: "Licensed titles", yes: "Yes", no: "No",
  licenseHolders: "License holders", licensePlatforms: "License platforms", teamIds: "Team IDs",
  teamIdsHint: "Comma-separated IDs from team pages", filterSearch: "Find an option", noOptions: "No matching options",
  catalogueBrowse: "Catalogue", ongoing: "Airing now", updates: "New releases", schedule: "Schedule",
  teams: "Translation teams", collections: "Collections", people: "People", characters: "Characters", journal: "Journal",
  licenses: "Licenses", posters: "Ukrainian posters", randomTitle: "Surprise me", allTitles: "All titles",
  all: "All", overview: "Overview", credits: "Credits", voiceCast: "Voice cast", staff: "Staff", comments: "Discussion",
  relatedTitles: "Related titles", similarTitles: "You may also like", artwork: "Artwork", titleInformation: "About this title",
  viewOnMikai: "View on Mikai", openOnDesktop: "Open on PC", sentToDesktop: "Opened on your PC",
  desktopUnavailable: "This desktop action is unavailable in this session.", desktopActionFailed: "The PC could not complete that action.",
  currentEpisode: "Selected episode", markWatched: "Mark as watched", markUnwatched: "Mark as unwatched",
  resetProgress: "Reset progress", progressReset: "Progress reset", historyUpdated: "History updated on PC",
  historyUpdateFailed: "Your change was not saved. Try again.", removeHistory: "Remove from history",
  removeRecent: "Remove from recently opened", confirmRemove: "Remove this entry?", confirm: "Confirm", keep: "Keep",
  history: "Watch history", recentTitles: "Recently opened", videoLinks: "Video links", preferences: "Preferences",
  accountList: "My list", subscriptions: "Subscriptions", notifications: "Notifications", accountCollections: "My collections",
  savedCollections: "Saved collections", accountHistory: "Account history", emptyHistory: "Your next watch starts here.",
  emptyHistoryNote: "Play an episode on your PC or this screen. Your progress will appear here.",
  emptySection: "Nothing here yet", emptySectionNote: "Try another section or adjust your filters.",
  emptyLinks: "No recent video links", emptyLinksNote: "Links opened in the desktop app appear here.",
  syncNow: "Sync now", synced: "Up to date with PC", syncing: "Syncing with PC…", syncFailed: "Could not refresh. Showing the last saved view.",
  watchedEpisodes: "episodes watched", savedPosition: "Saved position", remove: "Remove", edit: "Edit", save: "Save", saved: "Saved",
  working: "Working…", actionFailed: "This action could not be completed. Your existing data has been kept.",
  accountUnavailable: "Your PC is not connected to a Mikai account.", accountUnavailableNote: "Connect your account in the desktop app to use your list, subscriptions, and collections here.",
  accountAccessFailed: "This account section is unavailable. Check the account permissions on your PC.",
  listEntry: "Manage my list", addToList: "Add to my list", listStatus: "List status", score: "Your score", episodesSeen: "Episodes watched",
  notes: "Notes", privacy: "Visibility", private: "Private", public: "Public", unscored: "No score", subscribe: "Subscribe",
  unsubscribe: "Unsubscribe", subscriptionSaved: "Subscription updated", markRead: "Mark as read", markAllRead: "Mark all as read",
  unreadOnly: "Unread only", newCollection: "New collection", collectionTitle: "Collection title", description: "Description",
  addToCollection: "Add to collection", create: "Create", noCollections: "Create a collection first.",
  appearance: "Appearance", theme: "Theme", themeDark: "Dark", themeLight: "Light", themeSystem: "System",
  playbackPreferences: "Playback", reduceMotion: "Reduce motion", captions: "Subtitles", audioTrack: "Audio track",
  captionsOff: "Off", externalCaptions: "Open subtitle file", subtitleNote: "WebVTT or SRT. The file stays in this browser.",
  subtitleInvalid: "This subtitle file is not a valid WebVTT or SRT file.", subtitleTooLarge: "Choose a subtitle file smaller than 5 MB.",
  audioDefault: "Default audio", trackUnavailable: "This stream has one audio track.", mediaInfo: "Stream information",
  keyboardFullscreen: "Fullscreen", keyboardMute: "Mute", keyboardPosition: "Jump to 0–90%", keyboardHelpOpen: "Show shortcuts",
  usePcSettings: "Use PC selection", pcSettingsApplied: "Current PC processing selection applied to the next stream.",
  desktopSettings: "Desktop settings", manageModels: "Manage models on PC", manageComponents: "Manage components on PC",
  aboutConnection: "Connected desktop", build: "Build", unavailable: "Unavailable", reconnect: "Reconnect",
  titleYear: "Year", episodeDuration: "Episode length", source: "Source", ageRating: "Age rating", country: "Country",
  nextAiring: "Next episode", scoreMikai: "Mikai score", scoreMal: "MyAnimeList score", scoreHikka: "Hikka score",
  released: "Released", team: "Team", episodesCount: "Episodes", replies: "Replies", loadMore: "Load more",
  favoriteTeam: "Prefer this release team", favoriteTeamSaved: "Preferred team saved on PC", shortDescription: "Description",
  transliterate: "Transliteration", transliterateNote: "Convert text using Mikai’s supported systems.", textToConvert: "Text to transliterate",
  system: "System", convertedText: "Result", returnToPlayer: "Return to player", position: "Position",
  browserVolume: "Use the device volume controls", streamProgress: "Stream progress", pageLabel: "Page",
  deleteCollection: "Delete collection", deleteListEntry: "Remove from my list", rewatch: "Record a rewatch",
  clearRewatch: "Clear rewatch", collectionUpdated: "Collection updated", accountConnected: "Account available through PC",
  loadFailed: "This section could not be loaded.", allEpisodesWatched: "All available episodes watched",
  noSpoilers: "Open the discussion to read comments.", metadataLoading: "Loading filter choices…",
  browseSubtitle: "Find a title by mood, season, format, or translation team.", historyPrivacy: "Watch progress is shared with your desktop app.",
  nativeToolsNote: "Model installation, chain editing, and native workstations open in the desktop app.",
  finishedProducing: "All segments ready", processingNow: "Processing", liveStream: "Live stream", dragToSeek: "Drag to seek anywhere"
});
Object.assign(uk, {
  tvRemoteGuide: "Користуйтеся вказівником або стрілками. OK вибирає або змінює. Назад повертає.",
  navHome: "Головна", navBrowse: "Каталог", navLibrary: "Бібліотека", openLink: "Відкрити відеопосилання",
  homeTitle: "Ваші історії — поруч.", homeSubtitle: "Продовжуйте на цьому екрані. Mikai пам’ятає, де ви зупинилися.",
  libraryTitle: "Ваша бібліотека", librarySubtitle: "Історія перегляду та збережені тайтли з вашого ПК.",
  exploreTitle: "Відкривайте Mikai", exploreSubtitle: "Люди, релізи та історії для наступного перегляду.",
  playerFocus: "Режим кінотеатру", playerOptions: "Параметри плеєра", keyboardHelp: "Гарячі клавіші",
  shortcutPlay: "Відтворити або призупинити", shortcutSeek: "Перемотати на 10 секунд", pictureSettings: "Обробка зображення",
  streamSettings: "Кодування потоку", sourceSettings: "Джерело", closePanel: "Закрити",
  filters: "Фільтри", applyFilters: "Застосувати", clearFilters: "Скинути фільтри", any: "Будь-які",
  activeFilters: "Активні фільтри", genres: "Жанри", excludeGenres: "Виключити жанри", tags: "Теги",
  excludeTags: "Виключити теги", matchAll: "Усі вибрані", matchAny: "Будь-який", matchMode: "Збіг",
  format: "Формат", titleStatus: "Статус", season: "Сезон", studio: "Студія", studios: "Студії",
  yearFrom: "Від року", yearTo: "До року", sort: "Сортувати за", sortOrder: "Порядок",
  reversedYearRange: "Початковий рік не може бути пізнішим за кінцевий.",
  ascending: "За зростанням", descending: "За спаданням", licensedFilter: "Ліцензовані тайтли", yes: "Так", no: "Ні",
  licenseHolders: "Правовласники", licensePlatforms: "Платформи", teamIds: "ID команд",
  teamIdsHint: "ID зі сторінок команд через кому", filterSearch: "Знайти варіант", noOptions: "Немає збігів",
  catalogueBrowse: "Каталог", ongoing: "Зараз виходять", updates: "Нові релізи", schedule: "Розклад",
  teams: "Команди перекладу", collections: "Добірки", people: "Люди", characters: "Персонажі", journal: "Журнал",
  licenses: "Ліцензії", posters: "Українські постери", randomTitle: "Випадковий тайтл", allTitles: "Усі тайтли",
  all: "Усі", overview: "Огляд", credits: "Учасники", voiceCast: "Озвучення", staff: "Автори", comments: "Обговорення",
  relatedTitles: "Пов’язані тайтли", similarTitles: "Може сподобатися", artwork: "Зображення", titleInformation: "Про тайтл",
  viewOnMikai: "На сайті Mikai", openOnDesktop: "Відкрити на ПК", sentToDesktop: "Відкрито на вашому ПК",
  desktopUnavailable: "Ця дія недоступна в поточному сеансі.", desktopActionFailed: "ПК не зміг виконати цю дію.",
  currentEpisode: "Вибрана серія", markWatched: "Позначити переглянутою", markUnwatched: "Позначити непереглянутою",
  resetProgress: "Скинути прогрес", progressReset: "Прогрес скинуто", historyUpdated: "Історію оновлено на ПК",
  historyUpdateFailed: "Зміну не збережено. Спробуйте знову.", removeHistory: "Вилучити з історії",
  removeRecent: "Вилучити з нещодавніх", confirmRemove: "Вилучити цей запис?", confirm: "Підтвердити", keep: "Залишити",
  history: "Історія перегляду", recentTitles: "Нещодавно відкриті", videoLinks: "Відеопосилання", preferences: "Налаштування",
  accountList: "Мій список", subscriptions: "Підписки", notifications: "Сповіщення", accountCollections: "Мої добірки",
  savedCollections: "Збережені добірки", accountHistory: "Історія облікового запису", emptyHistory: "Наступний перегляд починається тут.",
  emptyHistoryNote: "Увімкніть серію на ПК або на цьому екрані. Тут з’явиться ваш прогрес.",
  emptySection: "Тут поки порожньо", emptySectionNote: "Виберіть інший розділ або змініть фільтри.",
  emptyLinks: "Немає недавніх відеопосилань", emptyLinksNote: "Тут з’являються посилання, відкриті в застосунку на ПК.",
  syncNow: "Оновити", synced: "Синхронізовано з ПК", syncing: "Синхронізація з ПК…", syncFailed: "Не вдалося оновити. Показано останні збережені дані.",
  watchedEpisodes: "серій переглянуто", savedPosition: "Місце перегляду", remove: "Вилучити", edit: "Змінити", save: "Зберегти", saved: "Збережено",
  working: "Зачекайте…", actionFailed: "Не вдалося виконати дію. Ваші попередні дані збережено.",
  accountUnavailable: "На ПК не підключено обліковий запис Mikai.", accountUnavailableNote: "Підключіть обліковий запис у застосунку на ПК, щоб користуватися списками, підписками й добірками тут.",
  accountAccessFailed: "Цей розділ облікового запису недоступний. Перевірте дозволи на ПК.",
  listEntry: "Мій список", addToList: "До мого списку", listStatus: "Статус у списку", score: "Ваша оцінка", episodesSeen: "Переглянуто серій",
  notes: "Нотатки", privacy: "Видимість", private: "Приватна", public: "Публічна", unscored: "Без оцінки", subscribe: "Підписатися",
  unsubscribe: "Відписатися", subscriptionSaved: "Підписку оновлено", markRead: "Позначити прочитаним", markAllRead: "Прочитати всі",
  unreadOnly: "Лише непрочитані", newCollection: "Нова добірка", collectionTitle: "Назва добірки", description: "Опис",
  addToCollection: "Додати в добірку", create: "Створити", noCollections: "Спершу створіть добірку.",
  appearance: "Вигляд", theme: "Тема", themeDark: "Темна", themeLight: "Світла", themeSystem: "Системна",
  playbackPreferences: "Відтворення", reduceMotion: "Зменшити анімацію", captions: "Субтитри", audioTrack: "Аудіодоріжка",
  captionsOff: "Вимкнено", externalCaptions: "Відкрити файл субтитрів", subtitleNote: "WebVTT або SRT. Файл залишається в цьому браузері.",
  subtitleInvalid: "Цей файл не містить коректних субтитрів WebVTT або SRT.", subtitleTooLarge: "Виберіть файл субтитрів розміром до 5 МБ.",
  audioDefault: "Типова аудіодоріжка", trackUnavailable: "Цей потік містить одну аудіодоріжку.", mediaInfo: "Інформація про потік",
  keyboardFullscreen: "Повний екран", keyboardMute: "Звук", keyboardPosition: "Перейти до 0–90%", keyboardHelpOpen: "Показати клавіші",
  usePcSettings: "Вибір із ПК", pcSettingsApplied: "Поточний вибір обробки з ПК застосовано до наступного потоку.",
  desktopSettings: "Налаштування на ПК", manageModels: "Моделі на ПК", manageComponents: "Компоненти на ПК",
  aboutConnection: "Підключений застосунок", build: "Збірка", unavailable: "Недоступно", reconnect: "Підключитися знову",
  titleYear: "Рік", episodeDuration: "Тривалість серії", source: "Джерело", ageRating: "Віковий рейтинг", country: "Країна",
  nextAiring: "Наступна серія", scoreMikai: "Оцінка Mikai", scoreMal: "Оцінка MyAnimeList", scoreHikka: "Оцінка Hikka",
  released: "Опубліковано", team: "Команда", episodesCount: "Серії", replies: "Відповіді", loadMore: "Завантажити ще",
  favoriteTeam: "Надавати перевагу цій команді", favoriteTeamSaved: "Улюблену команду збережено на ПК", shortDescription: "Опис",
  transliterate: "Транслітерація", transliterateNote: "Перетворення тексту за системами, які підтримує Mikai.", textToConvert: "Текст для транслітерації",
  system: "Система", convertedText: "Результат", returnToPlayer: "До плеєра", position: "Позиція",
  browserVolume: "Користуйтеся кнопками гучності пристрою", streamProgress: "Підготовка потоку", pageLabel: "Сторінка",
  deleteCollection: "Видалити добірку", deleteListEntry: "Вилучити зі списку", rewatch: "Записати повторний перегляд",
  clearRewatch: "Прибрати повторний перегляд", collectionUpdated: "Добірку оновлено", accountConnected: "Обліковий запис підключено через ПК",
  loadFailed: "Не вдалося завантажити цей розділ.", allEpisodesWatched: "Усі доступні серії переглянуто",
  noSpoilers: "Відкрийте обговорення, щоб прочитати коментарі.", metadataLoading: "Завантаження варіантів фільтрів…",
  browseSubtitle: "Знайдіть тайтл за настроєм, сезоном, форматом або командою перекладу.", historyPrivacy: "Прогрес перегляду спільний із застосунком на ПК.",
  nativeToolsNote: "Встановлення моделей, редагування ланцюжків і нативні інструменти відкриваються в застосунку на ПК.",
  finishedProducing: "Усі сегменти готові", processingNow: "Обробка", liveStream: "Прямий ефір", dragToSeek: "Перемотуйте в будь-яку точку"
});

Object.assign(en,{desktopRejected:"The video or desktop state has changed. Refresh the controls and try again.",featureUnavailable:"The current service does not provide this operation.",apiShape:"The service returned a response this version cannot display.",hasUaManga:"Ukrainian manga",hasUaDub:"Ukrainian dubbing",hasUaSubs:"Ukrainian subtitles",licensesMatch:"License matching"});
Object.assign(uk,{desktopRejected:"Відео або стан ПК змінився. Оновіть керування та спробуйте знову.",featureUnavailable:"Поточний сервіс не надає цієї операції.",apiShape:"Сервіс повернув відповідь, яку ця версія не може показати.",hasUaManga:"Українська манґа",hasUaDub:"Українське озвучення",hasUaSubs:"Українські субтитри",licensesMatch:"Збіг ліцензій"});
let desktopInfo = null;
let catalogueMetadata = null;
let metadataPromise = null;
let browseFilters = {};
let currentView = "home";
let libraryTab = "continue";
let sharedEntries = [];
const historyPages = new Map();
let lastHistoryPage = 1;
let currentFavourite = null;
let favouriteVersion = 0;
let favouritePending = false;
let favouriteRefreshing = false;
let externalSubtitleUrl = "";
let externalSubtitleName = "";
let externalSubtitleGeneration = 0;
let libraryRenderVersion = 0;
let toastTimer = 0;
const discoveryViews = [
  ["catalogue", "catalogueBrowse"], ["ongoing", "ongoing"], ["updates", "updates"], ["schedule", "schedule"],
  ["teams", "teams"], ["collections", "collections"], ["characters", "characters"], ["people", "people"],
  ["blog", "journal"], ["licenses", "licenses"], ["posters", "posters"]
];
const listFilterNames = ["genres", "genres_exclude", "tags", "tags_exclude", "years", "seasons", "formats", "statuses", "studios", "teams", "license_holders", "license_platforms"];
const scalarFilterNames = ["genres_match", "tags_match", "year_from", "year_to", "licensed", "hasUaManga", "hasUaDub", "hasUaSubs", "licensesMatch", "sort", "order"];

function resultOf(value) {
  return value && typeof value === "object" && Object.prototype.hasOwnProperty.call(value, "result") ? value.result : value;
}
function rowsOf(value) {
  if (Array.isArray(value?.items)) return value.items;
  const result = resultOf(value);
  if (Array.isArray(result)) return result;
  return [result?.items, result?.entries, result?.data, result?.results, result?.anime, result?.notifications,
    result?.collections, result?.characters, result?.people, result?.comments, result?.posts, result?.posters]
    .find(Array.isArray) || [];
}
function textOf(value, fallback = "") {
  if (typeof value === "string" || typeof value === "number") return String(value);
  if (!value || typeof value !== "object" || Array.isArray(value)) return fallback;
  return textOf(value[locale] || (locale === "uk" ? value.ua : value.english) || value.name || value.title || value.en || value.ua || value.original, fallback);
}
function rowTitle(row) {
  const names = row?.titles || row?.names;
  const language = storage.read("mikai-web-title-language") || desktopInfo?.defaults?.titleLanguage || "";
  const preferred = names && typeof names === "object" ? language === "original" ? names.original || names.native :
    ["en","english"].includes(language) ? names.english || names.en : ["uk","ua"].includes(language) ? names.ua || names.uk : "" : "";
  return textOf(preferred || row?.title || names || row?.name || row?.nameEn || row?.team?.name,
    textOf(row?.ref || row?.slug || row?.id));
}
function referenceOf(row, kind = "anime") {
  if (!row || typeof row !== "object") return "";
  if (validRef(row.ref)) return row.ref;
  const id = row.ids?.mikai ?? row.id;
  if ((typeof id === "number" && Number.isSafeInteger(id) && id > 0) || typeof id === "string" && validRef(id)) return String(id);
  if (validRef(row.slug)) return kind === "anime" ? "slug:" + row.slug : row.slug;
  if (kind === "anime" && Number.isSafeInteger(Number(row.ids?.mal)) && Number(row.ids.mal) > 0) return "mal:" + row.ids.mal;
  return "";
}
function animeOf(value) {
  const row = value?.anime || value;
  if (!row || typeof row !== "object") return {};
  return {...row, ref:referenceOf(row), title:rowTitle(row), poster:imageOf(row)};
}
function enumLabel(name,value) {
  const labels = {
    planned:["Planned","Заплановано"],watching:["Watching","Дивлюся"],completed:["Completed","Завершено"],paused:["On hold","Відкладено"],dropped:["Dropped","Покинуто"],
    airing:["Airing","Виходить"],finished:["Finished","Завершено"],upcoming:["Upcoming","Анонсовано"],announced:["Announced","Анонсовано"],
    winter:["Winter","Зима"],spring:["Spring","Весна"],summer:["Summer","Літо"],fall:["Autumn","Осінь"],autumn:["Autumn","Осінь"],
    name:["Title","Назва"],title:["Title","Назва"],year:["Year","Рік"],views:["Views","Перегляди"],score:["Score","Оцінка"],popularity:["Popularity","Популярність"],popular:["Popular","Популярні"],
    newest:["Newest","Найновіші"],new:["Newest","Нові"],updated:["Updated","Оновлені"],date:["Date","Дата"],items:["Titles","Тайтли"],position:["Position","Порядок"],added:["Date added","Дата додавання"],
    voice:["Dubbed","Озвучення"],sub:["Subtitled","Субтитри"],none:["None","Немає"],all:["All","Усі"],movie:["Movie","Фільм"],tv:["TV series","ТБ-серіал"]
  };
  return labels[String(value).toLowerCase()]?.[locale === "uk" ? 1 : 0] || String(value);
}
function safeUrl(value, {image = false} = {}) {
  if (typeof value !== "string" || !value || value.length > 8192) return "";
  try {
    const url = new URL(value, location.href);
    if (!(image ? ["https:", "http:"] : ["https:", "http:"]).includes(url.protocol) || url.username || url.password) return "";
    return url.href;
  } catch { return ""; }
}
function imageOf(row) {
  let value = row?.poster || row?.images?.poster || row?.images || row?.image || row?.avatar || row?.cover || row?.picture;
  if (!value && Array.isArray(row?.covers)) value = row.covers[0]?.uaPoster?.images || row.covers[0]?.poster;
  if (value?.images) value = value.images;
  if (value?.poster) value = value.poster;
  if (typeof value === "string") return safeUrl(value, {image: true});
  return safeUrl(value?.medium?.webp || value?.medium?.jpg || value?.big?.webp || value?.big?.jpg ||
    value?.small?.webp || value?.small?.jpg || value?.webp || value?.jpg || value?.url || "", {image: true});
}
function imageNode(url, className = "") {
  const image = make("img", "", className);
  image.src = url; image.alt = ""; image.loading = "lazy"; image.decoding = "async";
  image.referrerPolicy = "no-referrer";
  image.addEventListener("error", () => image.remove(), {once: true});
  return image;
}
function actionButton(label, action, className = "quiet") {
  const button = make("button", label, className); button.type = "button";
  button.addEventListener("click", action); return button;
}
function field(label, control, note = "") {
  const node = make("label", "", "field"); node.append(make("span", label), control);
  if (note) node.append(make("small", note, "note"));
  return node;
}
function selectControl(name, options, selected = "", includeAny = false) {
  const select = make("select"); select.name = name;
  if (includeAny) select.append(processingOption("", t("any")));
  for (const option of options || []) {
    if(option==null)continue;
    const value = typeof option === "object" ? option.value ?? option.id ?? option.name ?? option.slug : option;
    const label = typeof option === "object" ? textOf(option.label || option.ua && locale === "uk" && option.ua || option.name || option.title, String(value)) : enumLabel(name,value);
    if (value == null || typeof value === "object") continue;
    select.append(processingOption(String(value), label));
  }
  if (Array.from(select.options).some(option => option.value === String(selected))) select.value = String(selected);
  return select;
}
function textInput(name, value = "", type = "text") {
  const input = make("input"); input.name = name; input.type = type; input.value = value;
  input.autocomplete = "off"; return input;
}
function emptyState(title = "emptySection", note = "emptySectionNote", action = null) {
  const state = make("div", "", "empty-state");
  state.append(make("h3", t(title)), make("p", t(note), "note"));
  if (action) state.append(action); return state;
}
function sectionBlock(title, content, extra = null) {
  const section = make("section", "", "content-section");
  const heading = make("div", "", "content-heading"); heading.append(make("h2", title));
  if (extra) heading.append(extra);
  section.append(heading, content); return section;
}
function showToast(message, error = false) {
  let toast = el("web-toast");
  if (!toast) { toast = make("div", "", "web-toast"); toast.id = "web-toast"; toast.setAttribute("role", "status"); document.body.append(toast); }
  const host = playerIsFullscreen() ? el("player-frame") : document.body;
  if (toast.parentElement !== host) host.append(toast);
  clearTimeout(toastTimer); toast.textContent = message; toast.dataset.error = String(error); toast.hidden = false;
  toastTimer = setTimeout(() => { toast.hidden = true; }, error ? 7000 : 4000);
}
async function runAction(button, action, success = "saved") {
  if (button?.disabled) return false;
  if (button) { button.disabled = true; button.setAttribute("aria-busy", "true"); }
  try { await action(); if (success) showToast(t(success)); return true; }
  catch (error) { showToast(t(localizedErrorKey(error.message) || "actionFailed"), true); return false; }
  finally { if (button?.isConnected) { button.disabled = false; button.removeAttribute("aria-busy"); } }
}
function confirmAction(button, action) {
  const original = button.textContent;
  button.textContent = t("confirmRemove"); button.dataset.confirm = "true";
  const confirm = event => { event.preventDefault(); event.stopImmediatePropagation(); cleanup(); runAction(button, action); };
  const timer = setTimeout(cleanup, 5000);
  function cleanup() { clearTimeout(timer); button.removeEventListener("click", confirm, true); button.textContent = original; delete button.dataset.confirm; }
  button.addEventListener("click", confirm, true);
}
function openDialog(title, populate) {
  const active = document.activeElement;
  const dialog = make("dialog", "", "web-dialog");
  const heading = make("div", "", "content-heading"), headingText = make("h2", title);
  headingText.id = "dialog-title-" + Math.random().toString(36).slice(2);
  dialog.setAttribute("aria-labelledby", headingText.id);
  heading.append(headingText, actionButton(t("closePanel"), () => dialog.close()));
  const body = make("div", "", "dialog-body"); dialog.append(heading, body);
  const close = () => dialog.close();
  populate(body, close);
  dialog.addEventListener("close", () => {
    dialog.remove();
    if (active?.isConnected) active.focus({preventScroll: true});
    tvRemote?.syncLayers();
  }, {once: true});
  dialog.addEventListener("click", event => { if (event.target === dialog) { const r = dialog.getBoundingClientRect(); if (event.clientX < r.left || event.clientX > r.right || event.clientY < r.top || event.clientY > r.bottom) close(); } });
  document.body.append(dialog); dialog.showModal();
  tvRemote?.syncLayers();
  return dialog;
}
function dateLabel(value, withTime = false, timeZone) {
  if (!value) return "";
  const date = new Date(value); if (!Number.isFinite(date.getTime())) return textOf(value);
  return new Intl.DateTimeFormat(locale === "uk" ? "uk-UA" : "en-GB", {timeZone, day: "numeric", month: "short", ...(withTime ? {hour: "2-digit", minute: "2-digit"} : {year: "numeric"})}).format(date);
}
function entityRoute(kind, ref, section = "") {
  return "#entity/" + kind + "/" + encodeURIComponent(ref) + (section ? "?" + new URLSearchParams({section}) : "");
}
function animeCard(item, {meta = "", compact = false} = {}) {
  const row = animeOf(item);
  const card = make("a", "", compact ? "recent-card" : "card");
  card.href = "#title/" + encodeURIComponent(row.ref || "");
  const cover = make("div", "", compact ? "recent-cover" : "card-image");
  const poster = imageOf(row);
  if (poster) cover.append(imageNode(poster, compact ? "recent-poster" : ""));
  else cover.append(make("span", rowTitle(row).slice(0, 1) || "M", "poster-placeholder"));
  const copy = make("div", "", compact ? "recent-copy" : "card-copy");
  copy.append(make("p", rowTitle(row), compact ? "recent-title" : "card-title"));
  const count = row.episodes && typeof row.episodes === "object" ? row.episodes.total || row.episodes.aired : row.episodes;
  const subtitle = meta || [row.year, row.format ? enumLabel("format",row.format) : "", count ? count + " " + t("episodes") : ""].filter(Boolean).join(" · ");
  if (subtitle) copy.append(make("p", subtitle, compact ? "recent-meta" : "card-year"));
  card.append(cover, copy); return card;
}
function entityCard(row, kind) {
  if (row?.anime && referenceOf(row.anime) || kind === "anime") return animeCard(row);
  const value = row?.[kind] || row;
  const ref = kind === "blog" ? value.slug : referenceOf(value,kind) || value.slug || value.id;
  const card = make(ref != null ? "a" : "article", "", "entity-card");
  if (ref != null) card.href = entityRoute(kind, String(ref));
  const cover = make("div", "", "entity-image"), image = imageOf(value);
  if (image) cover.append(imageNode(image)); else cover.append(make("span", rowTitle(value).slice(0, 1) || "M", "entity-monogram"));
  const body = make("div", "", "entity-copy"); body.append(make("h3", rowTitle(value)));
  const description = textOf(value.description || value.excerpt || value.summary || value.role);
  if (description) body.append(make("p", plainArticle(description).slice(0, 220), "note"));
  const count = value.animeCount ?? value.anime_count;
  const meta = [count ? count + " " + t("allTitles") : "", value.author?.name || value.author,
    dateLabel(value.published_at || value.publishedAt)].filter(x => typeof x === "string" && x).join(" · ");
  if (meta) body.append(make("p", meta, "entity-meta"));
  card.append(cover, body); return card;
}
function plainArticle(value) {
  if (typeof value !== "string") return textOf(value);
  return new DOMParser().parseFromString(value, "text/html").body.textContent || "";
}
function articleNode(value) {
  const article = make("div", "", "article-body");
  if (typeof value !== "string") { article.textContent = textOf(value); return article; }
  const source = new DOMParser().parseFromString(value, "text/html").body;
  const allowed = new Set(["P", "BR", "H1", "H2", "H3", "H4", "H5", "H6", "UL", "OL", "LI", "BLOCKQUOTE", "STRONG", "EM", "B", "I", "CODE", "PRE", "HR", "A"]);
  function copy(node, target, depth = 0) {
    if (depth > 25) return;
    if (node.nodeType === Node.TEXT_NODE) { target.append(document.createTextNode(node.textContent)); return; }
    if (node.nodeType !== Node.ELEMENT_NODE || ["SCRIPT", "STYLE", "IFRAME", "OBJECT", "SVG", "FORM", "INPUT"].includes(node.tagName)) return;
    if (node.tagName === "SPAN" && node.hasAttribute("data-text-spoiler")) {
      const concealed = make("span");
      concealed.hidden = true;
      const toggle = actionButton(t("revealCommentSpoiler"), event => {
        event.preventDefault();
        event.stopPropagation();
        concealed.hidden = !concealed.hidden;
        toggle.textContent = t(concealed.hidden ? "revealCommentSpoiler" : "hideCommentSpoiler");
        toggle.setAttribute("aria-expanded", String(!concealed.hidden));
      }, "text-button");
      toggle.setAttribute("aria-expanded", "false");
      for (const nested of node.childNodes) copy(nested, concealed, depth + 1);
      target.append(toggle, concealed);
      return;
    }
    const child = allowed.has(node.tagName) ? make(node.tagName.toLowerCase()) : make("span");
    if (node.tagName === "SPAN" && node.style) {
      let content = child;
      if (["bold", "700"].includes(node.style.fontWeight)) {
        const strong = make("strong");
        content.append(strong);
        content = strong;
      }
      if (node.style.fontStyle === "italic") {
        const emphasis = make("em");
        content.append(emphasis);
        content = emphasis;
      }
      for (const nested of node.childNodes) copy(nested, content, depth + 1);
      target.append(child);
      return;
    }
    if (node.tagName === "A") {
      const href = safeUrl(node.getAttribute("href"));
      if (href) { child.href = href; child.target = "_blank"; child.rel = "noopener noreferrer"; }
    }
    for (const nested of node.childNodes) copy(nested, child, depth + 1);
    target.append(child);
  }
  for (const node of source.childNodes) copy(node, article);
  return article;
}
function discoveryTabs(selected) {
  const nav = make("nav", "", "browse-tabs"); nav.setAttribute("aria-label", t("discover"));
  for (const [key, label] of discoveryViews) {
    const link = make("a", t(label), "filter-chip");
    link.href = key === "catalogue" ? "#browse?" : "#explore/" + key;
    if (selected === key) link.setAttribute("aria-current", "page"); nav.append(link);
  }
  return nav;
}
function updateNavigation(view) {
  currentView = view; document.body.dataset.view = view;
  for (const [id, value] of [["nav-home", "home"], ["nav-browse", "browse"], ["nav-library", "library"]]) {
    const node = el(id); if (!node) continue;
    if (view === value || value === "browse" && ["title", "explore"].includes(view)) node.setAttribute("aria-current", "page");
    else node.removeAttribute("aria-current");
  }
  for (const [id, visible] of [["catalogue", view === "home" || view === "browse"], ["title-view", view === "title"], ["library-view", view === "library"], ["explore-view", view === "explore"]]) {
    if (el(id)) el(id).hidden = !visible;
  }
  if (el("catalogue-heading")) el("catalogue-heading").textContent = t(view === "browse" ? "navBrowse" : "homeTitle");
  const intro = document.querySelector(".catalogue-intro .intro-copy");
  if (intro) intro.textContent = t(view === "browse" ? "browseSubtitle" : "homeSubtitle");
  if (view !== "home") { if (el("recent")) el("recent").hidden = true; if (el("recent-opened")) el("recent-opened").hidden = true; }
}
function pageNavigation(data, number, route, ceiling = 100) {
  const value = resultOf(data);
  const result = value && !Array.isArray(value) ? {...data,...value} : data || {};
  const pages = Math.max(1, Math.min(ceiling, Number(result.pages || result.pagination?.pages || result.total_pages || Math.ceil((Number(result.total) || 0) / 24)) || 1));
  const nav = make("nav", "", "pager"); nav.setAttribute("aria-label", t("pageLabel"));
  if (number > 1) { const previous = make("a", t("previous"), "button quiet"); previous.href = route(number - 1); nav.append(previous); }
  nav.append(make("span", t("pageLabel") + " " + number + (pages > 1 ? " / " + pages : "")));
  if (number < pages) { const next = make("a", t("next"), "button quiet"); next.href = route(number + 1); nav.append(next); }
  nav.hidden = number === 1 && pages === 1; return nav;
}
async function ensureMetadata() {
  if (catalogueMetadata) return catalogueMetadata;
  if (!metadataPromise) metadataPromise = request("metadata").then(value => {
    catalogueMetadata = resultOf(value); return catalogueMetadata;
  }).finally(() => { metadataPromise = null; });
  return metadataPromise;
}

function filterValues(value) {
  return Array.isArray(value) ? value.map(String) : String(value || "").split(",").map(x => x.trim()).filter(Boolean);
}
function readFilters(params) {
  const filters = {};
  for (const key of [...listFilterNames, ...scalarFilterNames]) {
    const value = params.get(key);
    if (value && value.length <= 4096) filters[key] = value;
  }
  return filters;
}
function multiFilter(name, label, options, selected) {
  const details = make("details", "", "filter-section");
  const chosen = new Set(filterValues(selected));
  const summary = make("summary", label + (chosen.size ? " · " + chosen.size : ""));
  const search = textInput("", "", "search"); search.placeholder = t("filterSearch"); search.setAttribute("aria-label", t("filterSearch") + ": " + label);
  const list = make("div", "", "filter-options");
  for (const option of options || []) {
    if(option==null)continue;
    const value = typeof option === "object" ? option.value ?? option.id ?? option.name ?? option.slug : option;
    if (value == null || typeof value === "object") continue;
    const text = typeof option === "object" ? textOf(locale === "uk" && option.ua || option.label || option.name || option.title, String(value)) : String(option);
    const checkbox = make("input"); checkbox.type = "checkbox"; checkbox.name = name; checkbox.value = String(value); checkbox.checked = chosen.has(String(value));
    const row = make("label", "", "check"); row.dataset.filterLabel = text.toLocaleLowerCase(locale); row.append(checkbox, make("span", text)); list.append(row);
  }
  // Retain valid bookmarked values even if the latest metadata omitted them.
  for (const value of chosen) if (!Array.from(list.querySelectorAll("input")).some(input => input.value === value)) {
    const checkbox = make("input"); checkbox.type = "checkbox"; checkbox.name = name; checkbox.value = value; checkbox.checked = true;
    const row = make("label", "", "check"); row.dataset.filterLabel = value.toLocaleLowerCase(locale); row.append(checkbox, make("span", value)); list.prepend(row);
  }
  search.addEventListener("input", () => { const term = search.value.toLocaleLowerCase(locale); for (const row of list.children) row.hidden = !row.dataset.filterLabel.includes(term); });
  list.addEventListener("change", () => { const count = list.querySelectorAll("input:checked").length; summary.textContent = label + (count ? " · " + count : ""); });
  details.append(summary, search, list); return details;
}
function metadataOptions(name, fallback = []) {
  const value=catalogueMetadata?.[name]||catalogueMetadata?.meta?.[name];
  return Array.isArray(value)&&value.length?value:fallback;
}
function catalogueFormValues(form) {
  const data = new FormData(form), values = {};
  for (const key of [...listFilterNames, ...scalarFilterNames]) {
    const selected = data.getAll(key).map(String).map(item => item.trim()).filter(Boolean);
    if (selected.length && !(["genres_match", "tags_match"].includes(key) && selected[0] === "all"))
      values[key] = selected.join(",");
  }
  return values;
}

function refreshCatalogueTools() {
  const disclosure = el("catalogue-filters");
  if (!disclosure) {
    renderCatalogueTools();
    return;
  }
  renderCatalogueTools({
    draft: catalogueFormValues(disclosure.querySelector("form")),
    open: disclosure.open,
    advancedOpen: el("catalogue-filters-advanced").open,
    showYearRangeError: !!el("catalogue-year-range-error").textContent
  });
}

function renderCatalogueTools({draft = browseFilters, open = false, advancedOpen = false, showYearRangeError = false} = {}) {
  const target = el("catalogue-tools"); if (!target) return;
  const content = [discoveryTabs("catalogue")];
  const row = make("div", "", "filter-row");
  const disclosure = make("details", "", "catalogue-filters"); disclosure.id = "catalogue-filters";
  const count = Object.entries(browseFilters).filter(([key]) => !["sort", "order", "genres_match", "tags_match"].includes(key)).length;
  const summary = make("summary", t("filters") + (count ? " · " + count : ""), "filter-chip");
  const form = make("form", "", "filter-form");
  const grid = make("div", "", "filter-grid");
  for (const [name, label, options, fromMetadata] of [
    ["sort", "sort", metadataOptions("animeSortFields", metadataOptions("anime_sort_fields", ["name", "year", "views", "score"])), true],
    ["order", "sortOrder", [{value: "desc", label: t("descending")}, {value: "asc", label: t("ascending")}]],
    ["formats", "format", metadataOptions("formats"), true], ["statuses", "titleStatus", metadataOptions("statuses"), true],
    ["seasons", "season", metadataOptions("seasons"), true],
    ["licensed", "licensedFilter", [{value: "true", label: t("yes")}, {value: "false", label: t("no")}]]
  ]) {
    const value = draft[name] || "";
    const control = selectControl(name, options, value, true);
    // Keep missing choices in the form so serializing a draft distinguishes them from a clear.
    if (fromMetadata && value && !control.value) {
      control.append(processingOption(value, enumLabel(name, value)));
      control.value = value;
    }
    grid.append(field(t(label), control));
  }
  const yearFrom = textInput("year_from", draft.year_from || "", "number");
  const yearTo = textInput("year_to", draft.year_to || "", "number");
  const yearInputs = [yearFrom, yearTo];
  const yearRangeError = make("p", "", "note");
  yearRangeError.id = "catalogue-year-range-error";
  yearRangeError.setAttribute("role", "status");
  yearRangeError.dataset.error = "true";
  const reversed = () => yearFrom.valueAsNumber > yearTo.valueAsNumber;
  const showRangeError = visible => {
    yearRangeError.textContent = visible ? t("reversedYearRange") : "";
    for (const input of yearInputs) {
      if (visible) input.setAttribute("aria-invalid", "true");
      else input.removeAttribute("aria-invalid");
    }
  };
  const maxYear = String(new Date().getFullYear() + 5);
  for (const input of yearInputs) {
    input.min = "1900"; input.max = maxYear; input.inputMode = "numeric";
    input.setAttribute("aria-describedby", yearRangeError.id);
    input.addEventListener("input", () => {
      if (yearRangeError.textContent && !reversed()) showRangeError(false);
    });
  }
  const yearEnd = make("div");
  yearEnd.append(field(t("yearTo"), yearTo), yearRangeError);
  grid.append(field(t("yearFrom"), yearFrom), yearEnd);
  if (draft.years) {
    const exactYears = make("input");
    exactYears.type = "hidden";
    exactYears.name = "years";
    exactYears.value = draft.years;
    form.append(exactYears);
  }
  if (showYearRangeError) showRangeError(true);
  const genreOptions = metadataOptions("genres"), tagOptions = metadataOptions("tags");
  for (const [name, label, options] of [["genres", "genres", genreOptions], ["genres_exclude", "excludeGenres", genreOptions],
    ["tags", "tags", tagOptions], ["tags_exclude", "excludeTags", tagOptions], ["studios", "studios", metadataOptions("studios")]]) {
    grid.append(multiFilter(name, t(label), options, draft[name]));
  }
  const advanced = make("details", "", "filter-section");
  advanced.id = "catalogue-filters-advanced";
  advanced.append(make("summary", t("filters") + " · " + t("matchMode")));
  const advancedGrid = make("div", "", "filter-grid");
  for (const [name, label] of [["genres_match", "genres"], ["tags_match", "tags"]]) advancedGrid.append(field(t(label) + " · " + t("matchMode"),
    selectControl(name, [{value: "all", label: t("matchAll")}, {value: "any", label: t("matchAny")}], draft[name] || "all")));
  for (const [name, label, help] of [["teams", "teamIds", "teamIdsHint"], ["license_holders", "licenseHolders", ""]]) {
    const input = textInput(name, draft[name] || ""); input.maxLength = 512;
    if (name === "teams") { input.inputMode = "numeric"; input.pattern = "[0-9, ]*"; }
    advancedGrid.append(field(t(label), input, help ? t(help) : ""));
  }
  for (const [name,label] of [["hasUaManga",locale === "uk" ? "Українська манґа" : "Ukrainian manga"],["hasUaDub",locale === "uk" ? "Українське озвучення" : "Ukrainian dubbing"],["hasUaSubs",locale === "uk" ? "Українські субтитри" : "Ukrainian subtitles"]]) {
    advancedGrid.append(field(label,selectControl(name,[{value:"true",label:t("yes")},{value:"false",label:t("no")}],draft[name]||"",true)));
  }
  advancedGrid.append(field(t("licenseHolders") + " · " + t("matchMode"),selectControl("licensesMatch",[{value:"exact",label:t("matchAll")},{value:"any",label:t("matchAny")}],draft.licensesMatch === "all" ? "exact" : draft.licensesMatch || "",true)));
  advanced.append(advancedGrid);
  const actions = make("div", "", "actions"); const submit = make("button", t("applyFilters"), "primary"); submit.type = "submit";
  actions.append(submit, actionButton(t("clearFilters"), () => { browseFilters = {}; go(browseRoute(query, 1, {})); }));
  form.append(grid, advanced, actions);
  form.addEventListener("submit", event => {
    event.preventDefault();
    if (reversed()) {
      showRangeError(true);
      yearTo.focus();
      return;
    }
    browseFilters = catalogueFormValues(form);
    go(browseRoute(query, 1, browseFilters));
  });
  disclosure.open = open;
  advanced.open = advancedOpen;
  disclosure.append(summary, form); row.append(disclosure);
  const random = actionButton(t("randomTitle"), event => runAction(event.currentTarget, async () => {
    const found = resultOf(await request("random", {genres: browseFilters.genres || "", formats: browseFilters.formats || ""}));
    const ref = found?.ref || found?.anime?.ref;
    if (!validRef(ref)) throw new Error("loadFailed"); go("#title/" + encodeURIComponent(ref));
  }, ""), "filter-chip"); row.append(random);
  const active = make("div", "", "active-filters"); active.setAttribute("aria-label", t("activeFilters"));
  for (const [key, value] of Object.entries(browseFilters)) {
    if (["genres_match", "tags_match"].includes(key)) continue;
    const labelKey = {genres_exclude:"excludeGenres",tags_exclude:"excludeTags",formats:"format",statuses:"titleStatus",seasons:"season",year_from:"yearFrom",year_to:"yearTo",licensed:"licensedFilter",license_holders:"licenseHolders",license_platforms:"licensePlatforms",order:"sortOrder"}[key] || key;
    const chip = actionButton(t(labelKey) + ": " + value + " ×", () => {
      const next = {...browseFilters}; delete next[key]; browseFilters = next; go(browseRoute(query, 1, next));
    }, "filter-chip active"); chip.setAttribute("aria-label", t("remove") + " · " + t(labelKey) + ": " + value); active.append(chip);
  }
  content.push(row, active); target.replaceChildren(...content);
  if (!catalogueMetadata) {
    const loading = make("p", t("metadataLoading"), "note"); form.prepend(loading);
    ensureMetadata().then(() => {
      if (disclosure.isConnected && ["home", "browse"].includes(currentView)) {
        // Do not replace an open form while someone is choosing filters.
        if (!disclosure.open) refreshCatalogueTools();
        else loading.replaceWith(actionButton(t("syncNow"), refreshCatalogueTools, "text-button"));
      }
    }).catch(() => { loading.textContent = t("loadFailed"); });
  }
}

function detailRows(entries) {
  const list = make("dl", "", "detail-list");
  for (const [name, value] of entries) {
    if (value == null || value === "" || typeof value === "object") continue;
    const row = make("div", "", "detail-row"); row.append(make("dt", name), make("dd", value)); list.append(row);
  }
  return list;
}
async function desktopAction(action, values = {}) {
  const result = await request("desktop-action", {action, ...values}, "POST");
  if (result?.ok === false || result?.opened === false || result?.accepted === false) {
    throw new Error("desktopRejected");
  }
  showToast(t("sentToDesktop"));
}
async function historyAction(action, values = {}) {
  const result = await request("history-action", {action, ...values}, "POST");
  historyRefresh = null;
  if (action === "remove-title") {
    histories.delete(values.ref);
    sharedEntries = sharedEntries.filter(row => row.ref !== values.ref);
    for (const snapshot of historyPages.values())
      snapshot.entries = snapshot.entries.filter(row => row.ref !== values.ref);
  }
  if (action === "recent.remove") {
    sharedRecent = sharedRecent.filter(row => row.ref !== values.ref);
    storage.write("mikai-web-recent", JSON.stringify(localRecentItems().filter(row => row.ref !== values.ref)));
  }
  applyHistorySnapshot(result, values.ref, 1);
  await refreshHistory();
  if (details?.ref === values.ref) { selectEpisode(false); renderTitleExtras(); }
}
function renderTitleExtras() {
  const target = el("title-extras"); if (!target || !details) return;
  const title = details, actions = make("div", "", "actions title-actions");
  actions.append(actionButton(t("openOnDesktop"), event => runAction(event.currentTarget, () => desktopAction("title", {ref: title.ref}), "")));
  const selected = episode.value, history = histories.get(title.ref) || {}, isWatched = history.watched?.includes(selected);
  if (selected) {
    const watched = actionButton(t(isWatched ? "markUnwatched" : "markWatched"), event => {
      const ep = episode.value;
      if (!ep) return;
      return runAction(event.currentTarget,
        () => historyAction("watched", {ref: title.ref, episode: ep, watched: !histories.get(title.ref)?.watched?.includes(ep)}), "historyUpdated");
    });
    watched.id = "title-watched-action"; actions.append(watched);
    const reset = actionButton(t("resetProgress"), event => {
      const ep = episode.value;
      if (!ep) return;
      return runAction(event.currentTarget, () => historyAction("reset", {ref: title.ref, episode: ep}), "progressReset");
    });
    reset.id = "title-reset-action"; reset.hidden = !(Number(history.offsets?.[selected]) > 0); actions.append(reset);
  }
  actions.append(actionButton(t("addToList"), () => openListEditor(title.ref)));
  const mikai = make("a", t("viewOnMikai"), "text-button"); mikai.href = "https://mikai.me/anime/" + encodeURIComponent(title.ref); mikai.target = "_blank"; mikai.rel = "noopener noreferrer"; actions.append(mikai);
  const releaseValue = currentRelease();
  const preferredTeam = releaseValue?.teams?.[0];
  const preferredProvider = releaseValue?.providers?.[0];
  if (preferredTeam?.slug && preferredProvider) {
    const favorite = releaseMatchesFavourite(releaseValue);
    const button = actionButton((favorite ? "✓ " : "") + t("favoriteTeam"), event => runAction(event.currentTarget, async () => {
      const version=++favouriteVersion;favouritePending=true;
      try {
        const active = releaseMatchesFavourite(releaseValue), ref = title.favouriteRef || title.ref;
        const value = await request("favourite-action", active ? {action:"clear", ref} :
          {action:"set", ref, provider:preferredProvider, teamSlug:preferredTeam.slug, releaseId:releaseValue.id}, "POST");
        if(version===favouriteVersion&&details?.ref===title.ref){currentFavourite=value.favourite||null;paintFavouriteChoice();}
      }finally{if(version===favouriteVersion)favouritePending=false;}
    }, "favoriteTeamSaved"), "text-button");
    button.id="favorite-release";
    button.setAttribute("aria-pressed", String(favorite)); actions.append(button);
  }
  const contents = [actions];
  const tags = make("div", "", "filter-row title-tags");
  for (const [items, key] of [[title.genres, "genres"], [title.tags, "tags"]]) for (const tag of Array.isArray(items) ? items : []) {
    const name = typeof tag === "string" ? tag : tag.name;
    const chip = make("a", textOf(locale === "uk" && tag.ua || tag, name), "filter-chip");
    chip.href = browseRoute("", 1, {[key]: name}); tags.append(chip);
  }
  if (tags.children.length) contents.push(tags);
  const stats = title.episodeStats || title.episodes || {}, scores = title.scores || {};
  const facts = detailRows([
    [t("format"), title.format ? enumLabel("format",title.format) : ""], [t("titleStatus"), title.status ? enumLabel("status",title.status) : ""], [t("titleYear"), title.year || dateLabel(title.start_date || title.startDate)],
    [t("studio"), title.studio], [t("source"), title.source], [t("ageRating"), title.age_rating || title.ageRating], [t("country"), title.country],
    [t("episodesCount"), stats.total], [t("episodeDuration"), (stats.durationMin || stats.duration_min || stats.durationMinutes) ? (stats.durationMin || stats.duration_min || stats.durationMinutes) + " min" : ""],
    [t("scoreMikai"), scores.mikai], [t("scoreMal"), scores.mal], [t("scoreHikka"), scores.hikka],
    [t("nextAiring"), dateLabel(title.next_episode?.airing || title.nextEpisode?.airing, true)]
  ]);
  if (facts.children.length) contents.push(sectionBlock(t("titleInformation"), facts));
  for (const [key, label] of [["relations", "relatedTitles"], ["similar", "similarTitles"]]) {
    const items = Array.isArray(title[key]) ? title[key] : [];
    if (!items.length) continue;
    const grid = make("div", "", "grid related-grid");
    for (const item of items) if (validRef((item.anime || item).ref)) grid.append(animeCard(item, {meta: textOf(item.kind)}));
    if (grid.children.length) contents.push(sectionBlock(t(label), grid));
  }
  const art = title.posters || title.ua_posters || title.uaPosters;
  if (Array.isArray(art) && art.length) {
    const grid = make("div", "", "artwork-grid");
    for (const item of art) {
      const src = imageOf(item); if (!src) continue;
      const button = actionButton(textOf(item.author), () => openDialog(t("artwork"), body => { body.append(imageNode(src, "artwork-full")); if (item.author) body.append(make("p", textOf(item.author), "note")); }), "artwork-button");
      button.prepend(imageNode(src)); button.setAttribute("aria-label", t("artwork") + (item.author ? " · " + textOf(item.author) : "")); grid.append(button);
    }
    if (grid.children.length) contents.push(sectionBlock(t("artwork"), grid));
  }
  const tabs = make("div", "", "browse-tabs");
  for (const [section, label] of [["characters", "characters"], ["staff", "staff"], ["comments", "comments"]]) {
    const link = make("a", t(label), "filter-chip"); link.href = entityRoute("anime", title.ref, section); tabs.append(link);
  }
  contents.push(tabs); target.replaceChildren(...contents);
}
function paintTitleHistoryActions() {
  const history=histories.get(details?.ref)||{},selected=episode.value;
  const watched=el("title-watched-action"),reset=el("title-reset-action");
  if(watched&&!watched.disabled)watched.textContent=t(history.watched?.includes(selected)?"markUnwatched":"markWatched");
  if(reset)reset.hidden=!(Number(history.offsets?.[selected])>0);
}
function releaseMatchesFavourite(value) {
  if (!currentFavourite?.teamSlug || !currentFavourite?.provider) return false;
  const normalize = provider => String(provider || "").toLowerCase().replace(/^moonanime$/, "moon");
  return value?.teams?.some(team => team.slug?.toLowerCase() === currentFavourite.teamSlug.toLowerCase()) &&
    value?.providers?.some(provider => normalize(provider) === normalize(currentFavourite.provider));
}

function paintFavouriteChoice() {
  const button=el("favorite-release"),release=currentRelease(); if(!button||!release)return;
  const active = releaseMatchesFavourite(release);
  button.textContent=(active?"✓ ":"")+t("favoriteTeam");button.setAttribute("aria-pressed",String(active));
}
async function refreshFavourite() {
  if(currentView!=="title"||!details?.ref||favouritePending||favouriteRefreshing)return;
  const ref=details.ref,version=favouriteVersion;favouriteRefreshing=true;
  try {
    const data=await request("favourite",{ref:details.favouriteRef || ref});
    if(details?.ref===ref&&version===favouriteVersion&&!favouritePending){currentFavourite=data.favourite||null;paintFavouriteChoice();}
  }catch{/* Preserve the last shared preference while the PC is unreachable. */}
  finally{favouriteRefreshing=false;}
}

function featureFailure(target, retry, error) {
  const state = emptyState("loadFailed", "catalogueFailed", actionButton(t("retry"), retry));
  const key = localizedErrorKey(error?.message);
  if (key) state.querySelector("p").textContent = t(key);
  target.replaceChildren(state);
}
function exploreRoute(view, values = {}) {
  const params = new URLSearchParams(Object.entries(values).filter(([, value]) => value != null && value !== ""));
  const query = params.toString();
  return "#explore/" + view + (query ? "?" + query : "");
}
function featureSearch(view, params) {
  const form = make("form", "", "search feature-search"); form.setAttribute("role", "search");
  const input = textInput("q", params.get("q") || "", "search"); input.maxLength = 120;
  input.placeholder = t("search"); input.setAttribute("aria-label", t("search"));
  const button = make("button", t("search"), "primary"); button.type = "submit";
  form.append(input, button);
  form.addEventListener("submit", event => { event.preventDefault(); go(exploreRoute(view, {q: input.value.trim()})); });
  return form;
}
async function renderExplore(route, version, signal) {
  const [path, search = ""] = route.slice(1).split("?");
  const parts = path.split("/");
  if (parts[0] === "entity") return renderEntity(parts[1], parts.slice(2).join("/"), new URLSearchParams(search), version, signal);
  const view = discoveryViews.some(([key]) => key === parts[1]) ? parts[1] : "ongoing";
  const params = new URLSearchParams(search);
  const number = Math.max(1, Math.min(100, Number(params.get("page")) || 1));
  const target = el("explore-content");
  const label = discoveryViews.find(([key]) => key === view)?.[1] || "discover";
  el("explore-heading").textContent = t(label); document.title = t(label) + " · Mikai Web";
  el("explore-description").textContent = t("exploreSubtitle");
  const searchAllowed = ["teams", "characters", "people", "collections"].includes(view);
  const tabs = discoveryTabs(view), content = make("div", "", "explore-results");
  content.setAttribute("aria-busy", "true"); content.append(make("p", t("loading"), "note"));
  target.replaceChildren(tabs, ...(searchAllowed ? [featureSearch(view, params)] : []), content);
  if (view === "people") {
    content.removeAttribute("aria-busy"); content.replaceChildren();
    const searchForm = target.querySelector(".feature-search"); if (searchForm) searchForm.remove();
    const form = make("form", "", "search person-lookup");
    const input = textInput("ref", params.get("q") || ""); input.required = true; input.maxLength = 128;
    input.placeholder = locale === "uk" ? "ID людини або id-slug" : "Person ID or id-slug";
    input.setAttribute("aria-label", input.placeholder);
    const submit = make("button",t("open"),"primary"); submit.type="submit";
    form.append(input,submit);
    form.addEventListener("submit",event=>{event.preventDefault(); if(validRef(input.value.trim()))go(entityRoute("person",input.value.trim(),"staff"));});
    content.append(make("p", locale === "uk" ? "Відкрийте людину зі списку авторів чи акторів тайтлу або введіть її ідентифікатор Mikai. API підтримує окремі профілі людей." : "Open a person from a title’s staff or voice cast, or enter their Mikai identifier. The API supports individual profiles.", "note"), form);
    return;
  }
  if (view === "characters" && (params.get("q") || "").replace(/[^\p{L}\p{N}]/gu, "").length < 2) {
    content.removeAttribute("aria-busy");
    content.replaceChildren(make("p",locale === "uk" ? "Введіть щонайменше дві літери імені персонажа, щоб почати пошук." : "Enter at least two letters of a character’s name to search.","empty-state"));
    return;
  }
  try {
    const requestParams = {page: number, limit: 24};
    for (const name of ["q", "since", "order", "sort", "tag", "holder", "platform", "author", "team", "haveVoice", "haveSubs"]) {
      if (params.get(name)) requestParams[name] = params.get(name);
    }
    const data = await request(view, requestParams, "GET", signal);
    if (version !== routeVersion) return;
    content.replaceChildren();
    if (view === "schedule") renderSchedule(content, resultOf(data));
    else {
      const rows = rowsOf(data);
      const kind = {teams: "team", characters: "character", people: "person", collections: "collection", blog: "blog", ongoing: "anime", updates: "anime"}[view];
      const grid = make("div", "", ["ongoing", "updates"].includes(view) ? "grid" : "entity-grid");
      for (const row of rows) {
        if (view === "updates") {
          const anime = animeOf(row);
          if (!validRef(anime.ref)) continue;
          const provider = textOf(row.provider), releaseId = textOf(row.releaseId || row.release_id);
          const meta = [row.episode != null ? t("episode") + " " + row.episode : "",
            textOf(row.teamName || row.team_name), row.kind ? enumLabel("kind", row.kind) : "",
            provider, dateLabel(row.publishedAt || row.published_at, true)].filter(Boolean).join(" · ");
          const card = animeCard(anime, {meta});
          if (releaseId) {
            const query = new URLSearchParams({release:releaseId});
            if (row.episode != null) query.set("episode", String(row.episode));
            if (provider) query.set("provider", provider);
            card.href += "?" + query;
          }
          grid.append(card);
        } else if (view === "licenses") grid.append(licenseCard(row));
        else if (view === "posters") grid.append(posterCard(row));
        else if (kind === "anime") { if (validRef(animeOf(row).ref)) grid.append(animeCard(row)); }
        else grid.append(entityCard(row, kind));
      }
      content.append(grid.children.length ? grid : emptyState());
    }
    content.append(pageNavigation(data, number, page => exploreRoute(view, {...Object.fromEntries(params), page})));
  } catch (error) {
    if (version === routeVersion && error.name !== "AbortError") featureFailure(content, () => navigate(true), error);
  } finally { if (version === routeVersion) content.removeAttribute("aria-busy"); }
}
function renderSchedule(target, data) {
  const days = data?.days || data?.schedule || data || {};
  const dayNames = {monday:["Monday","Понеділок"],tuesday:["Tuesday","Вівторок"],wednesday:["Wednesday","Середа"],thursday:["Thursday","Четвер"],friday:["Friday","П’ятниця"],saturday:["Saturday","Субота"],sunday:["Sunday","Неділя"]};
  const weekdays = Object.keys(dayNames);
  const groups = (Array.isArray(days) ? days.map(row => [row.day || row.date || row.name, row.items || row.entries || row.anime || []]) : Object.entries(days))
    .filter(([day, entries]) => weekdays.includes(String(day).toLowerCase()) && Array.isArray(entries))
    .sort(([left], [right]) => weekdays.indexOf(String(left).toLowerCase()) - weekdays.indexOf(String(right).toLowerCase()));
  if (!groups.length) { target.append(emptyState()); return; }
  const nav = make("div", "", "schedule-days browse-tabs"), panel = make("div", "", "schedule-panel");
  nav.setAttribute("role", "tablist"); nav.setAttribute("aria-label", t("schedule"));
  const timeZone = "Europe/Kyiv";
  const weekday = new Intl.DateTimeFormat("en", {timeZone, weekday:"long"}).format(new Date()).toLowerCase();
  let active = Math.max(0, groups.findIndex(([day]) => String(day).toLowerCase() === weekday));
  target.append(make("p", t("scheduleKyivTime"), "note"));
  const draw = index => {
    active = index;
    for (const [i, button] of Array.from(nav.children).entries()) { button.setAttribute("aria-selected", String(i === active)); button.tabIndex = i === active ? 0 : -1; }
    const grid = make("div", "", "grid");
    for (const entry of groups[active][1]) if (validRef(animeOf(entry).ref)) grid.append(animeCard(entry, {meta: [entry.episode != null ? t("episode") + " " + entry.episode : "", dateLabel(entry.airing, true, timeZone)].filter(Boolean).join(" · ")}));
    panel.replaceChildren(grid.children.length ? grid : emptyState());
    panel.setAttribute("role", "tabpanel"); panel.setAttribute("aria-labelledby", "schedule-day-" + active);
  };
  groups.forEach(([day], index) => {
    const label = dayNames[String(day).toLowerCase()]?.[locale === "uk" ? 1 : 0] || dateLabel(day) || day;
    const button = actionButton(label, () => draw(index), "filter-chip"); button.id = "schedule-day-" + index; button.setAttribute("role", "tab");
    button.addEventListener("keydown", event => {
      if (!["ArrowLeft", "ArrowRight", "Home", "End"].includes(event.key)) return;
      event.preventDefault(); const next = event.key === "Home" ? 0 : event.key === "End" ? groups.length - 1 : (active + (event.key === "ArrowRight" ? 1 : groups.length - 1)) % groups.length;
      draw(next); nav.children[next].focus();
    }); nav.append(button);
  }); target.append(nav, panel); draw(active);
}
function licenseCard(row) {
  const card = make("article", "", "entity-card"); const copy = make("div", "", "entity-copy");
  if (referenceOf(row.anime)) copy.append(animeCard(row.anime, {compact: true}));
  else copy.append(make("h3", rowTitle(row) || textOf(row.licensedBy || row.holder || row.licenseHolder, t("licenses"))));
  copy.append(detailRows([[t("licenseHolders"), textOf(row.licensedBy || row.holder || row.licenseHolder || row.license_holder)], [t("licensePlatforms"), textOf(row.platform)], [t("released"), dateLabel(row.updatedAt || row.since || row.createdAt || row.created_at)]]));
  const url = safeUrl(row.link || row.url); if (url) { const link = make("a", t("open"), "text-button"); link.href = url; link.target = "_blank"; link.rel = "noopener noreferrer"; copy.append(link); }
  if (typeof row.uaDub === "boolean" || typeof row.uaSubs === "boolean") copy.append(make("p", [row.uaDub ? t("hasUaDub") : "",row.uaSubs ? t("hasUaSubs") : ""].filter(Boolean).join(" · "), "note"));
  card.append(copy); return card;
}
function posterCard(row) {
  const card = make("article", "", "entity-card poster-card"); const url = imageOf(row);
  if (url) card.append(actionButton("", () => openDialog(t("artwork"), body => body.append(imageNode(url, "artwork-full"))), "artwork-button"));
  if (url) { card.firstChild.append(imageNode(url)); card.firstChild.setAttribute("aria-label", t("artwork") + " · " + rowTitle(row.anime || row)); }
  const copy = make("div", "", "entity-copy"); copy.append(make("h3", rowTitle(row.anime || row) || t("artwork")), make("p", textOf(row.poster?.author || row.author), "note"));
  if (referenceOf(row.anime)) { const link = make("a", t("open"), "text-button"); link.href = "#title/" + encodeURIComponent(referenceOf(row.anime)); copy.append(link); }
  card.append(copy); return card;
}
async function renderEntity(kind, encodedRef, params, version, signal) {
  const target = el("explore-content");
  const types = {team:{list:"teams",detail:"team",sections:["anime"]},character:{list:"characters",detail:"character",sections:["anime","voices"]},
    person:{list:"people",detail:"person",sections:["staff","voices"]},collection:{list:"collections",detail:"collection",sections:["anime","comments"]},
    blog:{list:"blog",detail:"blog-post",sections:["comments"]},anime:{list:"catalogue",detail:"title",sections:["characters","staff","comments"]}};
  const config = types[kind]; let ref;
  try { ref = decodeURIComponent(encodedRef); } catch { ref = ""; }
  if (!config || !ref || ref.length > 128 || !/^[A-Za-z0-9_~.:-]+$/.test(ref)) { featureFailure(target, () => go("#browse?"), new Error("invalidRequest")); return; }
  const selected = config.sections.includes(params.get("section")) ? params.get("section") : kind === "blog" ? "overview" : config.sections[0];
  el("explore-heading").textContent = t("loading"); el("explore-description").textContent = "";
  const back = make("a", "← " + t(config.list === "blog" ? "journal" : config.list === "catalogue" ? "navBrowse" : config.list), "back");
  back.href = config.list === "catalogue" ? "#title/" + encodeURIComponent(ref) : "#explore/" + config.list;
  const body = make("div", "", "entity-detail"); body.setAttribute("aria-busy", "true"); target.replaceChildren(back, body);
  try {
    const query = kind === "blog" ? {slug: ref} : {ref};
    const data = resultOf(await request(config.detail, query, "GET", signal));
    if (version !== routeVersion) return;
    const item = kind === "team" && data?.team ? {...data,...data.team} : data?.[kind] || data;
    const title = rowTitle(item) || ref; el("explore-heading").textContent = title; document.title = title + " · Mikai Web";
    const hero = make("div", "", "entity-hero"); const image = imageOf(item);
    if (image) hero.append(imageNode(image, "entity-portrait"));
    const copy = make("div", "", "entity-description");
    const description = kind === "blog" && item.contentHtml ? item.contentHtml
      : item.description || item.biography || item.content || item.body || item.excerpt;
    if (description) {
      const withSpoilers = kind === "blog" ? description
        : String(description)
            .replace(/::spoiler\s*\n([\s\S]*?)\n::/g, (_m, inner) =>
              `<details class="spoiler"><summary>${t("revealCommentSpoiler")}</summary><p>${inner}</p></details>`)
            .replace(/:inline-spoiler\[([^\]]*)\]/g, (_m, inner) =>
              `<span data-text-spoiler>${inner}</span>`);
      copy.append(articleNode(withSpoilers));
    }
    if (kind === "team") {
      copy.append(detailRows([["ID", item.id || item.team?.id], [t("released"), dateLabel(item.birthday)]]));
      const teamId = item.id || item.team?.id;
      if (teamId) { const link = make("a", t("allTitles"), "filter-chip"); link.href = browseRoute("", 1, {teams: String(teamId)}); copy.append(link); }
    }
    if (kind === "anime") { const link = make("a", t("watch"), "button primary"); link.href = "#title/" + encodeURIComponent(ref); copy.append(link); }
    hero.append(copy); body.append(hero);
    const tabs = make("nav", "", "browse-tabs"); tabs.setAttribute("aria-label", t("overview"));
    for (const section of [...(kind === "blog" ? ["overview"] : []), ...config.sections]) {
      const label = {anime:"allTitles",voices:"voiceCast"}[section] || section;
      const link = make("a", t(label), "filter-chip"); link.href = entityRoute(kind, ref, section);
      if (section === selected) link.setAttribute("aria-current", "page"); tabs.append(link);
    }
    body.append(tabs);
    if (selected !== "overview") {
      const section = make("div", "", "entity-section");
      body.append(section);
      const endpoint = kind === "blog" ? "blog-comments" : kind + "-" + selected;
      const number = Math.max(1, Math.min(100, Number(params.get("page")) || 1));
      const load = async () => {
        section.setAttribute("aria-busy", "true");
        section.replaceChildren(make("p", t("loading"), "note"));
        try {
          const list = await request(endpoint, {...query, page:number, limit:24}, "GET", signal);
          if (version !== routeVersion) return;
          section.replaceChildren();
          const rows = rowsOf(list);
          if (selected === "comments") renderComments(section, rows, signal, version);
          else renderCredits(section, rows, kind, selected);
          section.append(pageNavigation(list, number, page => entityRoute(kind, ref, selected) + "&page=" + page));
        } catch (error) {
          if (version === routeVersion && error.name !== "AbortError") featureFailure(section, load, error);
        } finally { section.removeAttribute("aria-busy"); }
      };
      await load();
    }
  } catch (error) {
    if (version === routeVersion && error.name !== "AbortError") featureFailure(body, () => navigate(true), error);
  } finally { if (version === routeVersion) body.removeAttribute("aria-busy"); }
}
function renderCredits(target, rows, kind, selected) {
  const roleText = value => Array.isArray(value) ? value.map(item => textOf(item.ua && locale === "uk" ? item.ua : item.en || item.name || item.slug)).filter(Boolean).join(" · ") : textOf(value);
  if (kind === "anime" && selected === "staff" && rows.some(row => Array.isArray(row.items))) {
    for (const group of rows) {
      const grid = make("div", "", "entity-grid");
      for (const row of group.items || []) if (row.person) grid.append(entityCard({...row.person,description:roleText(row.roles)},"person"));
      if (grid.children.length) target.append(sectionBlock(textOf(group.category,t("staff")),grid));
    }
  } else if (kind === "character" && selected === "voices" && rows.some(row => Array.isArray(row.actors))) {
    for (const group of rows) {
      const grid = make("div", "", "entity-grid");
      for (const actor of group.actors || []) if (actor.person) grid.append(entityCard(actor.person,"person"));
      let language = textOf(group.language);
      try { language = new Intl.DisplayNames([locale],{type:"language"}).of(language) || language; } catch { /* The API label is already safe text. */ }
      if (grid.children.length) target.append(sectionBlock(language || t("voiceCast"),grid));
    }
  } else {
    const grid = make("div", "", selected === "anime" || kind === "person" ? "grid" : "entity-grid");
    for (const row of rows) {
      if (selected === "anime" || referenceOf(row.anime)) {
        const anime = animeOf(row); if (!validRef(anime.ref)) continue;
        const meta = [row.character ? rowTitle(row.character) : "", roleText(row.roles || row.role), textOf(row.language)].filter(Boolean).join(" · ");
        grid.append(animeCard(anime,{meta}));
      } else if (row.character || selected === "characters") grid.append(entityCard(row,"character"));
      else grid.append(entityCard(row.person || row,"person"));
    }
    if (grid.children.length) target.append(grid);
  }
  if (!target.children.length) target.append(emptyState());
}
function renderComments(target, rows, signal, version) {
  if (!rows.length) { target.append(emptyState()); return; }
  const list = make("div", "", "comment-list");
  for (const row of rows) {
    const card = make("article", "", "comment-card");
    const author = textOf(row.author?.name || row.author?.username || row.user?.name || row.username, "Mikai");
    card.append(make("h3", author), make("p", dateLabel(row.createdAt || row.created_at, true), "note"), articleNode(row.text || row.content || row.body || ""));
    const inline = Array.isArray(row.replies) ? row.replies : [];
    const count = Math.max(inline.length, Number(row.repliesCount || row.replies_count) || 0);
    if (count > 0) {
      const replies = make("details", "", "comment-replies"); replies.append(make("summary", t("replies") + " · " + count));
      const content = make("div"), state = make("p", "", "note");
      state.setAttribute("role", "status");
      const seen = new Set();
      const appendReplies = entries => {
        const fresh = entries.filter(reply => {
          if (reply.id == null) return true;
          const id = String(reply.id);
          if (seen.has(id)) return false;
          seen.add(id);
          return true;
        });
        if (fresh.length) renderComments(content, fresh, signal, version);
      };
      appendReplies(inline);
      let page = 1;
      const more = actionButton(t("loadMore"), async () => {
        more.disabled = true;
        state.textContent = t("loading");
        try {
          const data = await request("comment-replies", {id:row.id, page, limit:20}, "GET", signal);
          if (version !== routeVersion || !replies.isConnected) return;
          appendReplies(rowsOf(data));
          state.textContent = "";
          more.textContent = t("loadMore");
          const pages = Number(data.pages ?? resultOf(data)?.pages) || Math.ceil(count / 20);
          more.hidden = page >= pages;
          ++page;
        } catch (error) {
          if (version !== routeVersion || error.name === "AbortError") return;
          state.textContent = t("loadFailed");
          more.textContent = t("retry");
          more.hidden = false;
        } finally { more.disabled = false; }
      }, "text-button");
      more.hidden = true;
      let started = inline.length >= count || row.id == null;
      replies.append(content, state, more);
      replies.addEventListener("toggle", () => {
        if (!replies.open || started) return;
        started = true;
        more.click();
      });
      card.append(replies);
    }
    list.append(card);
  }
  target.append(list);
}

function libraryRoute(tab = "continue", values = {}) {
  return "#library?" + new URLSearchParams({tab, ...values});
}
function libraryTabs(selected) {
  const nav = make("nav", "", "library-tabs"); nav.setAttribute("aria-label", t("navLibrary"));
  const groups = [
    [["continue", "continueWatching"], ["history", "history"], ["recent", "recentTitles"], ["links", "videoLinks"]],
    [["list", "accountList"], ["subscriptions", "subscriptions"], ["notifications", "notifications"], ["collections", "accountCollections"], ["saved-collections", "savedCollections"], ["account-history", "accountHistory"]],
    [["desktop", "desktopPlayer"], ["preferences", "preferences"]]
  ];
  for (const group of groups) {
    const section = make("div", "", "library-nav-group");
    for (const [key, label] of group) { const link = make("a", t(label), "filter-chip"); link.href = libraryRoute(key); if (selected === key) link.setAttribute("aria-current", "page"); section.append(link); }
    nav.append(section);
  }
  return nav;
}
async function renderLibrary(route, version, signal) {
  const params = new URLSearchParams(route.split("?")[1] || "");
  const tabs = ["continue", "history", "recent", "links", "list", "subscriptions", "notifications", "collections", "saved-collections", "collection", "account-history", "desktop", "preferences"];
  const tab = tabs.includes(params.get("tab")) ? params.get("tab") : "continue";
  libraryTab = tab; const render = ++libraryRenderVersion;
  const target = el("library-content"), content = make("div", "", "library-section"); content.id = "library-section";
  const restoreTabFocus = !!document.activeElement?.closest?.(".library-tabs");
  target.replaceChildren(libraryTabs(tab === "collection" ? "collections" : tab), content);
  const activeTab = target.querySelector('.library-tabs [aria-current="page"]');
  if (restoreTabFocus && activeTab) activeTab.focus({preventScroll: true});
  requestAnimationFrame(() => {
    const active = target.querySelector('.library-tabs [aria-current="page"]');
    if (active && currentView === "library") {
      const rail = active.closest('.library-nav-group');
      if (rail && rail.scrollWidth > rail.clientWidth) rail.scrollLeft = Math.max(0,active.offsetLeft - rail.offsetLeft - (rail.clientWidth-active.offsetWidth)/2);
    }
  });
  content.setAttribute("aria-busy", "true"); content.append(make("p", t("loading"), "note"));
  document.title = t("libraryTitle") + " · Mikai Web";
  try {
    if (["continue", "history", "recent"].includes(tab)) {
      const refreshed = await refreshHistory();
      if (version !== routeVersion || render !== libraryRenderVersion) return;
      if (tab === "history") {
        const requested = requestedHistoryPage();
        if (refreshed && lastHistoryPage !== requested) {
          location.replace(libraryRoute("history", {page:lastHistoryPage}));
          return;
        }
        if (!historyPages.has(requested)) throw new Error("loadFailed");
      } else if (tab === "continue") {
        const requested = requestedHistoryPage();
        if (refreshed && lastContinuePage !== requested) {
          location.replace(libraryRoute("continue", {page:lastContinuePage}));
          return;
        }
        if (!refreshed && !sharedHistoryReady) throw new Error("loadFailed");
      } else if (!refreshed && !sharedHistoryReady) {
        throw new Error("loadFailed");
      }
      renderHistoryLibrary(content, tab);
      if (!refreshed) content.prepend(make("p", t("loadFailed"), "note"));
    } else if (tab === "links") {
      const data = await request("url-history", {}, "GET", signal);
      if (version !== routeVersion) return;
      renderLinkHistory(content, rowsOf(data));
    } else if (tab === "desktop") {
      renderDesktopPlayer(content);
    } else if (tab === "preferences") {
      if (!desktopInfo) { try { desktopInfo = resultOf(await request("desktop", {}, "GET", signal)); } catch { /* Local preferences remain available. */ } }
      if (version === routeVersion) renderPreferences(content);
    } else {
      await renderAccountSection(content, tab, params, version, signal);
    }
  } catch (error) { if (version === routeVersion && error.name !== "AbortError") featureFailure(content, () => navigate(true), error); }
  finally { if (version === routeVersion) content.removeAttribute("aria-busy"); }
}
function renderHistoryLibrary(target, tab) {
  const number = requestedHistoryPage();
  const snapshot = tab === "history" ? historyPages.get(number)
    : tab === "continue" ? continuePages.get(number) : null;
  const items = tab === "continue"
    ? (snapshot ? snapshot.entries.flatMap(item => {
        const h = histories.get(item.ref) || item.history || {};
        const ep = h.current;
        const offset = Number(h.offsets?.[ep]);
        if (!ep || !Number.isFinite(offset) || offset < 30 || h.watched?.includes(ep)) return [];
        return [{...item, episode: ep, offset, duration: Number(h.durations?.[ep]) || 0,
          release: storage.read("mikai-release:" + item.ref) || ""}];
      }) : recentItems())
    : tab === "recent" ? sharedRecent : snapshot?.entries || [];
  const heading = make("div", "", "content-heading");
  const key = {continue:"continueWatching",history:"history",recent:"recentTitles"}[tab];
  heading.append(make("h2", t(key)), actionButton(t("syncNow"), event => runAction(event.currentTarget, async () => { if (!await refreshHistory()) throw new Error("loadFailed"); renderHistoryLibrary(target, tab); }, "synced"), "text-button"));
  const grid = make("div", "", "history-grid");
  for (const item of items) {
    const history = histories.get(item.ref) || item.history || {};
    const current = item.episode || history.current;
    const offset = Number(item.offset ?? history.offsets?.[current]) || 0;
    const duration = Number(item.duration ?? history.durations?.[current]) || 0;
    const meta = [current ? t("episode") + " " + current : "", offset >= 30 ? t("continueAt") + " " + clock(offset) : "", history.watched?.length ? history.watched.length + " " + t("watchedEpisodes") : ""].filter(Boolean).join(" · ");
    const row = make("article", "", "history-card"), card = animeCard({...item, title:item.title || item.ref}, {meta, compact:true});
    if (offset > 0 && duration > 0) { const progress = make("progress", "", "history-progress"); progress.max = duration; progress.value = offset; progress.setAttribute("aria-label", t("savedPosition") + " " + clock(offset)); card.querySelector(".recent-copy").append(progress); }
    const actions = make("div", "", "history-actions");
    if (current && tab !== "recent") {
      const watched = history.watched?.includes(current);
      actions.append(actionButton(t(watched ? "markUnwatched" : "markWatched"), event => runAction(event.currentTarget, async () => {
        await historyAction("watched", {ref:item.ref, episode:current, watched:!watched});
        if (currentView !== "library" || libraryTab !== tab || !target.isConnected) return;
        const clamped = tab === "history" ? lastHistoryPage : tab === "continue" ? lastContinuePage : requestedHistoryPage();
        if ((tab === "history" || tab === "continue") && clamped !== requestedHistoryPage())
          location.replace(libraryRoute(tab, {page:clamped}));
        renderHistoryLibrary(target, tab);
      }, "historyUpdated"), "text-button"));
    }
    const remove = actionButton(t(tab === "recent" ? "removeRecent" : "removeHistory"), event => confirmAction(event.currentTarget, async () => {
      await historyAction(tab === "recent" ? "recent.remove" : "remove-title", {ref:item.ref});
      if (currentView !== "library" || libraryTab !== tab || !target.isConnected) return;
      const clamped = tab === "history" ? lastHistoryPage : tab === "continue" ? lastContinuePage : requestedHistoryPage();
      if ((tab === "history" || tab === "continue") && clamped !== requestedHistoryPage())
        location.replace(libraryRoute(tab, {page:clamped}));
      renderHistoryLibrary(target, tab);
    }), "text-button subtle"); actions.append(remove); row.append(card, actions); grid.append(row);
  }
  target.replaceChildren(heading, make("p", t("historyPrivacy"), "note"), grid.children.length ? grid : emptyState("emptyHistory", "emptyHistoryNote", (() => {
    const link = make("a", t("navBrowse"), "button primary"); link.href = "#browse?"; return link;
  })()));
  if (snapshot) target.append(pageNavigation({pages:snapshot.pages}, number, page => libraryRoute(tab, {page}), 100000));
}
function renderLinkHistory(target, items) {
  const heading = make("div", "", "content-heading"); heading.append(make("h2", t("videoLinks")), actionButton(t("openLink"), openVideoLinkPanel, "primary"));
  const list = make("div", "", "link-history");
  for (const item of items) {
    const url = typeof item === "string" ? item : item.url;
    if (typeof url !== "string" || url.length > 4096) continue;
    const row = make("article", "", "link-history-row"), copy = make("div", "", "link-history-copy");
    let label = url; try { const parsed = new URL(url); label = decodeURIComponent(parsed.pathname.split("/").pop()) || parsed.hostname; } catch { /* Deep-link labels stay plain. */ }
    copy.append(make("h3", label), make("p", url, "note"));
    const actions = make("div", "", "actions");
    actions.append(actionButton(t("open"), () => {
      const parsed = parsePlaybackLink(url);
      if (parsed?.ref) {
        if (parsed.playback) pendingPlaybackLink = parsed;
        go("#title/" + encodeURIComponent(parsed.ref));
        return;
      }
      el("external-url").value = url; openVideoLinkPanel();
    }, "primary"));
    actions.append(actionButton(t("openOnDesktop"), event => runAction(event.currentTarget, () => desktopAction(titleFromLink(url) ? "title" : "media", titleFromLink(url) ? {ref:titleFromLink(url)} : {url}), "")));
    actions.append(actionButton(t("remove"), event => confirmAction(event.currentTarget, async () => {
      await request("url-history-action", {action:"remove",url}, "POST"); row.remove();
      if (!list.children.length) list.append(emptyState("emptyLinks", "emptyLinksNote"));
    }), "text-button"));
    row.append(copy, actions); list.append(row);
  }
  target.replaceChildren(heading, list.children.length ? list : emptyState("emptyLinks", "emptyLinksNote"));
}
async function accountAction(action, values = {}, payload = undefined) {
  return request("account-action", {action, ...values, ...(payload !== undefined ? {payload} : {})}, "POST");
}
async function renderAccountSection(target, tab, params, version, signal) {
  const section = tab === "account-history" ? "history" : tab === "collection" ? "collection-anime" : tab;
  const number = Math.max(1, Math.min(100, Number(params.get("page")) || 1));
  const query = {section, page:number, limit:24};
  for (const key of ["status", "sort", "order", "id"]) if (params.get(key)) query[key] = params.get(key);
  if (tab === "notifications") query.unread = params.get("unread") === "true" ? "true" : "false";
  let data;
  try { data = await request("account", query, "GET", signal); }
  catch (error) {
    if (version !== routeVersion || error.name === "AbortError") return;
    const state = emptyState("accountAccessFailed", "accountUnavailableNote", actionButton(t("desktopSettings"), event => runAction(event.currentTarget, () => desktopAction("settings"), "")));
    state.append(actionButton(t("retry"), () => navigate(true))); target.replaceChildren(state); return;
  }
  if (version !== routeVersion) return;
  const pageResult = resultOf(data);
  const pageMeta = pageResult && !Array.isArray(pageResult) ? {...data, ...pageResult} : data || {};
  const totalPages = Math.max(1, Math.min(100, Number(pageMeta.pages || pageMeta.pagination?.pages || pageMeta.total_pages || Math.ceil((Number(pageMeta.total) || 0) / 24)) || 1));
  if (number > totalPages) {
    location.replace(libraryRoute(tab, {...Object.fromEntries(params), page: totalPages}));
    return;
  }
  const label = {list:"accountList",subscriptions:"subscriptions",notifications:"notifications",collections:"accountCollections","saved-collections":"savedCollections","account-history":"accountHistory",collection:"collections"}[tab];
  const heading = make("div", "", "content-heading"); heading.append(make("h2", t(label)));
  const toolbar = make("div", "", "filter-row");
  if (tab === "list") {
    const choices = metadataOptions("listStatuses", ["planned","watching","completed","paused","dropped"]);
    const select = selectControl("status", choices, params.get("status") || "", true);
    select.setAttribute("aria-label", t("listStatus")); select.addEventListener("change", () => go(libraryRoute("list", {status:select.value})));
    toolbar.append(select);
  }
  if (tab === "notifications") {
    const checkbox = make("input"); checkbox.type = "checkbox"; checkbox.checked = params.get("unread") === "true";
    const label = make("label", "", "check"); label.append(checkbox, make("span", t("unreadOnly"))); toolbar.append(label);
    checkbox.addEventListener("change", () => go(libraryRoute("notifications", {unread:checkbox.checked})));
    toolbar.append(actionButton(t("markAllRead"), event => runAction(event.currentTarget, async () => {
      await accountAction("notifications.read", {}, {all:true});
      if (version === routeVersion && target.isConnected) navigate(true);
    }), "quiet"));
  }
  if (tab === "collections") heading.append(actionButton(t("newCollection"), () => openCollectionEditor(), "primary"));
  if (tab === "collection" && params.get("id")) {
    heading.append(actionButton(t("edit"), () => openCollectionEditor(params.get("id"))));
    heading.append(actionButton(t("reorderCollection"), () => openCollectionOrder(params.get("id"))));
  }
  const rows = rowsOf(data), grid = make("div", "", tab === "notifications" ? "notification-list" : "history-grid");
  for (const row of rows) {
    if (["collections", "saved-collections"].includes(tab)) {
      if(tab==="saved-collections"&&row.available===false){
        const unavailable=make("article","","collection-card");unavailable.append(make("h3",t("collectionUnavailable")),make("p",t("collectionUnavailableNote"),"note"),make("p",dateLabel(row.savedAt,true),"note"));grid.append(unavailable);continue;
      }
      const item = row.collection || row, card = make("article", "", "collection-card"), ref = item.id || item.ref;
      const title = make("a", rowTitle(item), "collection-title"); title.href = tab === "saved-collections" ? entityRoute("collection", String(ref), "anime") : libraryRoute("collection", {id:ref});
      card.append(title, make("p", textOf(item.description), "note"), make("p", [item.animeCount ?? item.anime_count ?? "", textOf(item.visibility)].filter(x => x !== "").join(" · "), "note"));
      if (tab === "collections") card.append(actionButton(t("edit"), () => openCollectionEditor(String(ref), item), "text-button"));
      grid.append(card);
    } else if (tab === "notifications") {
      const card = make("article", "", "notification-card"); card.dataset.unread = String(!(row.read || row.readAt || row.read_at || row.isRead));
      const title=textOf(row.title)||t(({newEpisode:"notificationEpisode",system:"notificationSystem",collectionComment:"notificationCollection",reply:"notificationReply",vote:"notificationVote",follow:"notificationFollow",badge_granted:"notificationBadge"})[row.type]||"notifications");
      const episode=row.newEpisode&&typeof row.newEpisode==="object"?row.newEpisode:{};
      const system=typeof row.system==="string"?row.system:row.system?.text||row.system?.message||row.system?.body;
      const fragments=[plainArticle(system||row.message||row.text||row.body||"")];
      const episodeList=value=>Array.isArray(value)?value.map(item=>textOf(item&&typeof item==="object"?item.number??item.episode:item)).filter(Boolean).join(", "):textOf(value);
      for(const [label,value]of [["episodes",episode.episodes],["hasUaDub",episode.voiceEpisodes??row.voiceEpisodes],["hasUaSubs",episode.subEpisodes??row.subEpisodes]]){const text=episodeList(value);if(text)fragments.push(t(label)+": "+text);}
      const team=textOf(episode.team?.name||episode.teamName||(typeof episode.team==="string"?episode.team:""));if(team)fragments.push(team);
      if(episode.waited===true||row.waited===true)fragments.push(t("notificationWaited"));
      card.append(make("h3",title),make("p",fragments.filter(Boolean).join(" · ")),make("p",dateLabel(row.createdAt||row.created_at,true),"note"));
      const anime=row.anime||episode.anime,animeRef=referenceOf(anime)||row.animeRef||row.target?.type==="anime"&&String(row.target.id);
      if(validRef(animeRef)){const link=make("a",rowTitle(anime)||t("open"),"text-button");link.href="#title/"+encodeURIComponent(animeRef);card.append(link);}
      if(row.entityType==="collection"&&validRef(String(row.entityId||""))){const link=make("a",t("open"),"text-button");link.href=entityRoute("collection",String(row.entityId),"comments");card.append(link);}
      if (card.dataset.unread === "true" && Number.isInteger(Number(row.id))) {
        const markRead = actionButton(t("markRead"), () => runAction(markRead, async () => {
          await accountAction("notifications.read", {}, {ids:[Number(row.id)]});
          card.dataset.unread = "false";
          markRead.remove();
          if (version === routeVersion && target.isConnected && query.unread === "true") {
            card.remove();
            if (!grid.children.length && number > 1)
              go(libraryRoute("notifications", {unread:true, page:number - 1}));
            else navigate(true);
          }
        }), "text-button");
        card.append(markRead);
      }
      grid.append(card);
    } else {
      const anime = animeOf(row.anime || row.title?.ref && row.title || row);
      if (!validRef(anime.ref)) continue;
      const card = make("article", "", "history-card");
      card.append(animeCard(anime, {compact:true, meta:[row.status ? enumLabel("status",row.status) : "", row.episodes ? row.episodes + " " + t("watchedEpisodes") : "", row.score ? "★ " + row.score : ""].filter(Boolean).join(" · ")}));
      const actions = make("div", "", "history-actions");
      if (tab === "list") {
        actions.append(actionButton(t("edit"), () => openListEditor(anime.ref, row), "text-button"));
        actions.append(actionButton(t("addToCollection"), () => openCollectionPicker(anime.ref), "text-button"));
      } else if (tab === "subscriptions") actions.append(actionButton(t("edit"), () => openSubscriptionEditor(anime.ref, row), "text-button"));
      else if (tab === "collection") actions.append(actionButton(t("remove"), event => confirmAction(event.currentTarget, async () => {
        await accountAction("collection.remove", {id:params.get("id"),ref:anime.ref});
        if (version !== routeVersion || !target.isConnected) return;
        card.remove();
        if (!grid.children.length && number > 1) {
          go(libraryRoute(tab, {...Object.fromEntries(params),page:number-1}));
        } else {
          navigate(true);
        }
      }), "text-button"));
      card.append(actions); grid.append(card);
    }
  }
  target.replaceChildren(heading, toolbar, grid.children.length ? grid : emptyState(), pageNavigation(data, number, page => libraryRoute(tab, {...Object.fromEntries(params),page})));
}
async function openListEditor(ref, provided = null) {
  const dialog = openDialog(t("listEntry"), body => body.append(make("p", t("loading"), "note")));
  const body = dialog.querySelector(".dialog-body");
  let entry = provided;
  if (!entry) {
    try {
      entry = resultOf(await request("account", {section:"entry",ref}));
    } catch (error) {
      if (error.status !== 404) { editorLoadFailed(dialog, error, () => openListEditor(ref)); return; }
    }
  }
  entry = entry?.entry || entry || {};
  const existing = typeof entry.status === "string";
  if (!dialog.isConnected) return;
  const form = make("form", "", "editor-form"), grid = make("div", "", "filter-grid");
  const status = selectControl("status", metadataOptions("listStatuses", ["planned","watching","completed","paused","dropped"]), entry.status || "planned");
  const episodes = textInput("episodes", String(Number(entry.episodes) || 0), "number"); episodes.min = "0"; episodes.max = "100000"; episodes.step = "1"; episodes.inputMode = "numeric";
  const scores = [{value:"",label:t("unscored")}, ...Array.from({length:20}, (_,index) => ({value:String((index+1)/2),label:String((index+1)/2)}))];
  const score = selectControl("score", scores, entry.score == null ? "" : String(entry.score));
  grid.append(field(t("listStatus"), status), field(t("episodesSeen"), episodes), field(t("score"), score));
  const note = make("textarea"); note.name = "note"; note.maxLength = 10000; note.rows = 4; note.value = textOf(entry.note);
  const actions = make("div", "", "actions"), save = make("button", t("save"), "primary"); save.type = "submit";
  actions.append(save, actionButton(t("subscribe"), () => openSubscriptionEditor(ref)), actionButton(t("addToCollection"), () => openCollectionPicker(ref)));
  const extra = make("details", "", "editor-advanced"); extra.append(make("summary", t("overview")));
  const dates = make("div", "", "filter-grid");
  const started = textInput("startedAt", textOf(entry.startedAt).slice(0,10), "date"), finished = textInput("finishedAt", textOf(entry.finishedAt).slice(0,10), "date");
  const rewatches = textInput("rewatches", String(Number(entry.rewatches) || 0), "number"); rewatches.min="0"; rewatches.max="100000"; rewatches.step="1";
  dates.append(field(t("startedAt"),started),field(t("finishedAt"),finished),field(t("rewatches"),rewatches));
  const draft = () => ({
    status:status.value, episodes:Number(episodes.value),
    score:score.value === "" ? null : Number(score.value), note:note.value,
    startedAt:started.value, finishedAt:finished.value, rewatches:Number(rewatches.value)
  });
  const saved = draft();
  const more = make("div", "", "actions");
  const rewatchState = make("p", "", "note");
  rewatchState.setAttribute("role", "status");
  let rewatchMutated = false;
  const rewatch = actionButton("", event => runAction(event.currentTarget, async () => {
    save.disabled = true;
    episodes.disabled = true;
    try {
      const action = entry.rewatching === true ? "rewatch.cancel" : "rewatch.start";
      const response = resultOf(await accountAction(action, {ref}));
      let next = response?.entry || response?.result || response;
      if (typeof next?.rewatching !== "boolean" || !Number.isInteger(next.episodes)) {
        const verified = resultOf(await request("account", {section:"entry",ref}));
        next = verified?.entry || verified;
        if (typeof next?.rewatching !== "boolean" || !Number.isInteger(next.episodes))
          throw new Error("apiShape");
      }
      rewatchMutated = true;
      if (!dialog.open || !dialog.isConnected) {
        if (currentView === "library") navigate(true);
        return;
      }
      const was = draft();
      entry = {...entry,...next};
      episodes.value = String(entry.episodes);
      saved.episodes = entry.episodes;
      if (typeof next.status === "string") {
        if (was.status === saved.status) status.value = next.status;
        saved.status = next.status;
      }
      if (Number.isInteger(next.rewatches)) {
        if (was.rewatches === saved.rewatches) rewatches.value = String(next.rewatches);
        saved.rewatches = next.rewatches;
      }
      paintRewatch();
    } finally { save.disabled = false; episodes.disabled = false; }
  }), "text-button");
  function paintRewatch() {
    const active = entry.rewatching === true;
    rewatch.hidden = !active && entry.status !== "completed";
    rewatch.textContent = t(active ? "clearRewatch" : "rewatch");
    rewatchState.textContent = active ? t("rewatchInProgress") : "";
    rewatchState.hidden = !active;
  }
  paintRewatch();
  more.append(rewatch, rewatchState);
  if (existing) {
    more.append(actionButton(t("deleteListEntry"), event => confirmAction(event.currentTarget, async () => {
      await accountAction("list.delete", {ref}); dialog.close(); if (currentView === "library") navigate(true);
    }), "text-button danger"));
  }
  extra.append(dates);
  if (saved.startedAt || saved.finishedAt) extra.append(make("p", t("savedWatchDateNote"), "note"));
  extra.append(more); form.append(grid, field(t("notes"), note), actions, extra);
  dialog.addEventListener("close", () => {
    if (rewatchMutated && currentView === "library" && libraryTab === "list") {
      rewatchMutated = false;
      navigate(true);
    }
  });
  form.addEventListener("submit", event => { event.preventDefault(); runAction(save, async () => {
    const values = draft();
    const payload = Object.fromEntries(Object.entries(values).filter(([key,value]) => {
      if ((key === "startedAt" || key === "finishedAt") && !value) return false;
      return existing ? value !== saved[key] : key !== "rewatches" || value !== 0;
    }));
    if (Object.keys(payload).length) await accountAction("list.put", {ref}, payload);
    const shouldRefresh = currentView === "library" && (Object.keys(payload).length || rewatchMutated);
    rewatchMutated = false;
    dialog.close(); if (shouldRefresh) navigate(true);
  }, ""); }); body.replaceChildren(form);
}
Object.assign(en, {
  subscriptionUseList:"Use list settings",
  subscriptionInheritedOn:"List settings currently enable notifications for this title.",
  subscriptionInheritedOff:"List settings currently disable notifications for this title.",
  subscriptionTeamLimit:"Enter up to 50 team keys.",
  scheduleKyivTime:"Times shown in Kyiv time.",
  playerSourceFailed:"This episode’s release is no longer available for PC handoff.",
  updateSourceUnavailable:"The advertised release, episode, or provider is unavailable. The available choices are listed below.",
  updateSourceProvider:"Provider from this update:",
  playerProviderScope:"Episodes available on {provider}",
  revealCommentSpoiler:"Reveal spoiler",
  hideCommentSpoiler:"Hide spoiler",
  rewatchInProgress:"Rewatch in progress",
  mainNavLabel:"Main navigation",
  cataloguePagesLabel:"Catalogue pages",
  episodeSelectionLabel:"Episode selection",
  activePlayerLabel:"Active player",
  savedWatchDateNote:"Enter a new value to change a saved date. Leaving it blank keeps the current date."
});
Object.assign(uk, {
  subscriptionUseList:"Використовувати налаштування списку",
  subscriptionInheritedOn:"Налаштування списку наразі вмикають сповіщення для цього тайтлу.",
  subscriptionInheritedOff:"Налаштування списку наразі вимикають сповіщення для цього тайтлу.",
  subscriptionTeamLimit:"Введіть до 50 ключів команд.",
  scheduleKyivTime:"Розклад за київським часом.",
  playerSourceFailed:"Реліз цієї серії більше недоступний для відтворення на ПК.",
  updateSourceUnavailable:"Зазначений реліз, серія або джерело недоступні. Доступні варіанти наведено нижче.",
  updateSourceProvider:"Джерело з цього оновлення:",
  playerProviderScope:"Серії, доступні на {provider}",
  revealCommentSpoiler:"Показати спойлер",
  hideCommentSpoiler:"Приховати спойлер",
  mainNavLabel:"Основна навігація",
  cataloguePagesLabel:"Сторінки каталогу",
  episodeSelectionLabel:"Вибір серії",
  activePlayerLabel:"Активний плеєр",
  rewatchInProgress:"Триває повторний перегляд",
  savedWatchDateNote:"Щоб змінити збережену дату, введіть нову. Порожнє поле залишає поточну дату."
});

async function openSubscriptionEditor(ref, provided = null) {
  const dialog = openDialog(t("subscriptions"), body => body.append(make("p", t("loading"), "note")));
  let value = provided || {};
  if(!provided){try{value=resultOf(await request("account",{section:"subscription",ref}))||{};}catch(error){
    if(error.status!==404){editorLoadFailed(dialog,error,()=>openSubscriptionEditor(ref));return;}
  }}
  const inherited = value.fromList === true || (value.subscription === null && !value.kind);
  const subscribed = value.subscribed === true;
  value = value.subscription || value;
  if (!dialog.isConnected) return;
  const kinds = ["all","voice","sub","none"];
  const choices = inherited ? [{value:"inherit",label:t("subscriptionUseList")}, ...kinds] : kinds;
  const form = make("form", "", "editor-form"), kind = selectControl("kind", choices, inherited ? "inherit" : (value.kind || "all"));
  const teams = textInput("teams", Array.isArray(value.teams) ? value.teams.join(", ") : "");
  const teamKeys = () => [...new Set(teams.value.split(",").map(x=>x.trim()).filter(Boolean))];
  const allTeams = make("input"); allTeams.type = "checkbox"; allTeams.checked = value.allTeams !== false;
  const all = make("label", "", "check"); all.append(allTeams, make("span", t("all") + " · " + t("teams")));
  function syncTeamControls() {
    allTeams.disabled = kind.value === "inherit";
    teams.disabled = allTeams.disabled || allTeams.checked;
    teams.setCustomValidity(!teams.disabled && teamKeys().length > 50 ? t("subscriptionTeamLimit") : "");
  }
  for (const control of [kind, allTeams, teams]) control.addEventListener("input", syncTeamControls);
  syncTeamControls();
  const save = make("button", t("save"), "primary"); save.type = "submit";
  if (inherited) form.append(make("p", t(subscribed ? "subscriptionInheritedOn" : "subscriptionInheritedOff"), "note"));
  form.append(field(t("release"),kind),all,field(t("teams"),teams),save,
    actionButton(t("unsubscribe"), event => confirmAction(event.currentTarget, async () => {
      await accountAction("subscription.put", {ref}, {kind:"none", allTeams:true, teams:[]});
      dialog.close(); if (currentView === "library") navigate(true);
    }), "text-button danger"),
    actionButton(t("subscriptionUseList"), event => runAction(event.currentTarget, async () => {
      await accountAction("subscription.delete", {ref});
      dialog.close(); if (currentView === "library") navigate(true);
    }), "text-button"));
  form.addEventListener("submit", event => { event.preventDefault(); runAction(save, async () => {
    if (kind.value === "inherit") { dialog.close(); return; }
    syncTeamControls();
    if (!form.reportValidity()) return;
    await accountAction("subscription.put", {ref}, {kind:kind.value,allTeams:allTeams.checked,teams:allTeams.checked ? [] : teamKeys()});
    dialog.close(); if (currentView === "library") navigate(true);
  }, "subscriptionSaved"); }); dialog.querySelector(".dialog-body").replaceChildren(form);
}
async function openCollectionEditor(id = "", provided = null, initialAnime = "") {
  const dialog = openDialog(t(id ? "edit" : "newCollection"), body => body.append(make("p", t("loading"), "note")));
  let value = provided || {};
  if (id && !provided) { try { value = resultOf(await request("account",{section:"collection",id})) || {}; } catch { dialog.querySelector(".dialog-body").textContent=t("loadFailed"); return; } }
  if (!dialog.isConnected) return;
  const form = make("form", "", "editor-form"), name = textInput("name", value.name || value.title || ""); name.required=true; name.maxLength=80;
  const description = make("textarea"); description.rows=4; description.maxLength=500; description.value=textOf(value.description);
  const visibility = selectControl("visibility",[{value:"private",label:t("private")},{value:"friends",label:locale==="uk"?"Для друзів":"Friends"},{value:"public",label:t("public")}],value.visibility||"private");
  const advanced = make("details","","editor-advanced"); advanced.append(make("summary",t("moreOptions")));
  const icon = textInput("icon",textOf(value.icon)); icon.maxLength=80;
  const icons = metadataOptions("collectionIcons",[]);
  if (icons.length) { const choices=make("datalist"); choices.id="collection-icons"; for(const name of icons)choices.append(processingOption(String(name),String(name))); icon.setAttribute("list",choices.id);advanced.append(choices); }
  const linkEnabled=make("input"),spoiler=make("input"); linkEnabled.type=spoiler.type="checkbox";linkEnabled.name="linkEnabled";spoiler.name="spoiler";linkEnabled.checked=value.linkEnabled===true;spoiler.checked=value.spoiler===true;
  const linkLabel=make("label","","check"),spoilerLabel=make("label","","check");linkLabel.append(linkEnabled,make("span",t("collectionLink")));spoilerLabel.append(spoiler,make("span",t("collectionSpoiler")));
  advanced.append(field(t("collectionIcon"),icon),linkLabel,spoilerLabel);
  const save=make("button",t(id?"save":"create"),"primary"); save.type="submit";
  form.append(field(t("collectionTitle"),name),field(t("description"),description),field(t("privacy"),visibility),advanced,save);
  if (id) form.append(actionButton(t("deleteCollection"),event=>confirmAction(event.currentTarget,async()=>{await accountAction("collection.delete",{id});dialog.close();go(libraryRoute("collections"));}),"text-button danger"));
  form.addEventListener("submit",event=>{event.preventDefault();runAction(save,async()=>{
    const trimmedIcon = icon.value.trim();
    await accountAction(id?"collection.update":"collection.create",id?{id}:{},{name:name.value.trim(),description:description.value,visibility:visibility.value,
      ...(id || trimmedIcon ? {icon: trimmedIcon} : {}),...(!id && initialAnime ? {anime:initialAnime} : {}),
      linkEnabled:linkEnabled.checked,spoiler:spoiler.checked});
    dialog.close();if(currentView==="library")navigate(true);
  },"collectionUpdated");});dialog.querySelector(".dialog-body").replaceChildren(form);
}
async function openCollectionPicker(ref) {
  const dialog = openDialog(t("addToCollection"), body => body.append(make("p", t("loading"), "note")));
  const body = dialog.querySelector(".dialog-body"), choices = make("div");
  const state = make("p", "", "note");
  state.setAttribute("role", "status");
  let page = 1;
  const load = actionButton(t("loadMore"), async () => {
    load.disabled = true;
    state.textContent = t("loading");
    try {
      const data = await request("account", {section:"collections", page, limit:60});
      if (!dialog.isConnected || !dialog.open) return;
      const rows = rowsOf(data);
      for (const row of rows) {
        const item = row.collection || row;
        choices.append(actionButton(rowTitle(item), event => runAction(event.currentTarget, async () => {
          await accountAction("collection.add", {id:String(item.id || item.ref), ref}, {});
          dialog.close();
        }, "collectionUpdated"), "collection-option"));
      }
      if (page === 1 && !rows.length) {
        choices.append(make("p", t("noCollections")), actionButton(t("newCollection"), () => {
          dialog.close(); openCollectionEditor("", null, ref);
        }, "primary"));
      }
      state.textContent = "";
      load.textContent = t("loadMore");
      load.hidden = page >= (Number(data.pages ?? resultOf(data)?.pages) || 1);
      ++page;
    } catch {
      state.textContent = t("accountAccessFailed");
      load.textContent = t("retry");
      load.hidden = false;
    } finally { load.disabled = false; }
  }, "text-button");
  body.replaceChildren(choices, state, load);
  load.click();
}

async function collectionOrder(id) {
  const rows=[]; let pages=1;
  for(let page=1;page<=pages;page++) {
    const data=await request("account",{section:"collection-anime",id,page,limit:60,sort:"position",order:"asc"});
    const result=resultOf(data), batch=rowsOf(data);
    pages=Math.max(1,Number(data.pages||result?.pages||result?.pagination?.pages||Math.ceil(Number(result?.total||data.total||batch.length)/60))||1);
    if(pages>9 || Number(result?.total||data.total)>500)throw new Error("collectionTooLarge");
    for(const row of batch) {
      const anime=animeOf(row), numeric=Number((row.anime||row).ids?.mikai??(row.anime||row).id);
      if(!Number.isSafeInteger(numeric)||numeric<1)throw new Error("apiShape");
      rows.push({id:numeric,anime});
    }
    if(rows.length>500)throw new Error("collectionTooLarge");
  }
  if(new Set(rows.map(row=>row.id)).size!==rows.length)throw new Error("apiShape");
  return rows;
}
async function openCollectionOrder(id) {
  const dialog=openDialog(t("reorderCollection"),body=>body.append(make("p",t("loading"),"note"))),body=dialog.querySelector(".dialog-body");
  try {
    const rows=await collectionOrder(id); if(!dialog.isConnected)return;
    if(!rows.length){body.replaceChildren(emptyState());return;}
    const original=rows.map(row=>row.id), list=make("div","","link-history"),state=make("p","","note");state.setAttribute("role","status");
    let pending = false;
    const save=actionButton(t("save"), async event => {
      await runAction(event.currentTarget, async () => {
        pending = true;
        const order = rows.map(row=>row.id);
        draw();
        try {
          const current = await collectionOrder(id);
          if (current.length !== original.length || current.some((row, index) => row.id !== original[index]))
            throw new Error("collectionChanged");
          if (!dialog.open || !dialog.isConnected) return;
          await accountAction("collection.reorder", {id}, {animeIds:order});
          dialog.close();
          if (currentView === "library") navigate(true);
        } finally { pending = false; }
      });
      if (dialog.open && dialog.isConnected) draw();
    }, "primary");
    const draw=(focusIndex=-1,focusDirection="")=>{
      list.replaceChildren(...rows.map((row,index)=>{
        const item=make("div","","link-history-row"),title=make("span",(index+1)+". "+rowTitle(row.anime),"link-history-copy"),actions=make("div","","actions");
        for(const [direction,delta] of [["moveUp",-1],["moveDown",1]]) {
          const button=actionButton(t(direction),()=>{const next=index+delta;[rows[index],rows[next]]=[rows[next],rows[index]];draw(next,direction);state.textContent=rowTitle(row.anime)+" · "+(next+1)+" / "+rows.length;},"quiet");
          button.dataset.direction=direction;button.disabled=pending||index+delta<0||index+delta>=rows.length;
          button.setAttribute("aria-label",t(direction)+" · "+rowTitle(row.anime));actions.append(button);
        }
        item.append(title,actions);return item;
      }));
      if(focusIndex>=0) {
        const target=list.children[focusIndex],button=target?.querySelector('[data-direction="'+focusDirection+'"]');
        (button&&!button.disabled?button:target?.querySelector('button:not([disabled])'))?.focus({preventScroll:true});
      }
      save.disabled=pending||rows.every((row,index)=>row.id===original[index]);
    };
    draw();body.replaceChildren(make("p",t("reorderNote"),"note"),list,state,save);
  }catch(error){if(dialog.isConnected)body.replaceChildren(make("p",t(localizedErrorKey(error.message)||"loadFailed"),"note"));}
}

Object.assign(en, {desktopPlayer:"Desktop player",controlDesktop:"Control playback on your PC",desktopIdle:"No video is open on the PC.",
  desktopIdleNote:"Open a title on your PC to control it from this screen.",desktopShow:"Show PC window",desktopCompare:"Compare on PC",desktopClip:"Export clip on PC",desktopSubtitles:"Subtitles on PC",desktopCast:"Cast from PC",desktopInformation:"Media information on PC",desktopSourceChanged:"The PC switched to another video. Refreshing controls…"});
Object.assign(uk, {desktopPlayer:"Плеєр на ПК",controlDesktop:"Керуйте відтворенням на вашому ПК",desktopIdle:"На ПК не відкрито відео.",
  desktopIdleNote:"Відкрийте тайтл на ПК, щоб керувати ним із цього екрана.",desktopShow:"Показати вікно ПК",desktopCompare:"Порівняння на ПК",desktopClip:"Експорт кліпу на ПК",desktopSubtitles:"Субтитри на ПК",desktopCast:"Трансляція з ПК",desktopInformation:"Відомості про медіа на ПК",desktopSourceChanged:"На ПК відкрилося інше відео. Оновлюємо керування…"});
Object.assign(en, {minimizePlayer:"Minimize player",expandPlayer:"Expand player",builtAt:"Built",titleLanguage:"Title language",followDesktop:"Use PC preference",originalTitle:"Original title"});
Object.assign(uk, {minimizePlayer:"Згорнути плеєр",expandPlayer:"Розгорнути плеєр",builtAt:"Зібрано",titleLanguage:"Мова назв",followDesktop:"Як на ПК",originalTitle:"Оригінальна назва"});
Object.assign(en,{moreOptions:"More options",startedAt:"Started on",finishedAt:"Finished on",rewatches:"Completed rewatches",collectionIcon:"Collection icon",collectionLink:"Allow access by shared link",collectionSpoiler:"Contains spoilers",reorderCollection:"Reorder titles",moveUp:"Move up",moveDown:"Move down",reorderNote:"Arrange the complete collection, then save your order.",collectionTooLarge:"Mikai Web can reorder collections of up to 500 titles.",collectionChanged:"The collection changed on another device. Reopen the order editor before saving."});
Object.assign(uk,{moreOptions:"Інші параметри",startedAt:"Початок перегляду",finishedAt:"Завершення перегляду",rewatches:"Завершених повторних переглядів",collectionIcon:"Значок колекції",collectionLink:"Дозволити доступ за посиланням",collectionSpoiler:"Містить спойлери",reorderCollection:"Упорядкувати тайтли",moveUp:"Вище",moveDown:"Нижче",reorderNote:"Упорядкуйте всю колекцію, а потім збережіть порядок.",collectionTooLarge:"Mikai Web підтримує впорядкування колекцій до 500 тайтлів.",collectionChanged:"Колекцію змінено на іншому пристрої. Перед збереженням знову відкрийте редактор порядку."});
Object.assign(en,{collectionUnavailable:"Collection unavailable",collectionUnavailableNote:"This saved collection is private or no longer available.",notificationEpisode:"New episodes",notificationSystem:"Mikai update",notificationCollection:"Collection discussion",notificationReply:"New reply",notificationVote:"New reaction",notificationFollow:"New follower",notificationBadge:"New badge",notificationWaited:"The other requested format has not arrived yet"});
Object.assign(uk,{collectionUnavailable:"Колекція недоступна",collectionUnavailableNote:"Ця збережена колекція стала приватною або більше не доступна.",notificationEpisode:"Нові серії",notificationSystem:"Повідомлення Mikai",notificationCollection:"Обговорення колекції",notificationReply:"Нова відповідь",notificationVote:"Нова реакція",notificationFollow:"Новий підписник",notificationBadge:"Новий значок",notificationWaited:"Інший запитаний формат ще не з’явився"});
Object.assign(en,{rateLimited:"Mikai is receiving too many requests. Wait a moment, then try again."});
Object.assign(uk,{rateLimited:"До Mikai надходить забагато запитів. Зачекайте трохи й спробуйте знову."});
function editorLoadFailed(dialog,error,retry){
  if(!dialog.isConnected)return;
  dialog.querySelector(".dialog-body").replaceChildren(make("p",t(localizedErrorKey(error.message)||"loadFailed"),"note"),
    actionButton(t("retry"),()=>{dialog.close();retry();}));
}
let remoteSnapshot = null;
let remotePollTimer = 0;
let remoteCommandPending = false;
let remoteScrubbing = false;
let externalSubtitleCues = [];
let externalSubtitleTrack = null;
let screenWakeLock = null;
let screenWakePending = false;
let screenWakeVersion = 0;

function openVideoLinkPanel() {
  const panel = el("external"); panel.open = true;
  tvRemote?.syncLayers();
  el("main").removeAttribute("data-theater");
  panel.scrollIntoView({block:"start",behavior:!tvMode&&motionAllowed()?"smooth":"auto"});
  el("external-url").focus({preventScroll:true});
}
function motionAllowed() { return storage.read("mikai-web-motion") !== "reduced" && !window.matchMedia("(prefers-reduced-motion: reduce)").matches; }
function setPlayerSize(compact, reveal = false) {
  const dock = el("watch-dock"), button = el("player-minimize");
  if (!dock) return;
  dock.dataset.playerSize = compact ? "compact" : "full";
  document.body.dataset.playerCompact = String(compact);
  if (button) {
    const key = compact ? "expandPlayer" : "minimizePlayer";
    button.title = t(key); button.setAttribute("aria-label",t(key));
    button.removeAttribute("aria-pressed");
    button.setAttribute("aria-expanded",String(!compact));
    const label = button.querySelector("[data-text]"); if (label) { label.dataset.text = key; label.textContent = t(key); }
    button.querySelector("use")?.setAttribute("href",compact ? "#icon-expand" : "#icon-minimize");
  }
  if (compact) {
    leavePlayerImmersive();
    el("main").removeAttribute("data-theater"); el("player-focus")?.setAttribute("aria-pressed","false");
    if (el("player-more")) el("player-more").open = false;
  } else if (reveal) dock.scrollIntoView({block:"start",behavior:motionAllowed()?"smooth":"auto"});
}
function applyTheme() {
  const selected = storage.read("mikai-web-theme") || desktopInfo?.defaults?.theme || "system";
  document.documentElement.dataset.theme = ["dark","light"].includes(String(selected).toLowerCase()) ? String(selected).toLowerCase() : "system";
  document.documentElement.dataset.motion = storage.read("mikai-web-motion") === "reduced" ? "reduced" : "system";
}
function renderPreferences(target) {
  const theme = selectControl("theme",[{value:"system",label:t("themeSystem")},{value:"dark",label:t("themeDark")},{value:"light",label:t("themeLight")}],storage.read("mikai-web-theme")||"system");
  theme.addEventListener("change",()=>{storage.write("mikai-web-theme",theme.value);applyTheme();});
  const language = selectControl("language",[{value:"uk",label:"Українська"},{value:"en",label:"English"}],locale);
  language.addEventListener("change",()=>{locale=language.value;storage.write("mikai-web-language",locale);applyLocale();renderPreferences(target);});
  const titles = selectControl("titleLanguage",[{value:"",label:t("followDesktop")},{value:"ua",label:"Українська"},{value:"en",label:"English"},{value:"original",label:t("originalTitle")}],storage.read("mikai-web-title-language")||"");
  titles.addEventListener("change", () => {
    storage.write("mikai-web-title-language", titles.value);
    if (playing) {
      el("now-playing").textContent = playbackLabel();
      updatePlayerSourceCaption();
      updatePlayerLink();
    }
  });
  const motion=make("input");motion.type="checkbox";motion.checked=storage.read("mikai-web-motion")==="reduced";
  motion.addEventListener("change",()=>{storage.write("mikai-web-motion",motion.checked?"reduced":"system");applyTheme();});
  const motionLabel=make("label","","check");motionLabel.append(motion,make("span",t("reduceMotion")));
  const appearance=make("div","","filter-grid");appearance.append(field(t("theme"),theme),field(t("language"),language),field(t("titleLanguage"),titles),motionLabel);
  const native=make("div","","native-tools");native.append(make("p",t("nativeToolsNote"),"note"));
  const actions=make("div","","actions");
  for(const [label,section] of [["desktopSettings","customization/general"],["manageModels","processing"],["manageComponents","components"]]) actions.append(actionButton(t(label),event=>runAction(event.currentTarget,()=>desktopAction("settings",{section}),"")));
  actions.append(actionButton(t("usePcSettings"),event=>runAction(event.currentTarget,async()=>{
    if (await loadCapabilities(true)) showToast(t("pcSettingsApplied"));
  },"")));native.append(actions);
  const version=desktopInfo?.build&&typeof desktopInfo.build==="object"?[desktopInfo.build.version,desktopInfo.build.revision].filter(Boolean).join(" · "):textOf(desktopInfo?.build);
  const about=detailRows([[t("build"),version||t("unavailable")],[t("builtAt"),dateLabel(desktopInfo?.build?.stamp,true)],[t("processingBackend"),textOf(desktopInfo?.player?.processing?.backend)],[t("accountList"),desktopInfo?.accountAvailable?t("accountConnected"):t("accountUnavailable")]]);
  target.replaceChildren(sectionBlock(t("appearance"),appearance),sectionBlock(t("desktopSettings"),native),sectionBlock(t("aboutConnection"),about));
  const translit=make("details","","content-section translit-panel");translit.append(make("summary",t("transliterate")));
  const form=make("form","","editor-form"),text=make("textarea");text.maxLength=2000;text.rows=4;text.required=true;
  const system=selectControl("system",[],"",true),translitLanguage=selectControl("lang",[{value:"ja",label:"日本語 / Japanese"},{value:"zh",label:"中文 / Chinese"},{value:"ko",label:"한국어 / Korean"},{value:"en",label:"English"}],"ja"),result=make("output","","translit-result");result.setAttribute("aria-live","polite");
  const submit=make("button",t("transliterate"),"primary");submit.type="submit";
  form.append(make("p",t("transliterateNote"),"note"),field(t("textToConvert"),text),field(t("language"),translitLanguage),field(t("system"),system),submit,result);translit.append(form);
  let loaded=false,translitSystems=[];
  const updateTranslitSystems=()=>{
    const lang=translitLanguage.value;
    const match=translitSystems.find(row=>String(row?.lang||row?.language||row?.code||"").toLowerCase()===lang.toLowerCase());
    const opts=Array.isArray(match?.systems)?match.systems:translitSystems.filter(row=>!row?.lang&&!row?.language||String(row?.lang||row?.language).toLowerCase()===lang.toLowerCase());
    const mapped=opts.map(opt=>typeof opt==="string"?{value:opt,label:opt}:{value:String(opt?.id||opt?.value||opt?.slug||opt?.key||opt?.code||opt?.name||""),label:String(opt?.label||opt?.name||opt?.title||opt?.id||"")}).filter(o=>o.value);
    system.replaceChildren(...selectControl("system",mapped,"",true).children);
  };
  translitLanguage.addEventListener("change",updateTranslitSystems);
  translit.addEventListener("toggle",async()=>{if(!translit.open||loaded)return;loaded=true;try{const data=resultOf(await request("translit-systems"));translitSystems=Array.isArray(data)?data:rowsOf(data);updateTranslitSystems();}catch{loaded=false;}});
  form.addEventListener("submit",event=>{event.preventDefault();runAction(submit,async()=>{const data=resultOf(await request("transliterate",{text:text.value,lang:translitLanguage.value,system:system.value}));result.textContent=textOf(data?.text||data?.result||data?.transliterated||data);},"");});target.append(translit);
}
function remoteCommand(command,value=undefined){
  if(!remoteSnapshot?.sourceToken)return Promise.resolve(false);
  const token=remoteSnapshot.sourceToken;
  if(remoteCommandPending){
    // Preserve FIFO order across distinct actions; coalesce only redundant
    // consecutive changes to the same continuous control (#535).
    const continuous=["volume","seek","rate"].includes(command);
    const tail=queuedRemoteCommands[queuedRemoteCommands.length-1];
    if(continuous&&tail&&tail.token===token&&tail.command===command){
      tail.value=value;
    }else{
      queuedRemoteCommands.push({token,command,value});
    }
    return Promise.resolve(true);
  }
  remoteCommandPending=true;
  return request("desktop-action",{action:"player",sourceToken:token,command,...(value!==undefined?{value}:{})},"POST")
    .then(()=>refreshDesktopPlayer()).catch(error=>{showToast(t(localizedErrorKey(error.message)||"desktopActionFailed"),true);return refreshDesktopPlayer();})
    .finally(()=>{
      remoteCommandPending=false;
      while(queuedRemoteCommands.length){
        const next=queuedRemoteCommands.shift();
        if(remoteSnapshot?.sourceToken===next.token){
          remoteCommand(next.command,next.value);
          break;
        }
      }
    });
}
async function refreshDesktopPlayer(){
  if((!(currentView==="library"&&libraryTab==="desktop")&&!playerPanelIsOpen("desktop"))||document.hidden)return;
  const version=++desktopRefreshVersion;
  try{
    const fresh=resultOf(await request("desktop"));
    if(version!==desktopRefreshVersion)return;
    desktopInfo=fresh;remoteSnapshot=desktopInfo.player||null;paintDesktopPlayer();
  }catch{
    if(version!==desktopRefreshVersion)return;
    const node=el("desktop-remote-status");if(node)node.textContent=t("offline");
  }
  if(version!==desktopRefreshVersion)return;
  clearTimeout(remotePollTimer);remotePollTimer=setTimeout(refreshDesktopPlayer,2000);
}
function renderDesktopPlayer(target){
  if(playerPanelIsOpen("desktop")&&target!==el("player-desktop-content")){
    target.replaceChildren(actionButton(t("playerControlsInside"),()=>openPlayerPanel("desktop"),"text-button"));
    target=el("player-desktop-content");
  }
  const existing=el("desktop-player-panel");
  if(existing){if(existing.parentElement!==target)target.replaceChildren(existing);refreshDesktopPlayer();return;}
  const panel=make("section","","desktop-player-panel");panel.id="desktop-player-panel";
  const heading=make("div","","content-heading");heading.append(make("h2",t("desktopPlayer")),actionButton(t("desktopShow"),event=>runAction(event.currentTarget,()=>desktopAction("show"),"")));
  panel.append(heading,make("p",t("controlDesktop"),"note"));
  const status=make("p");status.id="desktop-remote-status";status.setAttribute("role","status");panel.append(status);
  const body=make("div");body.id="desktop-remote-body";panel.append(body);target.replaceChildren(panel);refreshDesktopPlayer();
}
function paintDesktopPlayer(){
  const body=el("desktop-remote-body"),status=el("desktop-remote-status");if(!body)return;
  if(!remoteSnapshot?.sourceToken||remoteSnapshot.hasVideo===false){delete body.dataset.source;body.replaceChildren(emptyState("desktopIdle","desktopIdleNote"));if(status)status.textContent="";return;}
  const p=remoteSnapshot;
  if(body.dataset.source!==p.sourceToken){
    body.dataset.source=p.sourceToken;remoteScrubbing=false;body.replaceChildren();
    const title=make("h3");title.id="remote-caption";body.append(title);
    const position=textInput("position","0","range");position.id="remote-position";position.min="0";position.step="0.1";position.setAttribute("aria-label",t("position"));
    const clockNode=make("output");clockNode.id="remote-clock";
    position.addEventListener("input",()=>{remoteScrubbing=true;clockNode.textContent=clock(Number(position.value))+" / "+clock(remoteSnapshot?.duration);});
    position.addEventListener("change", () => {
      if (!position.isConnected || remoteSnapshot?.sourceToken !== p.sourceToken) return;
      remoteScrubbing = false;
      remoteCommand("seek", Number(position.value));
    });
    position.addEventListener("pointercancel",()=>{remoteScrubbing=false;paintDesktopPlayer();});body.append(position,clockNode);
    const actions=make("div","","actions remote-transport");
    for(const [id,label,command] of [["remote-previous","previousEpisode","previous"],["remote-play","transportPlay","toggle"],["remote-next","nextEpisode","next"],["remote-mute","transportMute","mute"]]){
      const button=actionButton(t(label),()=>remoteCommand(command==="toggle"?(remoteSnapshot.playing?"pause":"play"):command));button.id=id;actions.append(button);
    }
    const volume=textInput("volume","100","range");volume.id="remote-volume";volume.min="0";volume.max="100";volume.step="1";volume.setAttribute("aria-label",t("transportVolume"));volume.addEventListener("change",()=>remoteCommand("volume",Number(volume.value)));
    const rate=selectControl("rate",[0.5,0.75,1,1.25,1.5,1.75,2].map(value=>({value,label:value+"×"})),1);rate.id="remote-rate";rate.setAttribute("aria-label",t("speed"));rate.addEventListener("change",()=>remoteCommand("rate",Number(rate.value)));
    actions.append(volume,rate);body.append(actions);
    const native=make("div","","actions native-tools");
    for(const [command,label] of [["fullscreen","fullscreen"],["pip","pip"],["compare","desktopCompare"],["clip","desktopClip"],["subtitles","desktopSubtitles"],["cast","desktopCast"],["information","desktopInformation"]])native.append(actionButton(t(label),()=>remoteCommand(command),"text-button"));
    body.append(native);
  }
  el("remote-caption").textContent=p.caption||t("directVideo");
  el("remote-play").textContent=t(p.playing?"transportPause":"transportPlay");
  el("remote-mute").textContent=t(p.muted?"transportUnmute":"transportMute");
  el("remote-previous").disabled=!p.hasPreviousEpisode;el("remote-next").disabled=!p.hasNextEpisode;
  const timeline=el("remote-position");timeline.disabled=!(p.duration>0);timeline.max=String(p.duration||1);
  if (!remoteScrubbing && !timeline.hasAttribute("data-tv-editing")) timeline.value = String(p.position || 0);
  el("remote-clock").textContent = clock(Number(timeline.value)) + " / " + clock(p.duration);
  if(document.activeElement!==el("remote-volume"))el("remote-volume").value=String(p.volume??100);
  if(document.activeElement!==el("remote-rate"))el("remote-rate").value=String(p.rate||1);
  if(status)status.textContent="";
}

function subtitleSeconds(value){const parts=value.replace(",",".").split(":").map(Number);return parts.length===3?parts[0]*3600+parts[1]*60+parts[2]:parts[0]*60+parts[1];}
function vttCueSettings(raw) {
  const settings = {};
  const percentage = value => /^\d+(?:\.\d+)?%$/.test(value) && parseFloat(value) <= 100;
  for (const token of raw.split(/\s+/)) {
    const [name, parameter] = token.split(":");
    const [value, alignment] = (parameter || "").split(",");
    if (name === "vertical" && ["rl","lr"].includes(value)) settings.vertical = value;
    else if (name === "align" && ["start","center","end","left","right"].includes(value)) settings.align = value;
    else if (name === "size" && percentage(value)) settings.size = parseFloat(value);
    else if (name === "position" && percentage(value)) {
      settings.position = parseFloat(value);
      if (["line-left","center","line-right","auto"].includes(alignment)) settings.positionAlign = alignment;
    } else if (name === "line" && (value === "auto" || /^-?\d+$/.test(value) || percentage(value))) {
      settings.snapToLines = !percentage(value);
      settings.line = value === "auto" ? value : parseFloat(value);
      if (["start","center","end"].includes(alignment)) settings.lineAlign = alignment;
    }
  }
  return settings;
}
function parseSubtitle(text){
  const source=text.replace(/^\uFEFF/,"").replace(/\r\n?/g,"\n"),cues=[];
  const webVtt = /^WEBVTT(?:[ \t]|\n|$)/.test(source);
  for(const block of source.split(/\n{2,}/)){
    const lines=block.split("\n");if(/^(NOTE|STYLE|REGION)(\s|$)/.test(lines[0]))continue;
    const index=lines.findIndex(line=>/^\s*(?:\d{1,3}:)?\d{2}:\d{2}[.,]\d{3}\s+-->\s+(?:\d{1,3}:)?\d{2}:\d{2}[.,]\d{3}/.test(line));if(index<0)continue;
    const times=lines[index].trim().split(/\s+-->\s+/);const start=subtitleSeconds(times[0]),end=subtitleSeconds(times[1].split(/\s/)[0]);
    if(Number.isFinite(start)&&Number.isFinite(end)&&end>start&&start>=0&&end<=86400)cues.push({start,end,text:lines.slice(index+1).join("\n"),
      settings:webVtt ? vttCueSettings(times[1].trim().split(/\s+/).slice(1).join(" ")) : {}});
    if(cues.length>50000)throw new Error("subtitleTooLarge");
  }
  if(!cues.length)throw new Error("subtitleInvalid");return cues;
}
function clearExternalSubtitles() {
  ++externalSubtitleGeneration;
  externalSubtitleCues = []; externalSubtitleName = "";
  if (externalSubtitleTrack) {
    // Chromium returns null for track.cues while mode === "disabled", so switch
    // temporarily to "hidden" before removing retained cues.
    if (externalSubtitleTrack.mode === "disabled") externalSubtitleTrack.mode = "hidden";
    for (const cue of Array.from(externalSubtitleTrack.cues || [])) externalSubtitleTrack.removeCue(cue);
    externalSubtitleTrack.mode = "disabled";
  }
}
function applyExternalSubtitles(){
  if(!externalSubtitleCues.length||!externalSubtitleTrack)return;
  const prevMode=externalSubtitleTrack.mode;
  if(prevMode==="disabled")externalSubtitleTrack.mode="hidden";
  const cues=Array.from(externalSubtitleTrack.cues||[]);for(const cue of cues)externalSubtitleTrack.removeCue(cue);
  const origin = streamOrigin();
  for (const cue of externalSubtitleCues) {
    if (cue.end <= origin) continue;
    const timed = new VTTCue(Math.max(0, cue.start - origin), cue.end - origin, cue.text);
    for (const [key, value] of Object.entries(cue.settings || {})) {
      if (!(key in timed)) continue;
      try { timed[key] = value; } catch { /* Unsupported cue setting on this browser. */ }
    }
    externalSubtitleTrack.addCue(timed);
  }
  externalSubtitleTrack.mode=prevMode==="showing"?"showing":"disabled";
}
async function importSubtitles(file){
  if(!file)return;if(file.size>5*1024*1024)throw new Error("subtitleTooLarge");
  const generation=++externalSubtitleGeneration, text=await file.text();
  if(generation!==externalSubtitleGeneration)return;
  const cues=parseSubtitle(text);externalSubtitleCues=cues;externalSubtitleName=file.name;
  if(!externalSubtitleTrack)externalSubtitleTrack=video.addTextTrack("subtitles",t("externalCaptions"),locale);
  for(const track of video.textTracks)if(track!==externalSubtitleTrack)track.mode="disabled";
  if(hls)hls.subtitleTrack=-1;externalSubtitleTrack.mode="showing";applyExternalSubtitles();renderTrackControls();
}
function renderTrackControls(){
  const target=el("player-more-content");if(!target)return;
  const audio=hls?.audioTracks||Array.from(video.audioTracks||[]);
  const audioSelect=selectControl("audio",audio.map((track,index)=>({value:index,label:track.name||track.label||track.lang||track.language||t("audioDefault")+" "+(index+1)})),hls?hls.audioTrack:audio.findIndex(track=>track.enabled));
  audioSelect.setAttribute("aria-label",t("audioTrack"));audioSelect.disabled=audio.length<2;
  if(!audio.length)audioSelect.append(processingOption("0",t("audioDefault")));
  audioSelect.addEventListener("change",()=>{if(hls)hls.audioTrack=Number(audioSelect.value);else for(let i=0;i<audio.length;i++)audio[i].enabled=i===Number(audioSelect.value);});
  const options=[{value:"off",label:t("captionsOff")}];let selected="off";
  if(hls?.subtitleTracks?.length)hls.subtitleTracks.forEach((track,index)=>{options.push({value:"hls:"+index,label:track.name||track.lang||t("captions")+" "+(index+1)});if(hls.subtitleTrack===index&&hls.subtitleDisplay)selected="hls:"+index;});
  Array.from(video.textTracks||[]).forEach((track,index)=>{if(track===externalSubtitleTrack){if(externalSubtitleCues.length){options.push({value:"external",label:externalSubtitleName||t("externalCaptions")});if(track.mode==="showing")selected="external";}}else if(["subtitles","captions"].includes(track.kind)&&!hls?.subtitleTracks?.length){options.push({value:"native:"+index,label:track.label||track.language||t("captions")+" "+(index+1)});if(track.mode==="showing")selected="native:"+index;}});
  const subtitles=selectControl("subtitles",options,selected);subtitles.setAttribute("aria-label",t("captions"));
  subtitles.addEventListener("change",()=>{for(const track of video.textTracks)track.mode="disabled";if(hls)hls.subtitleTrack=-1;const value=subtitles.value;if(value==="external"&&externalSubtitleTrack)externalSubtitleTrack.mode="showing";else if(value.startsWith("hls:")&&hls){hls.subtitleTrack=Number(value.slice(4));hls.subtitleDisplay=true;}else if(value.startsWith("native:")&&video.textTracks[Number(value.slice(7))])video.textTracks[Number(value.slice(7))].mode="showing";});
  const file=make("input");file.type="file";file.accept=".vtt,.srt,text/vtt,application/x-subrip";file.setAttribute("aria-label",t("externalCaptions"));
  file.addEventListener("change",()=>importSubtitles(file.files[0]).catch(error=>showToast(t(error.message),true)));
  const grid=make("div","","filter-grid");grid.append(field(t("audioTrack"),audioSelect),field(t("captions"),subtitles),field(t("externalCaptions"),file,t("subtitleNote")));
  target.replaceChildren(make("p",t("playerTrackNotice"),"note"),grid);
  if(externalSubtitleCues.length)target.append(actionButton(t("playerSubtitleClear"),()=>{clearExternalSubtitles();renderTrackControls();},"text-button"));
}
function updateMediaInfo(){
  const target=el("player-media-info");if(!target)return;
  const output=effectiveProcessing?.output||{},fps=output.fpsNumerator>0&&output.fpsDenominator>0?output.fpsNumerator/output.fpsDenominator:output.measuredFps;
  const width=video.videoWidth||output.width,height=video.videoHeight||output.height;
  target.replaceChildren(detailRows([[t("source"),playing?.ref?playing.title||playing.ref:t("directVideo")],[t("position"),clock(absolutePosition())+" / "+(timelineExtent().known?clock(timelineExtent().total):t("timelineUnknown"))],
    [t("quality"),width&&height?width+" × "+height:""],["FPS",fps>0?new Intl.NumberFormat(locale,{maximumFractionDigits:3}).format(fps):""],
    [t("encoderActual"),effectiveProcessing?.videoEncoder?encoderLabel(effectiveProcessing.videoEncoder):""],[t("processingBackend"),effectiveProcessing?.backend||""],
    [t("streamBitrate"),producerState?.bitrateKbps>0?(producerState.bitrateKbps/1000).toFixed(2)+" Mbps":""]]));
}
function updatePlayerLink(){const link=el("player-title-link");if(!link)return;link.href=playing?.ref?"#title/"+encodeURIComponent(playing.ref):"#";link.setAttribute("aria-label",playbackLabel());}
function updatePresentationControls(){
  // Re-evaluate media-specific presentation support when each source is ready.
  el("pip").hidden=!document.pictureInPictureEnabled&&!video.webkitSupportsPresentationMode?.("picture-in-picture");
  // A viewport-sized shell preserves our controls on browsers without element
  // fullscreen. Video-only iOS fullscreen would discard the entire drawer.
  el("fullscreen").hidden=false;
  updateFullscreenLabel();
}
function rememberPlaybackIntent(paused){
  // Retired-source pause events must not change the replacement job's intent.
  if(!currentMedia())return;
  desiredPlaying=!paused;if(!ownedReceipt)return;
  ownedReceipt.paused=paused;rememberReceipt(ownedReceipt);
}
async function holdScreenAwake(){
  if(!navigator.wakeLock||document.hidden||video.paused||screenWakeLock||screenWakePending)return;
  const version=screenWakeVersion;screenWakePending=true;
  try{
    const lock=await navigator.wakeLock.request("screen");
    if(version!==screenWakeVersion||document.hidden||video.paused||!currentMedia()){await lock.release();return;}
    screenWakeLock=lock;lock.addEventListener("release",()=>{if(screenWakeLock===lock)screenWakeLock=null;},{once:true});
  }catch{/* Optional; unsupported contexts keep normal playback. */}
  finally{
    screenWakePending=false;
    if(version!==screenWakeVersion&&!document.hidden&&!video.paused&&!screenWakeLock&&currentMedia())holdScreenAwake();
  }
}
function releaseScreenWakeLock(){
  ++screenWakeVersion;const lock=screenWakeLock;screenWakeLock=null;
  if(lock)lock.release().catch(()=>{});
}

Object.assign(en, {
  playerSettingsInside: "Picture and stream settings in the player", playerControlsInside: "Open the player controls",
  playerSource: "Episodes & source", playerProcessing: "Picture & stream", playerTracks: "Audio & subtitles",
  playerInformation: "Stream information", playerDesktop: "On your PC", closePlayerControls: "Close player controls",
  applyPlayerSettings: "Apply from this position", playerSettingsPending: "Changes are ready. Applying restarts the stream here and keeps your play or pause state.",
  playerSettingsCurrent: "These settings are active in the current stream.", playerSettingsPreparing: "Preparing the stream. Further changes can be applied once it is ready.",
  processingApply: "Use Apply from this position to update the current stream.", playerSettingsApplied: "Preparing the new settings from your current position…",
  playerApplySource: "Apply source", playerSourceCurrent: "Current source", playerSourceChanged: "Source changes apply when you press Apply source.",
  playerSourceLoading: "Loading this video's releases and episodes…", playerSourceUnavailable: "Other releases could not be loaded. The current episode list is still available.",
  playerEpisodeCount: "episodes", playerDirectSource: "Video link", playerOpenLink: "Open another video link", playerOpenOnPc: "Continue on PC from here",
  exitFullscreen: "Exit fullscreen", playerBack: "Back to browsing", playerLiveControls: "Playback controls", playerPcSettings: "PC tools",
  playerTrackNotice: "Only tracks included in this stream are listed. Change the release under Episodes & source for another dub.",
  playerSubtitleClear: "Remove imported subtitles", playerCurrentEpisode: "Playing", playerSourceQuality: "Source resolution",
  playerLoadingPosition: "Preparing your position", playerStageSummary: "Picture processing", playerControlsHint: "Tap to show controls",
  playerEpisodes:"Episodes",playerPanelSource:"Source",playerPanelProcessing:"Picture",playerPanelTracks:"Audio",playerPanelInformation:"Info",playerPanelDesktop:"PC",playerApplySettings:"Apply from this position"
});
Object.assign(uk, {
  playerSettingsInside: "Налаштування зображення й потоку в плеєрі", playerControlsInside: "Відкрити керування в плеєрі",
  playerSource: "Серії та джерело", playerProcessing: "Зображення й потік", playerTracks: "Звук і субтитри",
  playerInformation: "Відомості про потік", playerDesktop: "На вашому ПК", closePlayerControls: "Закрити керування плеєром",
  applyPlayerSettings: "Застосувати з поточної позиції", playerSettingsPending: "Зміни готові. Застосування перезапустить потік із цього місця та збереже стан паузи.",
  playerSettingsCurrent: "Ці налаштування вже діють у поточному потоці.", playerSettingsPreparing: "Потік готується. Наступні зміни можна буде застосувати після його запуску.",
  processingApply: "Натисніть «Застосувати з поточної позиції», щоб оновити цей потік.", playerSettingsApplied: "Готуємо потік із новими налаштуваннями з поточної позиції…",
  playerApplySource: "Застосувати джерело", playerSourceCurrent: "Поточне джерело", playerSourceChanged: "Зміни джерела застосуються після натискання кнопки.",
  playerSourceLoading: "Завантажуємо релізи та серії цього відео…", playerSourceUnavailable: "Інші релізи не завантажилися. Список серій поточного релізу залишається доступним.",
  playerEpisodeCount: "серій", playerDirectSource: "Посилання на відео", playerOpenLink: "Відкрити інше відеопосилання", playerOpenOnPc: "Продовжити на ПК із цього місця",
  exitFullscreen: "Вийти з повного екрана", playerBack: "Повернутися до каталогу", playerLiveControls: "Керування відтворенням", playerPcSettings: "Інструменти ПК",
  playerTrackNotice: "Тут показано доріжки цього потоку. Інше озвучення можна вибрати в розділі «Серії та джерело».",
  playerSubtitleClear: "Прибрати імпортовані субтитри", playerCurrentEpisode: "Відтворюється", playerSourceQuality: "Роздільність джерела",
  playerLoadingPosition: "Готуємо вашу позицію", playerStageSummary: "Обробка зображення", playerControlsHint: "Торкніться, щоб показати керування",
  playerEpisodes:"Серії",playerPanelSource:"Серії",playerPanelProcessing:"Обробка",playerPanelTracks:"Звук",playerPanelInformation:"Дані",playerPanelDesktop:"ПК",playerApplySettings:"Застосувати з поточної позиції"
});

let playerPanel = "processing";
let playerPanelOpener = null;
let playerControlsTimer = 0;
let playerPointerType = "mouse";
let playerDismissedPointer = false;
let playerSourceKey = "";
let playerSourceData = null;
let playerSourceDraft = null;
let playerSourceController = null;
let playerSourceVersion = 0;
let playerAutoplayHome = null;
let playerAutoplayLabel = null;
let playerImmersiveScroll = 0;
let desktopRefreshVersion = 0;
const playerPanelLabels = {source:"playerSource",processing:"playerProcessing",tracks:"playerTracks",information:"playerInformation",desktop:"playerDesktop"};

function playerPanelIsOpen(name = "") {
  return !!el("player-more")?.open && !!playing && (!name || playerPanel === name);
}
function updateLivePlayerStatus() {
  const button=el("player-progress-toggle"),label=el("player-live-status");if(!button||!label)return;
  button.hidden=!playing||!ownedReceipt||!!playbackRecovery||producerState?.processingComplete===true;
  button.dataset.state=producerState?.failed?"failed":mediaUrl?"processing":"preparing";
  label.textContent=producerState?.failed?t("stageFailed"):stopping?t("stopping"):
    mediaUrl&&Number.isFinite(producerState?.producedUntilSeconds)?t("processedReady")+" "+clock(producerState.producedUntilSeconds):
    producerStageLabel(producerState?.stage||phase);
  button.title=t("playerInformation");button.setAttribute("aria-label",label.textContent+" · "+t("playerInformation"));
}
function playerIsFullscreen() {
  const frame = el("player-frame");
  return document.fullscreenElement === frame || document.webkitFullscreenElement === frame || frame?.classList.contains("is-immersive");
}
function updateFullscreenLabel() {
  const button = el("fullscreen"); if (!button) return;
  const active = playerIsFullscreen(), label = t(active ? "exitFullscreen" : "fullscreen");
  button.title = label; button.setAttribute("aria-label", label); button.setAttribute("aria-pressed", String(active));
  button.querySelector("use")?.setAttribute("href", active ? "#icon-minimize" : "#icon-expand");
}
function leavePlayerImmersive() {
  const frame = el("player-frame");
  if (frame?.classList.contains("is-immersive")) {
    frame.classList.remove("is-immersive"); delete document.body.dataset.playerImmersive;
    window.scrollTo({top:playerImmersiveScroll,behavior:"auto"});
  }
  if (document.fullscreenElement === frame) document.exitFullscreen?.().catch(()=>{});
  else if (document.webkitFullscreenElement === frame) document.webkitExitFullscreen?.();
  updateFullscreenLabel();
  tvRemote?.syncLayers();
}
async function togglePlayerFullscreen() {
  const frame = el("player-frame");
  if (playerIsFullscreen()) { leavePlayerImmersive(); showPlayerChrome(); return; }
  setPlayerSize(false); showPlayerChrome();
  const enter = frame.requestFullscreen || frame.webkitRequestFullscreen;
  if (enter) {
    try {
      await enter.call(frame);
      updateFullscreenLabel();
      tvRemote?.syncLayers();
      return;
    }
    catch { /* Keep the integrated shell usable when element fullscreen is denied. */ }
  }
  playerImmersiveScroll = window.scrollY;
  frame.classList.add("is-immersive"); document.body.dataset.playerImmersive = "true";
  updateFullscreenLabel();
  tvRemote?.syncLayers();
}
function playerChromeCanHide() {
  const frame = el("player-frame");
  return !!playing && !!mediaUrl && !video.paused && !video.ended && video.readyState >= 2 &&
    !preparing && !stopping && !pendingResume && seekTarget === null && !timelineScrubbing && !playerPanelIsOpen() &&
    el("watch-dock").dataset.playerSize !== "compact" && el("player-status").dataset.error !== "true" &&
    !(tvMode && frame.contains(document.activeElement)) &&
    !frame.querySelector(":focus-visible") && !(matchMedia("(hover:hover)").matches && frame.querySelector(".player-controls:hover,.player-topbar:hover"));
}
function showPlayerChrome() {
  const frame = el("player-frame"); if (!frame) return;
  clearTimeout(playerControlsTimer); frame.dataset.controlsVisible = "true";
  if (playerChromeCanHide()) playerControlsTimer = setTimeout(() => {
    if (playerChromeCanHide()) frame.dataset.controlsVisible = "false";
  }, 2800);
}
function setPlayerPanel(name, focusTab = false) {
  playerPanel = Object.prototype.hasOwnProperty.call(playerPanelLabels, name) ? name : "source";
  const frame = el("player-frame"); frame.dataset.panel = playerPanel;
  for (const tab of frame.querySelectorAll("[data-player-panel]")) {
    const selected = tab.dataset.playerPanel === playerPanel;
    tab.setAttribute("aria-selected", String(selected)); tab.tabIndex = selected ? 0 : -1;
    const tabName=tab.dataset.playerPanel,key="playerPanel"+tabName[0].toUpperCase()+tabName.slice(1),label=tab.querySelector("[data-text]")||tab;
    label.textContent=t(key);tab.setAttribute("aria-label",t(playerPanelLabels[tabName]||"playerOptions"));
    if (selected && focusTab) tab.focus({preventScroll:true});
  }
  for (const pane of frame.querySelectorAll("[data-player-pane]")) pane.hidden = pane.dataset.playerPane !== playerPanel;
  if (el("player-drawer-title")) el("player-drawer-title").textContent = t(playerPanelLabels[playerPanel]);
  if (playerPanel === "source") { updatePlayerSourceCaption(); ensurePlayerSource(); }
  else if (playerPanel === "processing") {
    placeProcessing(); updatePlayerSettingsState();
    el("picture-settings").open = true; el("encoding-settings").open = true;
  } else if (playerPanel === "tracks") renderTrackControls();
  else if (playerPanel === "information") { updateMediaInfo(); renderActiveProcessing(); }
  else if (playerPanel === "desktop") renderPlayerDesktop();
  placeResponsivePlayerControls();
  showPlayerChrome();
}
function openPlayerPanel(name = playerPanel, opener = null) {
  if (!playing) return;
  const menu = el("player-more");
  playerPanelOpener = opener || (document.activeElement instanceof HTMLElement && document.activeElement !== document.body ? document.activeElement : menu.querySelector("summary"));
  setPlayerSize(false); menu.open = true; setPlayerPanel(name);
  tvRemote?.syncLayers();
  // Focus after making the details content available, before another keyboard
  // interaction can move focus. A deferred callback could steal it from a tab.
  el("player-drawer-close")?.focus({preventScroll:true});
}
function closePlayerPanel(restoreFocus = true) {
  const menu = el("player-more"); if (!menu) return;
  const wasOpen = menu.open; menu.open = false;
  placeResponsivePlayerControls();
  if (wasOpen && restoreFocus) {
    const target = playerPanelOpener?.getClientRects().length ? playerPanelOpener : menu.querySelector("summary");
    target?.focus({preventScroll:true});
  }
  if (currentView === "library" && libraryTab === "desktop" && el("library-section") && el("desktop-player-panel")?.closest("#player-desktop-content"))
    renderDesktopPlayer(el("library-section"));
  showPlayerChrome();
}
function placePlayerAutoplay(inPlayer) {
  const checkbox = el("autoplay-next"), slot = el("player-autoplay-slot");
  if (!checkbox || !slot) return;
  if (!playerAutoplayLabel) {
    playerAutoplayLabel = checkbox.closest("label"); playerAutoplayHome = document.createComment("autoplay preference home");
    playerAutoplayLabel.before(playerAutoplayHome);
  }
  if (inPlayer && playerAutoplayLabel.parentElement !== slot) slot.append(playerAutoplayLabel);
  else if (!inPlayer && playerAutoplayHome.parentNode && playerAutoplayLabel.previousSibling !== playerAutoplayHome) playerAutoplayHome.after(playerAutoplayLabel);
}
function activePlayerSourceKey() {
  return playing ? JSON.stringify(playing.source || {kind:"catalogue",ref:playing.ref,release:playing.release,episode:playing.episode,height:Number(playing.height)||1080}) : "";
}
function updatePlayerSourceCaption() {
  const caption = el("player-source-caption");
  if (caption) caption.textContent = playing ? playbackLabel() : "";
}
function syncPlayerContext() {
  updatePlayerSourceCaption();
  const key = activePlayerSourceKey();
  if (key === playerSourceKey) return;
  playerSourceKey = key; ++playerSourceVersion; playerSourceController?.abort(); playerSourceController = null;
  playerSourceData = playerSourceDraft = null;
  el("player-source-content")?.replaceChildren();
  if (playing) el("now-playing").textContent = playbackLabel();
  if (playerPanelIsOpen("source")) ensurePlayerSource();
  showPlayerChrome();
}
function normalizedPlayerReleases(value) {
  return (Array.isArray(value?.releases) ? value.releases : []).filter(row => row && typeof row.id === "string" && Array.isArray(row.episodes))
    .map(row => ({...row,episodes:row.episodes.filter(ep=>ep&&ep.number!=null).map(ep=>({...ep,number:String(ep.number)}))}));
}
async function ensurePlayerSource(force = false) {
  const target = el("player-source-content"); if (!target || !playing) return;
  if (playerSourceData && !force) { if (!target.childElementCount) renderPlayerSource(); return; }
  if (!playing.ref) { playerSourceData = {releases:[]}; renderPlayerSource(); return; }
  if (playerSourceController && !force) return;
  playerSourceController?.abort();
  const controller = new AbortController(), version = ++playerSourceVersion, key = playerSourceKey;
  playerSourceController = controller;
  target.replaceChildren(make("p", t("playerSourceLoading"), "note"));
  try {
    const source = !force && details?.ref === playing.ref ? details : await request("title", {ref:playing.ref}, "GET", controller.signal);
    if (key !== playerSourceKey || version !== playerSourceVersion || !playing) return;
    playerSourceData = {releases:normalizedPlayerReleases(source)};
    if (!playerSourceData.releases.some(row=>row.id===playing.release)) {
      playerSourceData.releases.unshift({id:playing.release,name:playing.release,episodes:playing.episodes||[]});
    }
    renderPlayerSource();
    updateTransport();
  } catch (error) {
    if (error.name === "AbortError" || version !== playerSourceVersion || key !== playerSourceKey || !playing) return;
    playerSourceData = {releases:[{id:playing.release,name:playing.release,episodes:playing.episodes||[]}],unavailable:true};
    renderPlayerSource();
  } finally { if (version === playerSourceVersion) playerSourceController = null; }
}
function playerDraftRelease() { return playerSourceData?.releases.find(row=>row.id===playerSourceDraft?.release); }

function playerDraftProvider() {
  return playerSourceDraft?.release === playing?.release ? playing?.source?.provider : "";
}

function playerDraftEpisodes() {
  return episodesForProvider(playerDraftRelease()?.episodes || [], playerDraftProvider(), playing?.episode);
}
function renderPlayerEpisodeList() {
  const list = el("player-episode-list"); if (!list || !playing) return;
  const episodes = playerDraftEpisodes(), watched = histories.get(playing.ref)?.watched || [];
  list.replaceChildren(...episodes.map(item => {
    const button = make("button", "", "player-episode"); button.type = "button"; button.dataset.episode = item.number;
    const active = item.number === playing.episode && playerSourceDraft.release === playing.release;
    button.setAttribute("aria-current", String(active)); button.dataset.watched = String(watched.includes(item.number));
    button.append(make("span", item.number, "player-episode-number"), make("span", item.label && item.label !== item.number ? item.label : t("episodeLabel")+" "+item.number, "player-episode-name"));
    if (active || watched.includes(item.number)) button.append(make("span", t(active?"playerCurrentEpisode":"watched"), "player-episode-state"));
    button.setAttribute("aria-label", t("episodeLabel")+" "+item.number+(item.label&&item.label!==item.number?" · "+item.label:"")+(active?" · "+t("playerCurrentEpisode"):watched.includes(item.number)?" · "+t("watched"):""));
    button.disabled = preparing || stopping || !!ownedReceipt?.pending;
    button.addEventListener("click", () => startPlayerEpisode(item.number));
    return button;
  }));
}
function renderPlayerSource() {
  const target = el("player-source-content"); if (!target || !playing || !playerSourceData) return;
  const context = playing;
  playerSourceDraft ||= {release:context.release||"",height:String(context.source?.height||context.height||1080)};
  target.replaceChildren();
  if (context.ref) {
    if (playerSourceData.unavailable) {
      const warning = make("div", "", "player-source-notice"); warning.append(make("p",t("playerSourceUnavailable"),"note"), actionButton(t("retry"),()=>ensurePlayerSource(true),"text-button")); target.append(warning);
    }
    const grid = make("div", "", "player-source-selectors");
    const releases = selectControl("player-release", playerSourceData.releases.map(row=>({value:row.id,label:row.name||row.kind||row.id})), playerSourceDraft.release);
    releases.id = "player-release"; releases.setAttribute("aria-label", t("release"));
    releases.addEventListener("change",()=>{playerSourceDraft.release=releases.value;renderPlayerEpisodeList();updatePlayerSourceAction();});
    const heights = [...new Set([1080,720,480,Number(playerSourceDraft.height)])].filter(value=>value>=144&&value<=4320).sort((a,b)=>b-a);
    const quality = selectControl("player-source-quality", heights.map(value=>({value,label:value+"p"})), playerSourceDraft.height);
    quality.id = "player-source-quality"; quality.setAttribute("aria-label", t("playerSourceQuality"));
    quality.addEventListener("change",()=>{playerSourceDraft.height=quality.value;updatePlayerSourceAction();});
    grid.append(field(t("release"),releases),field(t("playerSourceQuality"),quality)); target.append(grid);
    const apply = actionButton(t("playerApplySource"),applyPlayerSource,"primary"); apply.id="player-apply-source";
    const note = make("p","","note"); note.id="player-source-state";
    const row=make("div","","player-source-actions");row.append(apply,note);target.append(row);
    const list=make("div","","player-episode-list");list.id="player-episode-list";target.append(list);renderPlayerEpisodeList();updatePlayerSourceAction();
  } else {
    let host="";try{host=new URL(context.source?.url||"").hostname;}catch{}
    target.append(detailRows([[t("source"),t("directVideo")],[t("playerDirectSource"),host]]));
  }
  const linkDetails=make("details","","player-link-disclosure");linkDetails.append(make("summary",t("playerOpenLink")));
  const form=make("form","","player-link-form"),input=make("input"); input.type="url"; input.required=true; input.maxLength=4096; input.placeholder="https://…";input.id="player-source-url";input.setAttribute("aria-label",t("directLabel"));
  const canBrowserDirect = !context.processing || context.processing.family === "none";
  const directCheck = make("input"); directCheck.type = "checkbox"; directCheck.id = "player-source-direct-original";
  directCheck.checked = Boolean(context.browserOriginal && canBrowserDirect);
  directCheck.disabled = !canBrowserDirect;
  const directOption = make("label", "", "check");
  directOption.append(directCheck, make("span", t("browserOriginal")));
  const open=make("button",t("open"),"primary");open.id="player-source-open";open.type="submit";open.disabled=preparing||stopping||!!ownedReceipt?.pending;form.append(input,open,directOption);linkDetails.append(form);target.append(linkDetails);
  form.addEventListener("submit", async event=>{
    event.preventDefault();const source={kind:"direct",url:input.value.trim()};
    if(!validPlaybackSource(source)){showToast(t("invalidLink"),true);return;}
    if(stopping||preparing||ownedReceipt?.pending)return;
    source.url = new URL(source.url).href;
    if (directCheck.checked && canBrowserDirect) {
      closePlayerPanel(false);
      tvRemote?.preparePlayback();
      if (!await stopPlayback()) return;
      const version = ++playbackVersion;
      desiredPlaying = true;
      rememberedDuration = 0;
      playing = {direct: true, browserOriginal: true, source, episodes: [],
        processing: context.processing || processingSnapshot(),
        videoEncoder: context.videoEncoder || videoEncoderChoice(),
        streamEncoding: context.streamEncoding || streamEncodingChoice()};
      directUrl = source.url;
      mediaFinished = true;
      placeSession();
      renderActiveProcessing();
      try { attachVideo(source.url, version); } catch (error) { playbackFailure(error.message); }
      return;
    }
    const selection={direct:true,source,episodes:[],processing:context.processing||processingSnapshot(),videoEncoder:context.videoEncoder||videoEncoderChoice(),streamEncoding:context.streamEncoding||streamEncodingChoice(),processingLabel:context.processingLabel,playAfterSeek:true};
    closePlayerPanel(false);startEpisode(selection);
  });
}
function updatePlayerSourceAction() {
  const open=el("player-source-open");if(open)open.disabled=preparing||stopping||!!ownedReceipt?.pending;
  const button=el("player-apply-source"); if(!button||!playing||!playerSourceDraft)return;
  const changed=playerSourceDraft.release!==playing.release||Number(playerSourceDraft.height)!==Number(playing.source?.height||playing.height||1080);
  button.disabled = !changed || !playerDraftEpisodes().length || preparing || stopping || !!ownedReceipt?.pending;
  const provider = playerDraftProvider();
  const sourceState = t(changed ? "playerSourceChanged" : "playerSourceCurrent");
  el("player-source-state").textContent = provider
    ? sourceState + " · " + t("playerProviderScope").replace("{provider}", provider)
    : sourceState;
  for(const item of el("player-episode-list")?.querySelectorAll("button")||[])item.disabled=preparing||stopping||!!ownedReceipt?.pending;
}
function sourceSelectionForEpisode(number) {
  const release = playerDraftRelease(), episodes = playerDraftEpisodes();
  if (!playing?.ref || !release || !episodes.some(item => item.number === number)) return null;
  const provider = playerDraftProvider();
  const height = playerSourceDraft.height;
  return {...playing, release:release.id, episode:number, height, episodes,
    source:{kind:"catalogue",ref:playing.ref,release:release.id,episode:number,height:Number(height),
      ...(provider ? {provider} : {})}};
}
function startPlayerEpisode(number) {
  if(preparing||stopping||ownedReceipt?.pending)return;
  const selection=sourceSelectionForEpisode(number);if(!selection)return;
  el("height").value=String(selection.height);storage.write("mikai-web-quality",selection.height);
  closePlayerPanel(false);startEpisode({...selection,startSeconds:0,durationHint:0,explicitSeek:false,resumePositioned:false,playAfterSeek:true});
}
function applyPlayerSource() {
  if(preparing||stopping||ownedReceipt?.pending||!playing)return;
  const available = playerDraftEpisodes(), sameEpisode = available.some(item => item.number === playing.episode);
  const selection=sourceSelectionForEpisode(sameEpisode?playing.episode:available[0]?.number);if(!selection)return;
  el("height").value=String(selection.height);storage.write("mikai-web-quality",selection.height);
  const sameRelease=selection.release===playing.release;
  const checkpoint = currentPlaybackCheckpoint();
  closePlayerPanel(false);
  startEpisode({...selection,startSeconds:sameEpisode ? checkpoint.position : 0,durationHint:sameRelease?timelineExtent().total:0,explicitSeek:sameRelease,resumePositioned:sameEpisode,playAfterSeek:!sameEpisode || checkpoint.play});
}
function playerSettingsChanged() {
  if(!playing)return false;
  let next;try{next=processingSnapshot();}catch{return false;}
  const before=playing.processing||{};
  return Object.keys(next).some(key=>next[key]!==before[key])||videoEncoderChoice()!==(playing.videoEncoder||"auto")||
    Object.entries(streamEncodingChoice()).some(([key,value])=>value!==playing.streamEncoding?.[key]);
}
function updatePlayerSettingsState() {
  const button=el("player-apply-settings"),note=el("player-settings-state");if(!button||!note)return;
  const busy=preparing||stopping||!!ownedReceipt?.pending,changed=playerSettingsChanged();
  button.textContent=t("applyPlayerSettings");button.disabled=!playing||busy||!processingAdmission().ok||!changed;
  note.textContent=t(busy?"playerSettingsPreparing":changed?"playerSettingsPending":"playerSettingsCurrent");note.dataset.pending=String(changed);
}
function applyPlayerSettings() {
  if(!playing||preparing||stopping||ownedReceipt?.pending||!processingAdmission().ok||!playerSettingsChanged())return;
  const processing=processingSnapshot(), checkpoint=currentPlaybackCheckpoint();
  const selection={...playing,processing,processingLabel:processingLabel(processing),model:processing.selectionId,videoEncoder:videoEncoderChoice(),streamEncoding:streamEncodingChoice(),startSeconds:checkpoint.position,durationHint:timelineExtent().total,explicitSeek:true,playAfterSeek:checkpoint.play};
  closePlayerPanel(false);startEpisode(selection);showPlayerChrome();
}
function renderPlayerDesktop() {
  const target=el("player-desktop-content");if(!target||!playing)return;
  renderDesktopPlayer(target);
  let tools=el("player-desktop-tools");if(tools)tools.remove();tools=make("div","","player-desktop-tools");tools.id="player-desktop-tools";
  tools.append(actionButton(t(playing.ref ? "playerOpenOnPc" : "openOnDesktop"), event => runAction(event.currentTarget, async () => {
    const current = playing;
    if (!current) return;
    if (!current.ref) { await desktopAction("media", {url:current.source?.url}); return; }
    const matches = row => row.id === current.release && row.episodes.some(entry => entry.number === current.episode);
    const source = details?.ref === current.ref ? details : await request("title", {ref:current.ref});
    const selected = normalizedPlayerReleases(source).find(matches);
    if (!selected) throw new Error("playerSourceFailed");
    if (playing !== current) return;
    const episodeProviders = selected.episodes.find(row => row.number === current.episode)?.providers;
    const provider = playbackProvider || current.source?.provider || episodeProviders?.[0] || selected.providers?.[0];
    const team = selected.teams?.[0]?.slug;
    await desktopAction("title", {
      ref:current.ref, releaseId:current.release, episode:current.episode,
      timeSeconds:Math.min(86400, Math.trunc(currentPlaybackCheckpoint().position)),
      ...(typeof provider === "string" ? {provider} : {}),
      ...(typeof team === "string" ? {team} : {})
    });
  }, ""), "primary"));
  const actions=make("div","","actions native-tools");
  for(const [label,section] of [["desktopSettings","customization/general"],["manageModels","processing"],["manageComponents","components"]])actions.append(actionButton(t(label),event=>runAction(event.currentTarget,()=>desktopAction("settings",{section}),""),"text-button"));
  tools.append(make("h3",t("playerPcSettings")),actions);target.append(tools);
}
function installIntegratedPlayer() {
  const frame=el("player-frame"),menu=el("player-more");if(!frame||!menu)return;
  for(const [id,panel,key] of [["player-episodes-toggle","source","playerSource"],["player-tracks-toggle","tracks","playerTracks"],["player-settings-toggle","processing","playerProcessing"]]){
    const button=el(id);if(!button)continue;button.title=t(key);button.setAttribute("aria-label",t(key));button.addEventListener("click",()=>openPlayerPanel(panel,button));
  }
  el("player-drawer-close")?.addEventListener("click",()=>closePlayerPanel());
  el("player-progress-toggle")?.addEventListener("click",()=>openPlayerPanel("information",el("player-progress-toggle")));
  el("player-drawer-backdrop")?.addEventListener("click",()=>closePlayerPanel());
  el("player-apply-settings")?.addEventListener("click",applyPlayerSettings);
  el("player-back")?.addEventListener("click",()=>{closePlayerPanel(false);if(playerIsFullscreen())leavePlayerImmersive();else{setPlayerSize(true);el("query")?.focus({preventScroll:true});}});
  el("player-title-link")?.addEventListener("click",()=>{closePlayerPanel(false);if(playerIsFullscreen())leavePlayerImmersive();});
  for(const tab of frame.querySelectorAll("[data-player-panel]")){
    tab.addEventListener("click",()=>setPlayerPanel(tab.dataset.playerPanel));
    tab.addEventListener("keydown",event=>{
      if(!["ArrowLeft","ArrowRight","Home","End"].includes(event.key))return;
      event.preventDefault();const tabs=Array.from(frame.querySelectorAll("[data-player-panel]")),index=tabs.indexOf(tab);
      const next=event.key==="Home"?0:event.key==="End"?tabs.length-1:(index+(event.key==="ArrowRight"?1:-1)+tabs.length)%tabs.length;
      setPlayerPanel(tabs[next].dataset.playerPanel,true);
    });
  }
  menu.addEventListener("toggle",()=>{
    menu.querySelector("summary")?.setAttribute("aria-expanded",String(menu.open));
    if(menu.open){if(!playerPanelOpener?.isConnected)playerPanelOpener=menu.querySelector("summary");setPlayerPanel(playerPanel);}
    else if(currentView==="library"&&libraryTab==="desktop"&&el("library-section")&&el("desktop-player-panel")?.closest("#player-desktop-content"))renderDesktopPlayer(el("library-section"));
    showPlayerChrome();
  });
  menu.querySelector("summary")?.addEventListener("click",()=>{playerPanelOpener=menu.querySelector("summary");});
  frame.addEventListener("pointermove",event=>{if(event.pointerType!=="touch")showPlayerChrome();});
  frame.addEventListener("pointerdown", event => {
    playerPointerType = event.pointerType || "mouse";
    playerDismissedPointer = false;
    // Let the video click reveal the chrome after a touch on the picture.
    // Showing the timeline on pointerdown can put it under the release point.
    if (playerPointerType !== "touch" || event.target !== video) showPlayerChrome();
  });
  frame.addEventListener("pointerleave", event => {
    if (event.pointerType !== "touch") showPlayerChrome();
  });
  frame.addEventListener("focusin", event => {
    if (playerPointerType !== "touch" || event.target !== video) showPlayerChrome();
  });
  frame.addEventListener("focusout",()=>setTimeout(showPlayerChrome,0));
  for(const name of ["play","pause","playing","waiting","seeking","seeked","ended"])video.addEventListener(name,showPlayerChrome);
  for(const name of ["fullscreenchange","webkitfullscreenchange"])document.addEventListener(name,()=>{updateFullscreenLabel();showPlayerChrome();});
  if (typeof ResizeObserver === "function") {
    const layout = new ResizeObserver(placeResponsivePlayerControls);
    layout.observe(frame);
    layout.observe(el("player-controls"));
  }
  window.addEventListener("resize", placeResponsivePlayerControls);
  if (window.visualViewport) {
    window.visualViewport.addEventListener("resize", updateVisibleViewport);
    window.visualViewport.addEventListener("scroll", updateVisibleViewport);
    updateVisibleViewport();
  }
  placeResponsivePlayerControls();
  document.addEventListener("pointerdown",event=>{
    if(menu.open&&!menu.contains(event.target)&&!event.target.closest("#player-episodes-toggle,#player-tracks-toggle,#player-settings-toggle")){
      playerDismissedPointer=event.target===video;closePlayerPanel(false);
    }
  });
  document.addEventListener("keydown",event=>{
    if(event.key!=="Escape"||document.querySelector("dialog[open]"))return;
    if(menu.open){event.preventDefault();event.stopPropagation();closePlayerPanel();}
    else if(frame.classList.contains("is-immersive")){event.preventDefault();leavePlayerImmersive();}
  });
  showPlayerChrome();
}

function updateVisibleViewport() {
  const viewport = window.visualViewport;
  const css = document.documentElement.style;
  // Pinch zoom keeps the browser's own pan/zoom behavior.
  if (!viewport || Math.abs(viewport.scale - 1) > .01) {
    for (const name of ["--viewport-height", "--viewport-top", "--viewport-bottom"]) css.removeProperty(name);
    return;
  }
  css.setProperty("--viewport-height", viewport.height + "px");
  css.setProperty("--viewport-top", Math.max(0, viewport.offsetTop) + "px");
  css.setProperty("--viewport-bottom", Math.max(0, innerHeight - viewport.offsetTop - viewport.height) + "px");
}

function placeResponsivePlayerControls() {
  const frame = el("player-frame"), inline = el("player-inline-tools"), tracks = el("player-track-adjustments");
  if (!frame || !inline || !tracks) return;
  const {width, height} = frame.getBoundingClientRect();
  frame.dataset.short = String(height > 0 && height < 350);
  const target = width >= 900 && height >= 360 && !playerPanelIsOpen("tracks") ? inline : tracks;
  const active = document.activeElement;
  const activeAdjustment = active?.closest("#player-volume-control,#player-speed-control");
  for (const id of ["player-volume-control", "player-speed-control"]) {
    const node = el(id);
    if (node && node.parentElement !== target) target.append(node);
  }
  if (activeAdjustment && active !== document.activeElement) {
    const tracksToggle = el("player-tracks-toggle");
    const fallback = tracksToggle.getClientRects().length ? tracksToggle : el("player-more").querySelector("summary");
    (active.getClientRects().length ? active : fallback).focus({preventScroll:true});
  }
  const chromeHeight = el("player-controls").offsetHeight + "px";
  if (frame.style.getPropertyValue("--player-controls-height") !== chromeHeight)
    frame.style.setProperty("--player-controls-height", chromeHeight);
}
function updateIntegratedPlayerLabels() {
  for(const [id,key] of [["player-episodes-toggle","playerSource"],["player-tracks-toggle","playerTracks"],["player-settings-toggle","playerProcessing"],["player-back","playerBack"],["player-drawer-close","closePlayerControls"]]){
    const button=el(id);if(button){button.title=t(key);button.setAttribute("aria-label",t(key));}
  }
  if(playerPanelIsOpen())setPlayerPanel(playerPanel);
  if(playerPanelIsOpen("source")&&playerSourceData)renderPlayerSource();
  updatePlayerSettingsState();updateFullscreenLabel();
}

function installFeatureEvents(){
  installIntegratedPlayer();
  el("nav-open-link")?.addEventListener("click",openVideoLinkPanel);
  el("player-minimize")?.addEventListener("click",()=>{const compact=el("watch-dock").dataset.playerSize!=="compact";setPlayerSize(compact,!compact);});
  el("player-focus")?.addEventListener("click",()=>{setPlayerSize(false);const active=el("main").dataset.theater!=="true";el("main").dataset.theater=String(active);el("player-focus").setAttribute("aria-pressed",String(active));if(active)el("watch-dock").scrollIntoView({block:"start",behavior:motionAllowed()?"smooth":"auto"});});
  video.addEventListener("loadedmetadata",()=>{applyExternalSubtitles();renderTrackControls();updateMediaInfo();updatePlayerLink();updatePresentationControls();});
  video.addEventListener("play",()=>{rememberPlaybackIntent(false);holdScreenAwake();});
  video.addEventListener("pause",()=>{rememberPlaybackIntent(true);releaseScreenWakeLock();});
  video.addEventListener("dblclick",()=>{if(!matchMedia("(pointer: coarse)").matches)el("fullscreen").click();});
  video.textTracks?.addEventListener("addtrack",()=>{if(playerPanelIsOpen("tracks"))renderTrackControls();});
  video.addEventListener("timeupdate",()=>{if(playerPanelIsOpen("information"))updateMediaInfo();});
  document.addEventListener("visibilitychange",()=>{if(document.hidden)releaseScreenWakeLock();else{holdScreenAwake();refreshDesktopPlayer();}});
  document.addEventListener("keydown",event=>{
    if(event.altKey||event.ctrlKey||event.metaKey||event.target.closest("input,select,textarea,button,a,summary,[contenteditable],.player-menu")||document.querySelector("dialog[open]"))return;
    if(event.key==="/"&&!playing){event.preventDefault();if(currentView!=="home"&&currentView!=="browse")go("#browse?");setTimeout(()=>el("query").focus(),0);return;}
    if(!playing)return;const key=event.key.toLowerCase();
    if(key==="f"){event.preventDefault();el("fullscreen").click();}
    else if(key==="m"){event.preventDefault();el("mute").click();}
    else if(key==="j"||key==="l"){event.preventDefault();seekFromChrome((queuedSeek??absolutePosition())+(key==="j"?-10:10));}
    else if(/^[0-9]$/.test(key)&&timelineExtent().known){event.preventDefault();seekFromChrome(timelineExtent().total*Number(key)/10);}
    else if(key==="arrowup"||key==="arrowdown"){event.preventDefault();video.volume=Math.max(0,Math.min(1,video.volume+(key==="arrowup" ? 0.05 : -0.05)));video.muted=video.volume===0;showPlayerChrome();}
    else if(key==="?"){event.preventDefault();openPlayerPanel("information");el("keyboard-help").open=true;}
  });
  applyTheme();renderTrackControls();
  request("desktop").then(data=>{
    desktopInfo=resultOf(data);applyTheme();
    if(!storage.read("mikai-web-language") && ["uk","en"].includes(desktopInfo?.defaults?.language)) {
      locale=desktopInfo.defaults.language;applyLocale();
    }
  }).catch(()=>{});
}


el("search-form").addEventListener("submit", event => {
  event.preventDefault();
  const entered = el("query").value.trim();
  const parsed = parsePlaybackLink(entered);
  if (parsed?.ref) {
    if (parsed.playback) pendingPlaybackLink = parsed;
    go("#title/" + encodeURIComponent(parsed.ref));
    return;
  }
  go(browseRoute(entered, 1));
});
el("previous").addEventListener("click", () => { if (page > 1) go(browseRoute(query, page - 1)); });
el("next").addEventListener("click", () => { if (results && page < results.pages) go(browseRoute(query, page + 1)); });
el("clear-search").addEventListener("click", () => { browseFilters = {}; go("#browse?"); });
el("retry-catalogue").addEventListener("click", () => navigate(true));
el("retry-title").addEventListener("click", () => navigate(true));
el("language").addEventListener("click", () => {
  locale = locale === "uk" ? "en" : "uk";
  storage.write("mikai-web-language", locale);
  applyLocale();
  if (["library","explore"].includes(currentView)) navigate(true);
});
el("clear-recent").addEventListener("click", event => runAction(event.currentTarget, async () => {
  if (!await refreshHistory()) throw new Error("loadFailed");
}, "synced"));
release.addEventListener("change", () => {
  if (details) storage.write("mikai-release:" + details.ref, release.value);
  renderEpisodes();
  renderTitleExtras();
});
episode.addEventListener("change", () => { selectEpisode(); renderTitleExtras(); });
el("processing-family").addEventListener("change", event => changeProcessing("family", event.target.value));
model.addEventListener("change", event => changeProcessing("selectionId", event.target.value));
el("processing-backend").addEventListener("change", event => changeProcessing("backend", event.target.value));
el("anime4k").addEventListener("change", event => changeProcessing("anime4kId", event.target.value));
el("anime4k-scale").addEventListener("change", event => changeProcessing("anime4kScale", Number(event.target.value)));
el("refresh-processing").addEventListener("click", () => loadCapabilities());
el("reset-processing")?.addEventListener("click", resetProcessingChoice);
el("direct-original").addEventListener("change", updateTransport);
el("configure-processing").addEventListener("click", () => {
  if(playing){openPlayerPanel("processing",el("configure-processing"));return;}
  if (el("picture-settings")) el("picture-settings").open = true;
  el("external").open = true;
  el("processing-panel").scrollIntoView({behavior: motionAllowed() ? "smooth" : "auto", block: "center"});
  el("processing-family").focus({preventScroll: true});
});
el("height").addEventListener("change", () => storage.write("mikai-web-quality", el("height").value));
el("play-form").addEventListener("submit", event => { event.preventDefault(); startEpisode(); });
el("link-form").addEventListener("submit", openExternal);
el("stop").addEventListener("click", stopPlayback);
el("takeover-playback")?.addEventListener("click", continuePlaybackHere);
el("previous-episode").addEventListener("click", () => adjacentEpisode(-1));
el("next-episode").addEventListener("click", () => adjacentEpisode(1));
el("retry-playback").addEventListener("click", () => {
  if (playing?.direct && directUrl) {
    const url = directUrl;
    const retry = failedPlaybackCheckpoint();
    const version = ++playbackVersion;
    detachVideo();
    failedResume = null;
    if (retry) {
      desiredPlaying = retry.play;
      if (retry.position !== null) directRetrySeek = {url, version, position:retry.position};
    }
    el("retry-playback").hidden = true;
    try { attachVideo(url, version); } catch (error) { playbackFailure(error.message); }
  } else if (ownedReceipt?.pending) recoverPlayback(ownedReceipt);
  else if (playing?.ref || playing?.source) {
    const retry = failedPlaybackCheckpoint();
    startEpisode(retry ? {...playing, startSeconds:retry.position, playAfterSeek:retry.play,
      explicitSeek:true, resumePositioned:true, clearHistoryAtStart:false} : {...playing, clearHistoryAtStart:false});
  }
});
el("autoplay-next").checked = storage.read("mikai-web-autoplay") === "true";
el("autoplay-next").addEventListener("change", () => storage.write("mikai-web-autoplay", el("autoplay-next").checked));
el("airplay").addEventListener("click", () => {
  try { video.webkitShowPlaybackTargetPicker?.(); }
  catch { status("player-status", "presentationFailed", {error: true}); }
});
updatePresentationControls();
el("pip").addEventListener("click", async () => {
  try {
    if (document.pictureInPictureElement) await document.exitPictureInPicture();
    else if (video.requestPictureInPicture && document.pictureInPictureEnabled) await video.requestPictureInPicture();
    else if (video.webkitSetPresentationMode) video.webkitSetPresentationMode(video.webkitPresentationMode === "picture-in-picture" ? "inline" : "picture-in-picture");
  } catch { status("player-status", "presentationFailed", {error: true}); }
});
el("fullscreen").addEventListener("click", togglePlayerFullscreen);
// Keep the native media element (AirPlay, PiP and HLS remain intact), but use
// one responsive transport for the page and desktop fullscreen.
video.controls = false;
el("player-controls").hidden = false;
el("video-encoder").value = ["cpu", "nvenc"].includes(storage.read("mikai-web-video-encoder")) ? storage.read("mikai-web-video-encoder") : "auto";
el("video-encoder").addEventListener("change", () => {
  storage.write("mikai-web-video-encoder", videoEncoderChoice());
  renderEncoderNote();
  el("direct-processing-summary").textContent = t("directProcessing") + ": " + processingLabel() + " · " + encoderLabel(videoEncoderChoice());
});
for (const [key, [id]] of Object.entries(encodingControls)) {
  const node = el(id), saved = storage.read("mikai-web-encoding-" + key);
  if (saved != null && Array.from(node.options).some(option => option.value === String(saved)))
    node.value = String(saved);
  else if (key === "delivery") node.value = defaultDelivery;
  node.addEventListener("change", () => { storage.write("mikai-web-encoding-" + key, node.value); renderSettingsSummary(); });
}
el("reset-encoding").addEventListener("click", () => {
  el("video-encoder").value = "auto";
  storage.remove("mikai-web-video-encoder");
  const defaults = {preset:"balanced", quality:-1, maxBitrateKbps:0, segmentSeconds:2, cpuThreads:0, delivery:defaultDelivery};
  for (const [key, [id]] of Object.entries(encodingControls)) {
    el(id).value = String(defaults[key]);
    storage.remove("mikai-web-encoding-" + key);
  }
  renderEncoderNote();
});
el("toggle-play").addEventListener("click", () =>
  setPlaybackIntent(mediaUrl ? video.paused || video.ended : !desiredPlaying));
video.addEventListener("click", () => {
  if(playerDismissedPointer){playerDismissedPointer=false;showPlayerChrome();return;}
  if(playerPanelIsOpen()){closePlayerPanel(false);return;}
  // A touch on the picture reveals the controls; it never unexpectedly pauses.
  if(playerPointerType==="touch"||matchMedia("(pointer:coarse)").matches){showPlayerChrome();return;}
  if(video.paused)tryPlay();else video.pause();
});
el("seek-back").addEventListener("click", () => seekFromChrome((queuedSeek ?? absolutePosition()) - 10));
el("seek-forward").addEventListener("click", () => seekFromChrome((queuedSeek ?? absolutePosition()) + 10));
el("mute").addEventListener("click", () => { video.muted = !video.muted; if (!video.muted && video.volume === 0) video.volume = 1; });
el("volume").addEventListener("input", event => { video.volume = Number(event.target.value); video.muted = video.volume === 0; });
el("timeline").addEventListener("input", () => { timelineScrubbing = true; updatePlayerChrome(); });
el("timeline").addEventListener("change", event => seekFromChrome(Number(event.target.value)));
el("timeline").addEventListener("pointercancel", () => { timelineScrubbing = false; updatePlayerChrome(); });
el("timeline").addEventListener("blur", () => { timelineScrubbing = false; updatePlayerChrome(); });
for (const event of ["loadeddata", "canplay", "seeked"])
  video.addEventListener(event, settleHistoryRewind);
for (const event of ["loadedmetadata", "durationchange", "progress", "canplay"])
  video.addEventListener(event, restoreDirectRetrySeek);
for (const event of ["loadedmetadata", "durationchange", "progress", "timeupdate", "play", "pause", "ended", "volumechange", "seeking", "seeked", "emptied"]) {
  video.addEventListener(event, updatePlayerChrome);
}
el("speed").addEventListener("change", () => {
  video.playbackRate = Number(el("speed").value) || 1;
  storage.write("mikai-web-speed", el("speed").value);
});
el("resume").addEventListener("click", resumePlayback);
el("restart").addEventListener("click", startOver);
el("poster").addEventListener("error", () => { el("poster").hidden = true; });
document.addEventListener("focusin", event => {
  if (!stopFocusOwned) return;
  const dock = el("watch-dock") || screen;
  if (dock && !dock.contains(event.target)) stopFocusOwned = false;
});
video.addEventListener("loadedmetadata", () => {
  if (!currentMedia()) return;
  video.playbackRate = Number(el("speed").value) || 1;
  if (pendingReloadSeek && ownedReceipt?.id === pendingReloadSeek.id) {
    const savedPos = pendingReloadSeek.position;
    pendingReloadSeek = null;
    const targetLocal = savedPos - streamOrigin();
    if (targetLocal > 0.5 && Number.isFinite(video.duration) && targetLocal < video.duration - 0.5) {
      try { video.currentTime = targetLocal; } catch { /* Ignore seek error before buffer ready. */ }
      resumeOffered = true;
      return;
    }
    if (savedPos >= 20) {
      pendingResume = savedPos;
      resumeOffered = true;
      showResume();
      return;
    }
  }
  offerResume();
});
video.addEventListener("timeupdate", () => {
  if (Date.now() >= saveAt) { saveAt = Date.now() + 5000; saveProgress(); }
  if (producerState) updateProducerMetrics();
});
video.addEventListener("pause", saveProgress);
video.addEventListener("ended", finishEpisode);
for (const event of ["seeking", "play"])
  video.addEventListener(event, () => {
    if (completionAdvancePending && currentMedia()) completionAdvancePending = false;
  });
video.addEventListener("loadeddata", () => {
  if (!currentMedia()) return;
  tvNativeHls = false;
  seekTarget = null;
  updatePlayerChrome();
});
video.addEventListener("playing", () => {
  if (!currentMedia()) return;
  failedResume = null;
  seekTarget = null;
  updatePlayerChrome();
  el("retry-playback").hidden = true;
  status("player-status");
});
video.addEventListener("error", () => {
  if (!video.error || video.error.code === 1 || retryTvHls()) return;
  if (currentMedia() || (tvMode && mediaUrl && video.src === mediaUrl)) playbackFailure("videoFailed");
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
  if (event.altKey || event.ctrlKey || event.metaKey || event.target.closest("input, select, textarea, button, a, summary, [contenteditable], .player-menu") || document.querySelector("dialog[open]") || !playing) return;
  if (event.code === "Space" || event.key.toLowerCase() === "k") {
    event.preventDefault();
    el("toggle-play").click();
  } else if (event.key === "ArrowLeft" || event.key === "ArrowRight") {
    event.preventDefault();
    seekFromChrome((queuedSeek ?? absolutePosition()) + (event.key === "ArrowLeft" ? -10 : 10));
  }
});
window.addEventListener("hashchange", () => navigate());
window.addEventListener("pagehide", saveProgress);
document.addEventListener("visibilitychange", () => { if (document.hidden) saveProgress(); else refreshHistory(); });
setInterval(() => { if (!document.hidden) refreshHistory(); }, 15000);
window.addEventListener("offline", () => setConnection("offline"));
window.addEventListener("online", () => {
  if (connection === "offline") setConnection("connecting");
});
installFeatureEvents();
if (tvMode) tvRemote = window.MikaiTv.install({
  fullscreen: playerIsFullscreen, leaveFullscreen: leavePlayerImmersive,
  closeDrawer: closePlayerPanel, reveal: showPlayerChrome, refreshTransport: () => { updatePlayerChrome(); paintDesktopPlayer(); },
  mediaKey(key, repeated) {
    if (!playing) return false;
    const action = {
      MediaPlayPause: () => el("toggle-play").click(),
      MediaPlay: () => setPlaybackIntent(true),
      MediaPause: () => setPlaybackIntent(false),
      MediaStop: stopPlayback,
      MediaRewind: () => el("seek-back").click(),
      MediaFastForward: () => el("seek-forward").click(),
      MediaTrackPrevious: () => el("previous-episode").click(),
      MediaTrackNext: () => el("next-episode").click()
    };
    if (!Object.prototype.hasOwnProperty.call(action, key)) return false;
    if (!repeated || key === "MediaRewind" || key === "MediaFastForward") action[key]();
    showPlayerChrome();
    return true;
  }
});
applyLocale();
restorePlayback();
loadCapabilities();
navigate();
