// One runner for every suite, so ctest has a single hermetic command to run.
//
// QTest normally generates one main() per class. That is fine for six separate
// executables and useless for one ctest entry, so the suites are driven by hand
// here and the first failure decides the exit code.

#include "TestAnimeJanaiRuntime.hpp"
#include "TestAnime4K.hpp"
#include "TestBenchmarkReport.hpp"
#include "TestComponentState.hpp"
#include "TestI18n.hpp"
#include "TestThemeIcons.hpp"
#include "TestThemeRoles.hpp"
#include "TestLayering.hpp"
#include "TestWatchHistory.hpp"
#include "TestFavouriteTeams.hpp"
#include "TestPlaybackLink.hpp"
#include "TestPlaybackSelection.hpp"
#include "TestWindowRaise.hpp"
#ifdef Q_OS_WIN
#include "TestWin32Support.hpp"
#endif
#include "TestLiveOracle.hpp"
#include "TestSystemIntegration.hpp"
#include "TestCrashLog.hpp"
#include "TestModels.hpp"
#include "TestUpdateFeed.hpp"
#include "TestUpdateCheck.hpp"
#include "TestPublicApiUi.hpp"
#include "TestPagers.hpp"
#include "TestQualityCache.hpp"
#include "TestRateLimiter.hpp"
#include "TestReleases.hpp"
#include "TestDownloads.hpp"
#include "TestJson.hpp"
#include "TestDiagnostics.hpp"
#include "TestApiClient.hpp"
#include "TestFeedRender.hpp"
#include "TestRunner.hpp"
#include "TestStreams.hpp"
#include "TestMpvAsync.hpp"
#include "TestCompareGif.hpp"
#include "TestCompareClip.hpp"
#include "TestClipExport.hpp"
#include "TestClipSizeEstimate.hpp"
#include "TestCompareLoading.hpp"
#include "TestComparePipeline.hpp"
#include "TestNativeAssets.hpp"
#include "TestNativeUserRecipes.hpp"
#include "TestNativeBundle.hpp"
#include "TestNativeBuilder.hpp"
#include "TestNativeComponents.hpp"
#include "TestNativeInstallRecovery.hpp"
#include "TestNativePreparationReferences.hpp"
#include "TestNativeStoredModels.hpp"
#include "TestNativePreparedPlan.hpp"
#include "TestNativePlaybackController.hpp"
#include "TestNativeManifest.hpp"
#include "TestNativeMenu.hpp"
#include "TestNativePrefs.hpp"
#include "TestNativePrepPlan.hpp"
#include "TestNativeRecipe.hpp"
#include "TestNativeProfiles.hpp"
#include "TestNativeRife.hpp"
#include "TestUpscalerCatalog.hpp"
#include "TestNativeStatus.hpp"
#include "TestPlaybackDiagnostics.hpp"
#include "TestPlaybackControls.hpp"
#include "TestSkipSegments.hpp"
#include "TestTimelineMarks.hpp"
#include "TestMediaInformation.hpp"
#include "TestHdrRenderContracts.hpp"
#include "TestPacingContract.hpp"
#include "TestVideoScaling.hpp"
#include "TestHoverPreview.hpp"
#include "TestQuickMenuModel.hpp"
#include "TestQuickIconProvider.hpp"
#include "TestNativeTypes.hpp"
#include "TestRuntimeSelection.hpp"
#include "native/bundle/NativePaths.hpp"
#ifdef MIKAI_WITH_MODEL_INSPECTION
#include "TestNativeCatalog.hpp"
#endif

#include <cstdio>
#include <vector>

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QFile>
#include <QtCore/QSet>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QStringList>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTemporaryFile>
#include <QtQuick/QSGRendererInterface>
#include <QtQuickControls2/QQuickStyle>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>

#ifdef Q_OS_WIN
#include <QtCore/qt_windows.h>
#endif

// Regression suites backed by their own runner functions rather than a
// main()-driven QObject, because they need per-suite setup/teardown around the
// QTest call. Declared here so kSuites and the executable set stay in one place.
int runTestDownloads(int argc, char** argv);
int runTestFeedRender(int argc, char** argv);
int runTestDiagnostics(int argc, char** argv);
int runTestApiClient(int argc, char** argv);
int runTestRunner(int argc, char** argv);

namespace {

constexpr const char* kSuites[] = {
    "TestAnimeJanaiRuntime",
    "TestRuntimeSelection", "TestNativeTypes", "TestNativeRecipe", "TestNativeProfiles", "TestNativeRife", "TestUpscalerCatalog",
    "TestNativeBundle", "TestNativePrepPlan", "TestNativeManifest", "TestNativeBuilder",
    "TestNativePreparationReferences", "TestNativeComponents", "TestNativeInstallRecovery", "TestNativeStoredModels", "TestNativePreparedPlan", "TestNativePlaybackController", "TestNativeStatus",
    "TestPlaybackDiagnostics", "TestPlaybackControls", "TestSkipSegments", "TestTimelineMarks",
    "TestMediaInformation",
    "TestHdrRenderContracts", "TestPacingContract", "TestVideoScaling", "TestHoverPreview",
    "TestQuickMenuModel", "TestQuickIconProvider",
    "TestNativePrefs",
    "TestNativeMenu", "TestNativeUserRecipes", "TestNativeAssets", "TestMpvAsync", "TestCompareGif",
    "TestCompareClip", "TestClipExport", "TestClipSizeEstimate", "TestCompareLoading", "TestComparePipeline",
#ifdef MIKAI_WITH_MODEL_INSPECTION
    "TestNativeCatalog",
#endif
    "TestJson", "TestModels", "TestReleases", "TestAnime4K", "TestBenchmarkReport", "TestComponentState",
    "TestI18n",
    "TestThemeIcons",
    "TestThemeRoles",
    "TestStreams", "TestPagers",
    "TestQualityCache", "TestRateLimiter", "TestWatchHistory", "TestFavouriteTeams",
    "TestPlaybackLink", "TestPlaybackSelection", "TestDownloads", "TestDiagnostics",
    "TestApiClient", "TestFeedRender", "TestUpdateFeed", "TestUpdateCheck", "TestPublicApiUi",
    "TestRunner",
    "TestLayering", "TestWindowRaise", "TestSystemIntegration", "TestCrashLog", "TestClipboard", "TestLiveOracle",
#ifdef Q_OS_WIN
    "TestWin32Support",
#endif
};

bool nativeFixtureRootIsSafe() {
  const QString path = QDir(QCoreApplication::applicationDirPath())
                           .filePath(QStringLiteral("native"));
  const QString resolvedRoot = QDir::cleanPath(mplayer::native::nativeRoot());
#ifdef Q_OS_WIN
  if (QString::compare(resolvedRoot, QDir::cleanPath(path), Qt::CaseInsensitive) != 0) {
#else
  if (resolvedRoot != QDir::cleanPath(path)) {
#endif
    std::fprintf(stderr,
                 "[mikai_tests] refusing native fixture mutation: resolved native root is not "
                 "the executable-adjacent native directory: %s\n",
                 qPrintable(resolvedRoot));
    return false;
  }
#ifdef Q_OS_WIN
  const DWORD attributes = GetFileAttributesW(
      reinterpret_cast<LPCWSTR>(path.utf16()));
  if (attributes == INVALID_FILE_ATTRIBUTES) {
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return true;
  } else if (!(attributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
             (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
    const QDir directory(path);
    if (directory.isReadable() &&
        directory.entryList(QDir::AllEntries | QDir::Hidden | QDir::System |
                            QDir::NoDotAndDotDot).isEmpty()) return true;
  }
#else
  const QFileInfo info(path);
  if (!info.exists() && !info.isSymLink()) return true;
  const QDir directory(path);
  if (info.isDir() && !info.isSymLink() && directory.isReadable() &&
      directory.entryList(QDir::AllEntries | QDir::Hidden | QDir::System |
                          QDir::NoDotAndDotDot).isEmpty()) return true;
#endif
  std::fprintf(stderr,
               "[mikai_tests] refusing native fixture mutation beside an existing or unsafe "
               "native tree: %s; run through CTest's isolated launcher instead\n",
               qPrintable(path));
  return false;
}

bool liveOracleAdmitted() {
  return qEnvironmentVariableIntValue("MIKAI_LIVE") == 1 &&
         !qEnvironmentVariable("MIKAI_API_KEY").isEmpty();
}

int runOne(const char* name, QObject* suite, const QStringList& arguments, bool admitted = true) {
  QStringList suiteArguments = arguments;
  QTemporaryFile report;
  const bool captureReport = !arguments.contains(QStringLiteral("-o"));
  if (captureReport) {
    if (!report.open()) {
      std::fprintf(stderr, "[mikai_tests] cannot create report for %s\n", name);
      return 2;
    }
    report.close();
    suiteArguments << QStringLiteral("-o") << report.fileName() + QStringLiteral(",txt");
  }
  const int rc = QTest::qExec(suite, suiteArguments);
  if (captureReport && rc != 0) {
    QFile output(report.fileName());
    if (output.open(QIODevice::ReadOnly)) {
      const QByteArray text = output.readAll();
      std::fwrite(text.constData(), 1, static_cast<size_t>(text.size()), stderr);
    } else {
      std::fprintf(stderr, "[mikai_tests] cannot read report for %s\n", name);
    }
  }
  const char* verdict = rc != 0 ? "FAIL" : (admitted ? "PASS" : "SKIP");
  std::fprintf(stderr, "[mikai_tests] %s: %s (rc=%d)\n", name, verdict, rc);
  std::fflush(stderr);
  return rc;
}

QString selectedSuite(const QStringList& arguments) {
  if (arguments.size() < 2) return {};
  const QString& candidate = arguments.at(1);
  for (const char* suite : kSuites) {
    if (candidate == QString::fromLatin1(suite)) return candidate;
  }
  return {};
}

}  // namespace

int main(int argc, char** argv) {
  // The pagers build real widgets; offscreen keeps ctest usable on a headless
  // agent without a desktop session.
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
  }
  // Every Quick window in this process draws through desktop OpenGL; it has to
  // be chosen before the application exists, as Qt refuses it afterwards.
  QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
  QQuickStyle::setStyle(QStringLiteral("Basic"));
  QApplication app(argc, argv);
  // Application names, settings paths and cwd do not change nativeRoot().
  // Refuse before constructing any suite or creating/writing any fixture.
  if (!nativeFixtureRootIsSafe()) return 2;
  QApplication::setApplicationName(QStringLiteral("mikai_tests"));
  QApplication::setOrganizationName(QStringLiteral("Mikai"));
  // This belongs to the runner, not whichever suite happens to run first.
  QStandardPaths::setTestModeEnabled(true);
  QTemporaryDir settingsDirectory;
  if (!settingsDirectory.isValid()) {
    std::fprintf(stderr, "[mikai_tests] cannot create isolated settings directory\n");
    return 2;
  }
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
  QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, settingsDirectory.path());


  // The isolated launcher forwards suite/QTest arguments unchanged. A safe
  // direct invocation can also select a suite: `./mikai_tests TestStreams`.
  QStringList arguments;
  arguments.reserve(argc + 1);
  arguments << QString::fromLocal8Bit(argv[0]);
  for (int i = 1; i < argc; ++i) {
    arguments << QString::fromLocal8Bit(argv[i]);
  }

  TestAnimeJanaiRuntime animeJanaiRuntime;
  TestRuntimeSelection runtimeSelection;
  TestNativeTypes nativeTypes;
  TestNativeRecipe nativeRecipe;
  TestNativeProfiles nativeProfiles;
  TestNativeRife nativeRife;
  TestUpscalerCatalog upscalerCatalog;
  TestNativeBundle nativeBundle;
  TestNativePrepPlan nativePrepPlan;
  TestNativeManifest nativeManifest;
  TestNativeBuilder nativeBuilder;
  TestNativePreparationReferences nativePreparationReferences;
  TestNativeComponents nativeComponents;
  TestNativeInstallRecovery nativeInstallRecovery;
  TestNativeStoredModels nativeStoredModels;
  TestNativePreparedPlan nativePreparedPlan;
  TestNativePlaybackController nativePlaybackController;
  TestNativeStatus nativeStatus;
  TestPlaybackDiagnostics playbackDiagnostics;
  TestPlaybackControls playbackControls;
  TestSkipSegments skipSegments;
  TestTimelineMarks timelineMarks;
  TestMediaInformation mediaInformation;
  TestHdrRenderContracts hdrRenderContracts;
  TestPacingContract pacingContract;
  TestVideoScaling videoScaling;
  TestHoverPreview hoverPreview;
  TestQuickMenuModel quickMenuModel;
  TestQuickIconProvider quickIconProvider;
  TestNativePrefs nativePrefs;
  TestNativeMenu nativeMenu;
  TestNativeUserRecipes nativeUserRecipes;
  TestNativeAssets nativeAssets;
  TestMpvAsync mpvAsync;
  TestCompareGif compareGif;
  TestCompareClip compareClip;
  TestClipExport clipExport;
  TestClipSizeEstimate clipSizeEstimate;
  TestCompareLoading compareLoading;
  TestComparePipeline comparePipeline;
#ifdef MIKAI_WITH_MODEL_INSPECTION
  TestNativeCatalog nativeCatalog;
#endif
  TestJson json;
  TestModels models;
  TestReleases releases;
  TestAnime4K anime4k;
  TestBenchmarkReport benchmarkReport;
  TestComponentState componentState;
  TestI18n i18n;
  TestThemeIcons themeIcons;
  TestThemeRoles themeRoles;
  TestStreams streams;
  TestPagers pagers;
  TestQualityCache qualityCache;
  TestWatchHistory watchHistory;
  TestFavouriteTeams favouriteTeams;
  TestPlaybackLink playbackLink;
  TestPlaybackSelection playbackSelection;
  TestRateLimiter rateLimiter;
  TestLayering layering;
  TestWindowRaise windowRaise;
#ifdef Q_OS_WIN
  TestWin32Support win32Support;
#endif
  TestClipboard clipboard;
  TestSystemIntegration systemIntegration;
  TestCrashLog crashLog;
  TestLiveOracle liveOracle;

  // A suite name on the command line runs only that suite; otherwise every
  // suite runs, because plain `mikai_tests` under ctest must exercise all of it.
  // QTest treats an unconsumed argv entry as a function name to run. A suite
  // name is ours, not its, so it is stripped before the suites see the list;
  // QTest still gets argv[0], which it requires.
  // Only the FIRST positional argument can be a suite selector. Later ones are
  // QTest's own (a function name, -v2, -o ...), and stripping a coincidence
  // there would silently unfilter the run: `-v2` is safe today only because no
  // suite is called that, which is luck, not a rule.
  //
  QStringList qtestArgs;
  qtestArgs.reserve(arguments.size());
  const QString selected = selectedSuite(arguments);
  if (arguments.size() > 1 && arguments.at(1).startsWith(QStringLiteral("Test")) &&
      selected.isEmpty()) {
    std::fprintf(stderr, "[mikai_tests] unknown suite: %s\n",
                 qPrintable(arguments.at(1)));
    return 2;
  }
  qtestArgs << arguments.first();
  for (int i = 1; i < arguments.size(); ++i) {
    if (i == 1 && !selected.isEmpty()) continue;
    qtestArgs << arguments.at(i);
  }
  const bool filtered = !selected.isEmpty();
  int failures = 0;
  // `admitted` carries a suite's own gate: false means the suite is about to
  // skip itself, and the verdict has to say so rather than claim a pass.
  QSet<QString> registered;
  QSet<QString> dispatched;
  for (const char* suite : kSuites) {
    const QString name = QString::fromLatin1(suite);
    if (registered.contains(name)) {
      std::fprintf(stderr, "[mikai_tests] %s: duplicate suite registration\n", suite);
      failures |= 1;
    } else {
      registered.insert(name);
    }
  }
  const auto recordDispatch = [&](const char* name) {
    const QString suite = QString::fromLatin1(name);
    if (!registered.contains(suite)) {
      std::fprintf(stderr, "[mikai_tests] %s: dispatched but not registered\n", name);
      failures |= 1;
    }
    if (dispatched.contains(suite)) {
      std::fprintf(stderr, "[mikai_tests] %s: dispatched more than once\n", name);
      failures |= 1;
    } else {
      dispatched.insert(suite);
    }
  };
  const auto run = [&](const char* name, QObject* suite, bool admitted) {
    recordDispatch(name);
    if (!filtered || selected == QString::fromLatin1(name)) {
      failures |= runOne(name, suite, qtestArgs, admitted);
    }
  };
  // Function-backed suites: the suite owns its own report capture and verdict
  // line, so this records the same execution evidence a QObject suite gets -
  // without it the name would be selectable but never run. The C-string vector
  // is rebuilt from qtestArgs so the wrapper sees QTest's arguments exactly as
  // a QObject suite does, with the suite selector already stripped out.
  std::vector<QByteArray> wrapperArgStorage;
  wrapperArgStorage.reserve(static_cast<size_t>(qtestArgs.size()));
  for (const QString& argument : qtestArgs) wrapperArgStorage.push_back(argument.toLocal8Bit());
  std::vector<char*> wrapperArgv;
  wrapperArgv.reserve(wrapperArgStorage.size() + 1);
  for (QByteArray& storage : wrapperArgStorage) wrapperArgv.push_back(storage.data());
  wrapperArgv.push_back(nullptr);
  // Wrapper suites own their report capture; the verdict line is the runner's to
  // write, exactly as for an object suite. Without it a wrapper suite runs
  // silently: a pass is indistinguishable from a suite that never executed, which
  // is what hid TestFeedRender's results.
  const auto runWrapper = [&](const char* name, int (*wrapper)(int, char**)) {
    recordDispatch(name);
    if (!filtered || selected == QString::fromLatin1(name)) {
      const int rc = wrapper(static_cast<int>(qtestArgs.size()), wrapperArgv.data());
      failures |= rc;
      const char* verdict = rc != 0 ? "FAIL" : "PASS";
      std::fprintf(stderr, "[mikai_tests] %s: %s (rc=%d)\n", name, verdict, rc);
      std::fflush(stderr);
    }
  };
  run("TestAnimeJanaiRuntime", &animeJanaiRuntime, true);
  run("TestRuntimeSelection", &runtimeSelection, true);
  run("TestNativeTypes", &nativeTypes, true);
  run("TestNativeRecipe", &nativeRecipe, true);
  run("TestNativeProfiles", &nativeProfiles, true);
  run("TestNativeRife", &nativeRife, true);
  run("TestUpscalerCatalog", &upscalerCatalog, true);
  run("TestNativeBundle", &nativeBundle, true);
  run("TestNativePrepPlan", &nativePrepPlan, true);
  run("TestNativeManifest", &nativeManifest, true);
  run("TestNativePreparationReferences", &nativePreparationReferences, true);
  run("TestNativeComponents", &nativeComponents, true);
  run("TestNativeInstallRecovery", &nativeInstallRecovery, true);
  run("TestNativeStoredModels", &nativeStoredModels, true);
  run("TestNativeBuilder", &nativeBuilder, true);
  run("TestNativePreparedPlan", &nativePreparedPlan, true);
  run("TestNativePlaybackController", &nativePlaybackController, true);
  run("TestNativeStatus", &nativeStatus, true);
  run("TestPlaybackDiagnostics", &playbackDiagnostics, true);
  run("TestPlaybackControls", &playbackControls, true);
  run("TestSkipSegments", &skipSegments, true);
  run("TestTimelineMarks", &timelineMarks, true);
  run("TestMediaInformation", &mediaInformation, true);
  run("TestHdrRenderContracts", &hdrRenderContracts, true);
  run("TestPacingContract", &pacingContract, true);
  run("TestVideoScaling", &videoScaling, true);
  run("TestHoverPreview", &hoverPreview, true);
  run("TestQuickMenuModel", &quickMenuModel, true);
  run("TestQuickIconProvider", &quickIconProvider, true);
  run("TestNativePrefs", &nativePrefs, true);
  run("TestNativeMenu", &nativeMenu, true);
  run("TestNativeUserRecipes", &nativeUserRecipes, true);
  run("TestNativeAssets", &nativeAssets, true);
  run("TestMpvAsync", &mpvAsync, true);
  run("TestCompareGif", &compareGif, true);
  run("TestCompareClip", &compareClip, true);
  run("TestClipExport", &clipExport, true);
  run("TestClipSizeEstimate", &clipSizeEstimate, true);
  run("TestCompareLoading", &compareLoading, true);
  run("TestComparePipeline", &comparePipeline, true);
  // TestCrashLog runs before the wrapper suites: its pre-install slots need
  // a process in which no suite has installed the crash log yet
  // (TestDiagnostics installs it), and the skip guards are the fallback if
  // that ordering ever changes.
  run("TestCrashLog", &crashLog, true);
  runWrapper("TestDownloads", runTestDownloads);
  runWrapper("TestDiagnostics", runTestDiagnostics);
  runWrapper("TestApiClient", runTestApiClient);
  runWrapper("TestFeedRender", runTestFeedRender);
  runWrapper("TestUpdateFeed", runTestUpdateFeed);
  runWrapper("TestUpdateCheck", runTestUpdateCheck);
  runWrapper("TestPublicApiUi", runTestPublicApiUi);
  runWrapper("TestRunner", runTestRunner);
#ifdef MIKAI_WITH_MODEL_INSPECTION
  run("TestNativeCatalog", &nativeCatalog, true);
#endif
  run("TestJson", &json, true);
  run("TestModels", &models, true);
  run("TestReleases", &releases, true);
  run("TestAnime4K", &anime4k, true);
  run("TestBenchmarkReport", &benchmarkReport, true);
  run("TestComponentState", &componentState, true);
  run("TestI18n", &i18n, true);
  run("TestThemeIcons", &themeIcons, true);
  run("TestThemeRoles", &themeRoles, true);
  run("TestStreams", &streams, true);
  run("TestPagers", &pagers, true);
  run("TestQualityCache", &qualityCache, true);
  run("TestWatchHistory", &watchHistory, true);
  run("TestFavouriteTeams", &favouriteTeams, true);
  run("TestPlaybackLink", &playbackLink, true);
  run("TestPlaybackSelection", &playbackSelection, true);
  run("TestRateLimiter", &rateLimiter, true);
  run("TestLayering", &layering, true);
  run("TestSystemIntegration", &systemIntegration, true);
  run("TestWindowRaise", &windowRaise, true);
#ifdef Q_OS_WIN
  run("TestWin32Support", &win32Support, true);
#endif
  run("TestClipboard", &clipboard, true);
  // Last, and off unless MIKAI_LIVE=1 with a key: it needs the network and the
  // quota, and a hermetic run must not be recorded as having exercised either.
  run("TestLiveOracle", &liveOracle, liveOracleAdmitted());

  // Every registered suite must have exactly one dispatch entry, and every
  // dispatch entry must be registered. Check on filtered runs too: dispatches
  // are recorded before the selected suite is invoked, so suite-only ctest
  // entries still continuously validate the whole executable registry.
  for (const QString& suite : registered) {
    if (dispatched.contains(suite)) continue;
    std::fprintf(stderr, "[mikai_tests] %s: registered but never dispatched\n",
                 qPrintable(suite));
    failures |= 1;
  }
  return failures;
}
