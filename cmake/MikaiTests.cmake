# CMake contract tests, test launcher, and hermetic Qt Test suite (mikai_tests).

# Launcher process-lifetime contracts are meaningful on both Windows and Linux.
set(MIKAI_TEST_QT_PLUGIN_DIR "${MIKAI_QT_PREFIX}/plugins")
if(NOT IS_DIRECTORY "${MIKAI_TEST_QT_PLUGIN_DIR}/platforms" AND NOT WIN32)
  get_filename_component(_mikai_distro_qt_plugins
    "${Qt6_DIR}/../../qt6/plugins" ABSOLUTE)
  if(IS_DIRECTORY "${_mikai_distro_qt_plugins}/platforms")
    set(MIKAI_TEST_QT_PLUGIN_DIR "${_mikai_distro_qt_plugins}")
  endif()
endif()

# Test runtime and scratch selection.
#
# Windows test children are MinGW binaries and must load the runtime of the
# compiler that built them: other GCC installations on PATH ship identically
# named DLLs, and a child importing an entry point the wrong build lacks dies
# with 0xc0000139 before main. The launcher stages the runtime trio from
# --toolchain-bin-dir next to the staged executable, where the loader looks
# first. The historical default is the compiler's own directory. This
# workstation's compiler directory is not a complete runtime (its
# libstdc++-6.dll lives in the Qt SDK bin that the passing runs use), so the
# provider is an explicit, validated cache value instead of a PATH guess:
#
#   cmake --preset release -DMIKAI_TEST_RUNTIME_BIN_DIR=C:/qt/6.12.0/mingw_64/bin
#
# Every provider (named or derived) must contain the whole trio; a partial one
# refuses configuration rather than dying in the first test. Nothing is copied
# into the toolchain and no system runtime is substituted for it.
# One quoted docstring per cache set: set(... CACHE PATH "a" "b") appends the
# extra arguments to the value instead of joining them into the help text.
string(CONCAT _mikai_test_runtime_bin_dir_doc
  "Windows MinGW runtime directory staged for test children "
  "(libstdc++-6.dll, libgcc_s_seh-1.dll, libwinpthread-1.dll). Empty derives it "
  "from the compiler that builds the tests.")
set(MIKAI_TEST_RUNTIME_BIN_DIR "" CACHE PATH "${_mikai_test_runtime_bin_dir_doc}")
unset(_mikai_test_runtime_bin_dir_doc)

# The test launcher creates one owned QTemporaryDir beneath this parent per run
# and removes only that directory. The default stays under the build tree, so
# ordinary hosts need no configuration. Linux verification on a filesystem that
# cannot honour the chmod/ownership/inotify assumptions of the runtime suites
# (WSL /mnt/* DrvFS) points it at a native filesystem directory instead:
#
#   cmake --preset linux-release -DMIKAI_TEST_SCRATCH_ROOT=/tmp/mikai-tests
string(CONCAT _mikai_test_scratch_root_doc
  "Parent directory for the test launcher's owned scratch runs. Must be an "
  "absolute path on a filesystem that honours POSIX chmod/inotify (on WSL, "
  "e.g. /tmp, never /mnt/<drive>).")
set(MIKAI_TEST_SCRATCH_ROOT "${CMAKE_BINARY_DIR}/_test-runs" CACHE PATH
  "${_mikai_test_scratch_root_doc}")
unset(_mikai_test_scratch_root_doc)
if(NOT IS_ABSOLUTE "${MIKAI_TEST_SCRATCH_ROOT}")
  message(FATAL_ERROR
    "MIKAI_TEST_SCRATCH_ROOT must be an absolute path (got "
    "${MIKAI_TEST_SCRATCH_ROOT}); the launcher creates its owned run directory "
    "beneath it and ctest's working directory must not decide the location.")
endif()

add_executable(mikai_test_launcher cmake/MikaiTestLauncher.cpp)
target_link_libraries(mikai_test_launcher PRIVATE Qt6::Core)
add_dependencies(mikai_test_launcher mikai_launcher_child)

add_test(NAME LauncherContracts
  COMMAND ${CMAKE_COMMAND}
    -DFIXTURE_EXE=$<TARGET_FILE:mikai_launcher_child>
    -DLAUNCHER_EXE=$<TARGET_FILE:mikai_test_launcher>
    -DSHADERS_DIR=${MIKAI_ANIME4K_SHADERS_DIR}
    -DMPV_MODULE=${MIKAI_SELECTED_MPV_MODULE}
    -DMPV_RUNTIME_DIR=${MIKAI_SELECTED_MPV_DEPENDENCY_ROOT}
    -DQT_BIN_DIR=$<TARGET_FILE_DIR:Qt6::Core>
    -DQT_PLUGIN_DIR=${MIKAI_TEST_QT_PLUGIN_DIR}
    -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
    -P ${CMAKE_SOURCE_DIR}/tests/cmake/LauncherContracts.cmake
  WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
)
set_tests_properties(LauncherContracts PROPERTIES
  TIMEOUT 180
  ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
)

if(WIN32)
  set(MIKAI_DIST_CONTRACT_PE_SOURCE "${CMAKE_SOURCE_DIR}/dist-mikai/libwinpthread-1.dll"
    CACHE FILEPATH
    "Genuine read-only x64 PE DLL the DistContracts script re-uses as its archive member"
  )
  set(dist_contract_pe_args)
  if(MIKAI_DIST_CONTRACT_PE_SOURCE AND EXISTS "${MIKAI_DIST_CONTRACT_PE_SOURCE}")
    list(APPEND dist_contract_pe_args
      -DDIST_CONTRACT_PE_SOURCE=${MIKAI_DIST_CONTRACT_PE_SOURCE})
  endif()
  add_test(NAME DistContracts
    COMMAND ${CMAKE_COMMAND}
      -DDIST_CONTRACT_PROJECT=ON
      -DDIST_CONTRACT_SCRIPT=${CMAKE_SOURCE_DIR}/cmake/dist.cmake
      ${dist_contract_pe_args}
      -P ${CMAKE_SOURCE_DIR}/tests/cmake/DistContracts.cmake
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
  )
  set_tests_properties(DistContracts PROPERTIES TIMEOUT 300)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_test(NAME LinuxPackageContracts
    COMMAND ${CMAKE_COMMAND}
      -DBUILD_DIR=${CMAKE_BINARY_DIR}
      -DPACKAGE_SCRIPT=${CMAKE_SOURCE_DIR}/packaging/linux/Package.cmake
      -P ${CMAKE_SOURCE_DIR}/tests/cmake/LinuxPackageContracts.cmake
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
  )
  set_tests_properties(LinuxPackageContracts PROPERTIES TIMEOUT 360)
endif()

# T-419: provenance/pin lockstep. The mpv archive pin in FindOrFetchMpv.cmake
# and the hand-curated provenance JSON in packaging/provenance/ must move
# together; nothing else in the tree cross-checks them, and a pin bump that
# misses the JSON (or the reverse) ships a provenance record describing a
# runtime the build never used. The check is registered unconditionally: it
# parses two source files, needs neither probes nor Qt, and runs on any
# platform's ctest. CI reaches it through the plain ctest invocation in
# packaging/ci/build.py (which runs every registered entry), so no separate
# wiring exists or is needed.
find_program(MIKAI_PYTHON3_EXECUTABLE NAMES python3 python)
if(MIKAI_PYTHON3_EXECUTABLE)
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_test(NAME LinuxPackagingDriverContracts
      COMMAND "${CMAKE_COMMAND}" -E env "CMAKE=${CMAKE_COMMAND}"
        "${MIKAI_PYTHON3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/packaging/ci/test_linux_packaging.py"
    )
    set_tests_properties(LinuxPackagingDriverContracts PROPERTIES TIMEOUT 120)
  endif()
  add_custom_target(check_translations
    COMMAND "${MIKAI_PYTHON3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/packaging/ci/check_translations.py"
      --catalog "${CMAKE_SOURCE_DIR}/translations/mikai_uk.ts"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    VERBATIM
  )
  add_test(NAME mikai_translation_completeness
    COMMAND "${MIKAI_PYTHON3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/packaging/ci/check_translations.py"
      --catalog "${CMAKE_SOURCE_DIR}/translations/mikai_uk.ts"
  )
  set_tests_properties(mikai_translation_completeness PROPERTIES
    TIMEOUT 120
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  )
  add_test(NAME mikai_provenance_check
    COMMAND "${MIKAI_PYTHON3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/packaging/ci/check_provenance.py"
      --source-root "${CMAKE_SOURCE_DIR}"
  )
  set_tests_properties(mikai_provenance_check PROPERTIES
    TIMEOUT 120
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  )
else()
  message(STATUS "mikai_provenance_check and translation completeness check are not registered: "
    "no Python 3 interpreter found")
endif()

# The Anime4K shader set is staged from one pinned upstream commit; a locally
# edited, unlisted or missing shader would ship a chain the manifest no longer
# describes. This check is CMake-only, so it is registered on every host.
add_test(NAME mikai_anime4k_shaders
  COMMAND "${CMAKE_COMMAND}"
    "-DMODE=check"
    "-DMANIFEST=${MIKAI_ANIME4K_MANIFEST}"
    "-DSHADERS_DIR=${MIKAI_ANIME4K_SHADERS_DIR}"
    -P "${CMAKE_SOURCE_DIR}/cmake/FetchAnime4K.cmake"
)
set_tests_properties(mikai_anime4k_shaders PROPERTIES
  TIMEOUT 120
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
)

if(MIKAI_BUILD_PROBES)
  add_test(NAME NativeStageContracts
    COMMAND ${CMAKE_COMMAND}
      -DAJI_STAGE_CONTRACT_PROJECT=ON
      -DAJI_STAGE_HELPER=${CMAKE_SOURCE_DIR}/native/cmake/StageInference.cmake
      -P ${CMAKE_SOURCE_DIR}/tests/cmake/NativeStageContracts.cmake
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
  )
  set_tests_properties(NativeStageContracts PROPERTIES TIMEOUT 300)

  add_library(mikai_test_aji_dispatcher SHARED EXCLUDE_FROM_ALL
    ${CMAKE_SOURCE_DIR}/tests/fixtures/aji_dispatcher_fixture.cpp
  )
  if(WIN32)
    set_target_properties(mikai_test_aji_dispatcher PROPERTIES
      PREFIX ""
      OUTPUT_NAME "aji"
      SUFFIX ".dll"
    )
  endif()

  add_executable(mikai_tests

    tests/cpp/main.cpp
    tests/cpp/TestSupport.hpp
    tests/fixtures/IdentityOnnxFixture.hpp
    # Backend domain & transport suites
    tests/cpp/backend/TestApiClient.hpp
    tests/cpp/backend/TestApiClient.cpp
    tests/cpp/backend/TestDiagnostics.hpp
    tests/cpp/backend/TestDiagnostics.cpp
    tests/cpp/backend/TestDownloads.hpp
    tests/cpp/backend/TestDownloads.cpp
    tests/cpp/backend/TestJson.hpp
    tests/cpp/backend/TestJson.cpp
    tests/cpp/backend/TestLiveOracle.hpp
    tests/cpp/backend/TestLiveOracle.cpp
    tests/cpp/backend/TestModels.hpp
    tests/cpp/backend/TestModels.cpp
    tests/cpp/backend/TestRateLimiter.hpp
    tests/cpp/backend/TestRateLimiter.cpp
    tests/cpp/backend/TestReleases.hpp
    tests/cpp/backend/TestReleases.cpp
    tests/cpp/backend/TestUpdateFeed.hpp
    tests/cpp/backend/TestUpdateFeed.cpp
    tests/cpp/backend/TestUpdateCheck.hpp
    tests/cpp/backend/TestUpdateCheck.cpp
    tests/cpp/backend/TestStreams.hpp
    tests/cpp/backend/TestStreams.cpp
    # Player & shader suites
    tests/cpp/player/TestAnime4K.hpp
    tests/cpp/player/TestAnime4K.cpp
    tests/cpp/player/TestMpvAsync.hpp
    tests/cpp/player/TestMpvAsync.cpp
    tests/cpp/player/TestCompareGif.hpp
    tests/cpp/player/TestCompareGif.cpp
    tests/cpp/player/TestCompareClip.hpp
    tests/cpp/player/TestCompareClip.cpp
    tests/cpp/player/TestClipExport.hpp
    tests/cpp/player/TestClipExport.cpp
    tests/cpp/player/TestClipSizeEstimate.hpp
    tests/cpp/player/TestClipSizeEstimate.cpp
    tests/cpp/player/TestCompareLoading.hpp
    tests/cpp/player/TestCompareLoading.cpp
    tests/cpp/player/TestComparePipeline.hpp
    tests/cpp/player/TestComparePipeline.cpp
    tests/cpp/player/TestPlaybackDiagnostics.hpp
    tests/cpp/player/TestPlaybackDiagnostics.cpp
    tests/cpp/player/TestPlaybackControls.hpp
    tests/cpp/player/TestPlaybackControls.cpp
    tests/cpp/player/TestSkipSegments.hpp
    tests/cpp/player/TestSkipSegments.cpp
    tests/cpp/player/TestTimelineMarks.hpp
    tests/cpp/player/TestTimelineMarks.cpp
    tests/cpp/player/TestMediaInformation.hpp
    tests/cpp/player/TestMediaInformation.cpp
    tests/cpp/player/TestHdrRenderContracts.hpp
    tests/cpp/player/TestHdrRenderContracts.cpp
    tests/cpp/player/TestPacingContract.hpp
    tests/cpp/player/TestPacingContract.cpp
    tests/cpp/player/TestVideoScaling.hpp
    tests/cpp/player/TestVideoScaling.cpp
    tests/cpp/player/TestHoverPreview.hpp
    tests/cpp/player/TestHoverPreview.cpp
    # Native Quick player module suites
    tests/cpp/player/TestQuickMenuModel.hpp
    tests/cpp/player/TestQuickMenuModel.cpp
    tests/cpp/player/TestQuickIconProvider.hpp
    tests/cpp/player/TestQuickIconProvider.cpp
    # Native bundle, component, model, preparation & status suites
    tests/cpp/native/TestAnimeJanaiRuntime.hpp
    tests/cpp/native/TestAnimeJanaiRuntime.cpp
    tests/cpp/native/TestNativeAssets.hpp
    tests/cpp/native/TestNativeAssets.cpp
    tests/cpp/native/TestNativeBuilder.hpp
    tests/cpp/native/TestNativeBuilder.cpp
    tests/cpp/native/TestNativeBundle.hpp
    tests/cpp/native/TestNativeBundle.cpp
    tests/cpp/native/TestNativeComponents.hpp
    tests/cpp/native/TestNativeComponents.cpp
    tests/cpp/native/TestNativeInstallRecovery.hpp
    tests/cpp/native/TestNativeInstallRecovery.cpp
    tests/cpp/native/TestNativeManifest.hpp
    tests/cpp/native/TestNativeManifest.cpp
    tests/cpp/native/TestNativeMenu.hpp
    tests/cpp/native/TestNativeMenu.cpp
    tests/cpp/native/TestNativePlaybackController.hpp
    tests/cpp/native/TestNativePlaybackController.cpp
    tests/cpp/native/TestNativePrefs.hpp
    tests/cpp/native/TestNativePrefs.cpp
    tests/cpp/native/TestNativePreparationReferences.hpp
    tests/cpp/native/TestNativePreparationReferences.cpp
    tests/cpp/native/TestNativePreparedPlan.hpp
    tests/cpp/native/TestNativePreparedPlan.cpp
    tests/cpp/native/TestNativePrepPlan.hpp
    tests/cpp/native/TestNativePrepPlan.cpp
    tests/cpp/native/TestNativeProfiles.hpp
    tests/cpp/native/TestNativeProfiles.cpp
    tests/cpp/native/TestNativeRecipe.hpp
    tests/cpp/native/TestNativeRecipe.cpp
    tests/cpp/native/TestNativeRife.hpp
    tests/cpp/native/TestNativeRife.cpp
    tests/cpp/native/TestUpscalerCatalog.hpp
    tests/cpp/native/TestUpscalerCatalog.cpp
    tests/cpp/native/TestNativeStatus.hpp
    tests/cpp/native/TestNativeStatus.cpp
    tests/cpp/native/TestNativeStoredModels.hpp
    tests/cpp/native/TestNativeStoredModels.cpp
    tests/cpp/native/TestNativeTypes.hpp
    tests/cpp/native/TestNativeTypes.cpp
    tests/cpp/native/TestNativeUserRecipes.hpp
    tests/cpp/native/TestNativeUserRecipes.cpp
    tests/cpp/native/TestRuntimeSelection.hpp
    tests/cpp/native/TestRuntimeSelection.cpp
    # Application, UI, threading & architecture layering suites
    tests/cpp/app/TestComponentState.hpp
    tests/cpp/app/TestComponentState.cpp
    tests/cpp/app/TestBenchmarkReport.hpp
    tests/cpp/app/TestBenchmarkReport.cpp
    tests/cpp/app/TestFeedRender.hpp
    tests/cpp/app/TestFeedRender.cpp
    tests/cpp/app/TestPublicApiUi.hpp
    tests/cpp/app/TestPublicApiUi.cpp
    tests/cpp/app/TestI18n.hpp
    tests/cpp/app/TestI18n.cpp
    tests/cpp/app/TestThemeIcons.hpp
    tests/cpp/app/TestThemeIcons.cpp
    tests/cpp/app/TestThemeRoles.hpp
    tests/cpp/app/TestThemeRoles.cpp
    tests/cpp/app/TestLayering.hpp
    tests/cpp/app/TestLayering.cpp
    tests/cpp/app/TestPagers.hpp
    tests/cpp/app/TestPagers.cpp
    tests/cpp/app/TestQualityCache.hpp
    tests/cpp/app/TestQualityCache.cpp
    tests/cpp/app/TestRunner.hpp
    tests/cpp/app/TestRunner.cpp
    tests/cpp/app/TestWatchHistory.hpp
    tests/cpp/app/TestWatchHistory.cpp
    tests/cpp/app/TestFavouriteTeams.hpp
    tests/cpp/app/TestFavouriteTeams.cpp
    tests/cpp/app/TestPlaybackLink.hpp
    tests/cpp/app/TestPlaybackLink.cpp
    tests/cpp/app/TestPlaybackSelection.hpp
    tests/cpp/app/TestPlaybackSelection.cpp
    tests/cpp/app/TestSystemIntegration.hpp
    tests/cpp/app/TestSystemIntegration.cpp
    tests/cpp/app/TestCrashLog.hpp
    tests/cpp/app/TestCrashLog.cpp
    tests/cpp/app/TestWindowRaise.hpp
    tests/cpp/app/TestWindowRaise.cpp
  )
  if(MIKAI_WITH_MODEL_INSPECTION)
    target_sources(mikai_tests PRIVATE
      tests/cpp/native/TestNativeCatalog.hpp
      tests/cpp/native/TestNativeCatalog.cpp
    )
    target_link_libraries(mikai_tests PRIVATE mikai_model_inspection)
    target_compile_definitions(mikai_tests PRIVATE MIKAI_WITH_MODEL_INSPECTION=1)
  endif()
  # P2-11: Windows-only suite — Win32Support.hpp is empty outside Q_OS_WIN,
  # so the files enter the build on Windows only (same shape as the
  # model-inspection suite above).
  if(WIN32)
    target_sources(mikai_tests PRIVATE
      tests/cpp/app/TestWin32Support.hpp
      tests/cpp/app/TestWin32Support.cpp
    )
  endif()
  set_target_properties(mikai_tests PROPERTIES AUTOMOC ON)
  target_include_directories(mikai_tests PRIVATE
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/tests/cpp
    ${CMAKE_SOURCE_DIR}/tests/cpp/backend
    ${CMAKE_SOURCE_DIR}/tests/cpp/native
    ${CMAKE_SOURCE_DIR}/tests/cpp/player
    ${CMAKE_SOURCE_DIR}/tests/cpp/app
  )
  target_compile_definitions(mikai_tests PRIVATE
    MIKAI_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
  )
  target_link_libraries(mikai_tests PRIVATE mikai_player mikai_app mikai_backend
    mikai_player_quick Qt6::Test Qt6::Widgets Qt6::Quick Qt6::QuickControls2 Qt6::Qml)
  mikai_add_player_app_module(mikai_tests)
  if(TARGET mikai_test_aji_dispatcher)
    add_dependencies(mikai_tests mikai_test_aji_dispatcher)
    target_compile_definitions(mikai_tests PRIVATE
      MIKAI_TEST_AJI_DISPATCHER="$<TARGET_FILE:mikai_test_aji_dispatcher>"
    )
  endif()
  add_dependencies(mikai_tests mikai_test_launcher)

  if(TARGET release_translations)
    add_dependencies(mikai_tests release_translations)
    qt_add_resources(mikai_tests "test_translations"
      PREFIX "/i18n"
      BASE "${CMAKE_BINARY_DIR}"
      FILES "${CMAKE_BINARY_DIR}/mikai_uk.qm"
    )
    target_compile_definitions(mikai_tests PRIVATE
      MIKAI_UK_CATALOG_PATH="${CMAKE_BINARY_DIR}/mikai_uk.qm"
    )
  endif()

  add_dependencies(mikai_tests mikai_shader_deployment)

  # The Windows test child must load the MinGW runtime of the toolchain that
  # built it (Tools\mingw1310_64\bin on CI). Other GCC builds ship identically
  # named DLLs — Git for Windows' ucrt64 runtime precedes the toolchain bin in
  # PATH — and a test binary importing an entry point the wrong build does not
  # export dies with 0xc0000139 before main. The launcher stages the
  # toolchain's trio next to the staged executable, where the loader looks
  # first. Empty on Linux and when the compiler is not a path; the launcher
  # then keeps its previous behaviour.
  #
  # MIKAI_TEST_RUNTIME_BIN_DIR names the provider explicitly when the compiler
  # directory is not a complete runtime. It is validated here (whole trio
  # present) so a wrong provider fails configuration with the missing names
  # instead of dying in child startup, and the value is the single directory
  # handed to the launcher: no PATH lookup, no recursive/system fallback.
  set(_mikai_toolchain_bin_args)
  if(WIN32)
    set(_mikai_runtime_provider_named FALSE)
    if(MIKAI_TEST_RUNTIME_BIN_DIR)
      set(_mikai_toolchain_bin_dir "${MIKAI_TEST_RUNTIME_BIN_DIR}")
      set(_mikai_runtime_provider_named TRUE)
    else()
      get_filename_component(_mikai_toolchain_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    endif()
    if(_mikai_toolchain_bin_dir)
      if(_mikai_runtime_provider_named)
        get_filename_component(_mikai_toolchain_bin_dir
          "${_mikai_toolchain_bin_dir}" ABSOLUTE)
      endif()
      set(_mikai_runtime_missing_dlls)
      foreach(_mikai_runtime_dll IN ITEMS
          libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        if(NOT EXISTS "${_mikai_toolchain_bin_dir}/${_mikai_runtime_dll}")
          list(APPEND _mikai_runtime_missing_dlls "${_mikai_runtime_dll}")
        endif()
      endforeach()
      if(_mikai_runtime_missing_dlls)
        string(REPLACE ";" ", " _mikai_runtime_missing_text
          "${_mikai_runtime_missing_dlls}")
        if(_mikai_runtime_provider_named)
          message(FATAL_ERROR
            "MIKAI_TEST_RUNTIME_BIN_DIR (${_mikai_toolchain_bin_dir}) is missing "
            "${_mikai_runtime_missing_text}. Point it at the MinGW bin directory "
            "that provides the runtime the tests load (for a Qt kit build, the "
            "kit's own bin next to Qt6Core.dll), e.g. "
            "-DMIKAI_TEST_RUNTIME_BIN_DIR=<qt>/bin.")
        else()
          message(FATAL_ERROR
            "The Windows test runtime provider derived from the compiler "
            "(${_mikai_toolchain_bin_dir}) is missing "
            "${_mikai_runtime_missing_text}. This compiler directory is not a "
            "complete runtime; name the directory that has the matching trio "
            "explicitly with -DMIKAI_TEST_RUNTIME_BIN_DIR=<dir> (for a Qt kit "
            "build, the kit's bin next to Qt6Core.dll).")
        endif()
      endif()
      set(_mikai_toolchain_bin_args --toolchain-bin-dir "${_mikai_toolchain_bin_dir}")
    endif()
  endif()

  set(_mikai_tests_launcher_args
    "$<TARGET_FILE:mikai_tests>"
    "${MIKAI_ANIME4K_SHADERS_DIR}"
    "${MIKAI_SELECTED_MPV_MODULE}"
    "$<TARGET_FILE_DIR:Qt6::Core>"
    "${MIKAI_TEST_QT_PLUGIN_DIR}"
    "${MIKAI_TEST_SCRATCH_ROOT}"
  )
  if(MIKAI_SELECTED_MPV_BUNDLED)
    list(APPEND _mikai_tests_launcher_args
      --mpv-runtime-dir "${MIKAI_SELECTED_MPV_DEPENDENCY_ROOT}")
  endif()
  list(APPEND _mikai_tests_launcher_args ${_mikai_toolchain_bin_args})
  add_test(NAME mikai_tests COMMAND mikai_test_launcher
    ${_mikai_tests_launcher_args}
  )
  # The plain entry stays the "run everything" contract for local use
  # (`ctest -R ^mikai_tests$`, the docs' plain `ctest`). CI excludes it through
  # the mikai_tests_blob label (see packaging/ci/build.py) so the per-suite
  # entries below are what a hermetic CI run actually exercises; a hard crash
  # in one suite can then no longer hide the rest.
  set_tests_properties(mikai_tests PROPERTIES
    TIMEOUT 900
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
    LABELS "mikai_tests_blob"
  )

  # Separate entries ensure a failure in one suite does not hide later suites.
  set(MIKAI_TEST_SUITES
    TestAnimeJanaiRuntime
    TestRuntimeSelection
    TestNativeTypes
    TestNativeRecipe
    TestNativeProfiles
    TestNativeRife
    TestUpscalerCatalog
    TestNativeBundle
    TestNativePrepPlan
    TestNativeManifest
    TestNativeBuilder
    TestNativePreparationReferences
    TestNativeComponents
    TestNativeInstallRecovery
    TestComponentState
    TestNativeStoredModels
    TestNativePreparedPlan
    TestNativePlaybackController
    TestNativeStatus
    TestPlaybackDiagnostics
    TestPlaybackControls
    TestSkipSegments
    TestTimelineMarks
    TestMediaInformation
    TestHdrRenderContracts
    TestPacingContract
    TestVideoScaling
    TestHoverPreview
    TestQuickMenuModel
    TestQuickIconProvider
    TestNativePrefs
    TestNativeMenu
    TestNativeUserRecipes
    TestNativeAssets
    TestMpvAsync
    TestCompareGif
    TestCompareClip
    TestClipExport
    TestClipSizeEstimate
    TestCompareLoading
    TestComparePipeline
    TestJson
    TestModels
    TestReleases
    TestAnime4K
    TestBenchmarkReport
    TestI18n
    TestThemeIcons
    TestThemeRoles
    TestStreams
    TestPagers
    TestQualityCache
    TestRateLimiter
    TestWatchHistory
    TestFavouriteTeams
    TestPlaybackLink
    TestPlaybackSelection
    TestDownloads
    TestDiagnostics
    TestApiClient
    TestFeedRender
    TestUpdateFeed
    TestUpdateCheck
    TestPublicApiUi
    TestRunner
    TestLayering
    TestWindowRaise
    TestSystemIntegration
    TestCrashLog
    TestClipboard
    TestLiveOracle
  )
  # Order in the list is cosmetic (every entry runs exactly one suite); the
  # conditional native suite is appended rather than spliced into position.
  if(MIKAI_WITH_MODEL_INSPECTION)
    list(APPEND MIKAI_TEST_SUITES TestNativeCatalog)
  endif()
  if(WIN32)
    list(APPEND MIKAI_TEST_SUITES TestWin32Support)
  endif()
  option(MIKAI_TEST_NATIVE_QPA
    "Run player/window test suites with a native Qt platform and software OpenGL" OFF)
  set(MIKAI_TEST_NATIVE_QPA_SUITES
    TestPlaybackControls
    TestVideoScaling
    TestSkipSegments
    TestTimelineMarks
    TestHoverPreview
    TestClipExport
    TestCompareLoading
    TestComparePipeline
    TestPublicApiUi
    TestWindowRaise
  )
  if(WIN32)
    set(_mikai_native_qpa_environment "QT_QPA_PLATFORM=windows;QT_OPENGL=software")
  else()
    set(_mikai_native_qpa_environment "QT_QPA_PLATFORM=xcb;LIBGL_ALWAYS_SOFTWARE=1")
  endif()
  foreach(_mikai_suite IN LISTS MIKAI_TEST_SUITES)
    add_test(NAME mikai_tests_${_mikai_suite}
      COMMAND mikai_test_launcher ${_mikai_tests_launcher_args} ${_mikai_suite})
    set_tests_properties(mikai_tests_${_mikai_suite} PROPERTIES
      TIMEOUT 900
      ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
      LABELS "mikai_tests_suite"
    )
    if(MIKAI_TEST_NATIVE_QPA AND _mikai_suite IN_LIST MIKAI_TEST_NATIVE_QPA_SUITES)
      set_tests_properties(mikai_tests_${_mikai_suite} PROPERTIES
        ENVIRONMENT "${_mikai_native_qpa_environment}"
      )
    endif()
  endforeach()
  # The icon suite traces paint commands from a real window, and a window only
  # carries a fractional ratio under a fractional screen: the platform plugins
  # report 1.0 without this override. The case skips with that reason when the
  # aggregate blob entry, which carries no environment of its own, runs it.
  set_tests_properties(mikai_tests_TestThemeIcons PROPERTIES
    ENVIRONMENT "QT_SCALE_FACTOR=1.25"
  )
  add_dependencies(mikai_tests mikai_bundle)
  set(_mikai_bundle_cli_args
    -DBUNDLE_TOOL=$<TARGET_FILE:mikai_bundle>
    -DMPV_MODULE=${MIKAI_SELECTED_MPV_MODULE}
  )
  if(MIKAI_SELECTED_MPV_BUNDLED)
    list(APPEND _mikai_bundle_cli_args
      -DMPV_RUNTIME_DIR=${MIKAI_SELECTED_MPV_DEPENDENCY_ROOT}
    )
  endif()
  add_test(NAME BundleCliContracts
    COMMAND ${CMAKE_COMMAND}
      ${_mikai_bundle_cli_args}
      -P ${CMAKE_SOURCE_DIR}/tests/cmake/BundleCliContracts.cmake
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
  )
  set_tests_properties(BundleCliContracts PROPERTIES
    TIMEOUT 180
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
  )

  # X-M19: the per-suite ctest names above are generated from MIKAI_TEST_SUITES
  # while the test binary runs kSuites[] from tests/cpp/main.cpp. A suite
  # added to one registry and not the other either never runs under ctest or
  # fails at launch as unknown; this script parses main.cpp and asserts the
  # two sets agree, with the names attached.
  # The list travels comma-joined: a ;-list cannot reach the script as one
  # -D value, because add_test splits "${MIKAI_TEST_SUITES}" into one
  # argument per suite at generate time (the script then saw only the first
  # suite, with a stray quote, and reported every suite missing). The
  # script splits the commas back into a list on arrival. The value is
  # passed BARE (no quotes): quotes inside an add_test argument are literal
  # characters, so "-DEXPECTED_SUITES=\"...\"" would hand the script a list
  # whose first and last names carry a stray double-quote.
  string(REPLACE ";" "," _mikai_expected_suites_csv "${MIKAI_TEST_SUITES}")
  if(WIN32)
    set(_mikai_with_win32 ON)
  else()
    set(_mikai_with_win32 OFF)
  endif()
  add_test(NAME SuiteRegistryContracts
    COMMAND ${CMAKE_COMMAND}
      -DMAIN_CPP=${CMAKE_SOURCE_DIR}/tests/cpp/main.cpp
      -DEXPECTED_SUITES=${_mikai_expected_suites_csv}
      -DWITH_MODEL_INSPECTION=${MIKAI_WITH_MODEL_INSPECTION}
      -DWITH_WIN32=${_mikai_with_win32}
      -P ${CMAKE_SOURCE_DIR}/tests/cmake/SuiteRegistryContracts.cmake
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
  )
  set_tests_properties(SuiteRegistryContracts PROPERTIES TIMEOUT 60)

  # Missing display/GL support must remain a visible skip.
  if(TARGET fullscreen_stability_probe)
    add_dependencies(mikai_tests fullscreen_stability_probe)
    set(_mikai_hover_canary_args
      "$<TARGET_FILE:fullscreen_stability_probe>"
      "${MIKAI_ANIME4K_SHADERS_DIR}"
      "${MIKAI_SELECTED_MPV_MODULE}"
      "$<TARGET_FILE_DIR:Qt6::Core>"
      "${MIKAI_TEST_QT_PLUGIN_DIR}"
      "${MIKAI_TEST_SCRATCH_ROOT}"
      "${CMAKE_SOURCE_DIR}/tests/fixtures/media/cut_saturated_black_320x180_24fps_8bit_hevc.mp4"
      "30"
      "${CMAKE_BINARY_DIR}/_hover-canary"
      "off"
      "--hover-canary"
    )
    # Without the staged mpv runtime dir the launcher stages only libmpv.so.2
    # and the canary dies in dlopen on the missing FFmpeg dependency
    # (libavcodec.so.63). Same guard as the mikai_tests launcher args above.
    if(MIKAI_SELECTED_MPV_BUNDLED)
      list(APPEND _mikai_hover_canary_args
        --mpv-runtime-dir "${MIKAI_SELECTED_MPV_DEPENDENCY_ROOT}")
    endif()
    list(APPEND _mikai_hover_canary_args ${_mikai_toolchain_bin_args})
    add_test(NAME HoverPlaybackCanary
      COMMAND mikai_test_launcher ${_mikai_hover_canary_args}
    )
    set_tests_properties(HoverPlaybackCanary PROPERTIES
      TIMEOUT 240
      SKIP_RETURN_CODE 77
      LABELS "mikai_tests_suite"
      ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
    )
    if(WIN32)
      if(MIKAI_TEST_NATIVE_QPA)
        set_tests_properties(HoverPlaybackCanary PROPERTIES
          ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_OPENGL=software")
      else()
        set_tests_properties(HoverPlaybackCanary PROPERTIES
          ENVIRONMENT "QT_QPA_PLATFORM=windows")
      endif()
    elseif(MIKAI_TEST_NATIVE_QPA)
      set_tests_properties(HoverPlaybackCanary PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=xcb;LIBGL_ALWAYS_SOFTWARE=1")
    endif()
  endif()

  # X-D16: the manifest-driven behaviour probes (probe_runner + probes/*.json)
  # were registered as a probe target but had no ctest entry — live QA
  # tooling in limbo. ProbeManifestsList runs every manifest through
  # --isolate --list (parse + list only, one child per manifest, no real
  # surfaces), so a broken manifest fails ctest with its file named.
  if(TARGET probe_runner)
    add_dependencies(mikai_tests probe_runner)
    set(_mikai_probe_manifest_args
      "$<TARGET_FILE:probe_runner>"
      "${MIKAI_ANIME4K_SHADERS_DIR}"
      "${MIKAI_SELECTED_MPV_MODULE}"
      "$<TARGET_FILE_DIR:Qt6::Core>"
      "${MIKAI_TEST_QT_PLUGIN_DIR}"
      "${MIKAI_TEST_SCRATCH_ROOT}"
      "${CMAKE_SOURCE_DIR}/probes"
      --isolate --list
    )
    # Without the staged mpv runtime dir the launcher stages only libmpv.so.2
    # and the probe dies in dlopen on the missing FFmpeg dependency
    # (libavcodec.so.63). Same guard as the VideoScalingPersistence entry.
    if(MIKAI_SELECTED_MPV_BUNDLED)
      list(APPEND _mikai_probe_manifest_args
        --mpv-runtime-dir "${MIKAI_SELECTED_MPV_DEPENDENCY_ROOT}")
    endif()
    # Same toolchain-runtime staging as the other launcher arg lists: the
    # probe child is a MinGW test exe on Windows and must load the toolchain
    # runtime, not Git's ucrt64 runtime from PATH.
    list(APPEND _mikai_probe_manifest_args ${_mikai_toolchain_bin_args})
    add_test(NAME ProbeManifestsList
      COMMAND mikai_test_launcher ${_mikai_probe_manifest_args}
    )
    set_tests_properties(ProbeManifestsList PROPERTIES
      TIMEOUT 600
      LABELS "mikai_tests_suite"
      ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
    )
  endif()

  if(TARGET native_settings_probe)
    add_dependencies(mikai_tests native_settings_probe)
    set(_mikai_video_scaling_args
      "$<TARGET_FILE:native_settings_probe>"
      "${MIKAI_ANIME4K_SHADERS_DIR}"
      "${MIKAI_SELECTED_MPV_MODULE}"
      "$<TARGET_FILE_DIR:Qt6::Core>"
      "${MIKAI_TEST_QT_PLUGIN_DIR}"
      "${MIKAI_TEST_SCRATCH_ROOT}"
      --video-scaling-smoke
    )
    # Without the staged mpv runtime dir the launcher stages only libmpv.so.2
    # and the probe dies in dlopen on the missing FFmpeg dependency
    # (libavcodec.so.63). Same guard as the mikai_tests launcher args above.
    if(MIKAI_SELECTED_MPV_BUNDLED)
      list(APPEND _mikai_video_scaling_args
        --mpv-runtime-dir "${MIKAI_SELECTED_MPV_DEPENDENCY_ROOT}")
    endif()
    list(APPEND _mikai_video_scaling_args ${_mikai_toolchain_bin_args})
    add_test(NAME VideoScalingPersistence
      COMMAND mikai_test_launcher ${_mikai_video_scaling_args}
    )
    set_tests_properties(VideoScalingPersistence PROPERTIES
      TIMEOUT 300
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen;MIKAI_PROBE_LANGUAGE=en"
      ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
    )
  endif()
endif()

if(MIKAI_BUILD_PROBES)
  qt_add_executable(mikai_cast_tests tests/cpp/player/TestCast.cpp)
  set_target_properties(mikai_cast_tests PROPERTIES AUTOMOC ON)
  target_link_libraries(mikai_cast_tests PRIVATE mikai_player_quick Qt6::Test)
  add_dependencies(mikai_tests mikai_cast_tests)
  qt_add_executable(mikai_encoder_process_tests tests/cpp/player/TestEncoderProcess.cpp)
  set_target_properties(mikai_encoder_process_tests PROPERTIES AUTOMOC ON)
  target_link_libraries(mikai_encoder_process_tests PRIVATE mikai_player_quick Qt6::Test)
  add_dependencies(mikai_tests mikai_encoder_process_tests)
  qt_add_executable(mikai_companion_tests tests/cpp/app/TestCompanion.cpp)
  set_target_properties(mikai_companion_tests PROPERTIES AUTOMOC ON)
  target_link_libraries(mikai_companion_tests PRIVATE mikai_app Qt6::Test)
  add_dependencies(mikai_tests mikai_companion_tests)
  # Optional offline end-to-end fixture, launched with the same runtime isolation.
  qt_add_executable(companion_browser_fixture EXCLUDE_FROM_ALL
    tests/fixtures/companion/CompanionBrowserFixture.cpp)
  target_link_libraries(companion_browser_fixture PRIVATE mikai_app)
  # The optional native-transition proof hosts the same Quick player as the app.
  mikai_add_player_app_module(companion_browser_fixture)
  # These standalone contracts need the same Qt/MinGW loader isolation as the
  # individual mikai_tests suites. Reuse their sandbox arguments without the
  # suite executable, then launch each target with its own QTest entry point.
  list(SUBLIST _mikai_tests_launcher_args 1 -1 _mikai_contracts_launcher_args)
  add_test(NAME CastContracts COMMAND mikai_test_launcher
    "$<TARGET_FILE:mikai_cast_tests>" ${_mikai_contracts_launcher_args})
  add_test(NAME CompanionContracts COMMAND mikai_test_launcher
    "$<TARGET_FILE:mikai_companion_tests>" ${_mikai_contracts_launcher_args})
  add_test(NAME EncoderProcessContracts COMMAND mikai_test_launcher
    "$<TARGET_FILE:mikai_encoder_process_tests>" ${_mikai_contracts_launcher_args})
  set_tests_properties(CastContracts CompanionContracts EncoderProcessContracts PROPERTIES TIMEOUT 90
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
  if(MIKAI_PYTHON3_EXECUTABLE)
    add_test(NAME ChromecastSenderContracts
      COMMAND "${MIKAI_PYTHON3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/python/cast_controller_test.py"
        "${CMAKE_SOURCE_DIR}/src/player/cast/chromecast.py")
    set_tests_properties(ChromecastSenderContracts PROPERTIES TIMEOUT 25)
  endif()
endif()
