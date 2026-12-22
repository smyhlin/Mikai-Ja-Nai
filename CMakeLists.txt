# Schema version 6 in CMakePresets.json requires CMake >= 3.25.
cmake_minimum_required(VERSION 3.25)
project(mikai VERSION 0.2.5.1 LANGUAGES CXX)

if(WIN32)
  enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type)
endif()

add_compile_definitions(
  QT_DISABLE_DEPRECATED_UP_TO=0x060C00
  QT_WARN_DEPRECATED_UP_TO=0x060D00
)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/MinGWRuntime.cmake)

# Qt bakes this choice into its generated deploy support while find_package runs,
# which happens before any packaging file is included. CMake >= 3.21 would
# otherwise rewrite plugin RPATHs with file(RPATH_CHANGE), which refuses a plugin
# that carries no RPATH at all - the normal state of a distribution Qt - and
# abort the install. Qt's patchelf path adds the missing entry instead;
# cmake/MikaiLinux.cmake requires patchelf when Qt deployment is requested.
set(QT_DEPLOY_USE_PATCHELF ON)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets Network LinguistTools
  Qml Quick QuickControls2)
# P2-06: the Qt prefix is computed once, here; MikaiTests.cmake and the
# translation deployment below both read MIKAI_QT_PREFIX.
get_filename_component(MIKAI_QT_PREFIX "${Qt6_DIR}/../../.." ABSOLUTE)

option(MIKAI_BUILD_PROBES "Build the QA probes and mikai_tests" ON)
option(MIKAI_WITH_MODEL_INSPECTION "Build the owned ONNX model inspector" OFF)
option(MIKAI_WITH_NATIVE "Build optional AnimeJaNai native inference support (requires external source tree + patches)" OFF)

enable_testing()
if(MIKAI_BUILD_PROBES)
  find_package(Qt6 REQUIRED COMPONENTS Test)
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/FindOrFetchMpv.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/FindOrFetchAnime4K.cmake)

# Out-of-band manifest verifier CLI
add_executable(mikai_manifest_check EXCLUDE_FROM_ALL native/tools/manifest_check.cpp)
target_link_libraries(mikai_manifest_check PRIVATE Qt6::Core)

# ---------------------------------------------------------------------------
# 1. mikai_backend — Pure Domain & Network Layer (Qt6::Core + Qt6::Network)
# ---------------------------------------------------------------------------
add_library(mikai_backend STATIC
  src/backend/Cancellation.hpp
  src/backend/Diagnostics.hpp
  src/backend/Downloads.cpp
  src/backend/Downloads.hpp
  src/backend/Errors.cpp
  src/backend/Errors.hpp
  src/backend/HttpTransport.cpp
  src/backend/HttpTransport.hpp
  src/backend/Json.hpp
  src/backend/MikaiClient.cpp
  src/backend/MikaiClient.hpp
  src/backend/Models.cpp
  src/backend/Models.hpp
  src/backend/Releases.cpp
  src/backend/Releases.hpp
  src/backend/UpdateFeed.cpp
  src/backend/UpdateFeed.hpp
  src/backend/UpdateCheck.cpp
  src/backend/UpdateInstallerScripts.cpp
  src/backend/UpdateInstallerScripts.hpp
  src/backend/UpdateCheck.hpp
  src/backend/Runtime.cpp
  src/backend/Runtime.hpp
  src/backend/Streams.cpp
  src/backend/Streams.hpp
)
target_include_directories(mikai_backend PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(mikai_backend PUBLIC Qt6::Core Qt6::Network)
if(WIN32)
  target_link_libraries(mikai_backend PUBLIC advapi32)
endif()

# ---------------------------------------------------------------------------
# 2. mikai_native_support — Core libmpv Transport & Native Support (GUI-free)
#    Owns MpvApi, MpvHandle, and PlaybackDiagnostics alongside src/player/native
#    so mikai_native_support is 100% self-contained with no circular link back
#    into mikai_player.
# ---------------------------------------------------------------------------
add_library(mikai_native_support STATIC
  # Core GUI-free libmpv loader, async handle & diagnostics
  src/player/core/MpvApi.cpp
  src/player/core/MpvApi.hpp
  src/player/core/MpvHandle.cpp
  src/player/core/MpvHandle.hpp
  src/player/core/MediaTracks.cpp
  src/player/core/MediaTracks.hpp
  src/player/core/PlaybackDiagnostics.cpp
  src/player/core/PlaybackDiagnostics.hpp
  # Native bundle discovery & runtime selection
  src/player/native/bundle/NativeBundle.cpp
  src/player/native/bundle/NativeBundle.hpp
  src/player/native/bundle/NativeCapabilities.cpp
  src/player/native/bundle/NativeCapabilities.hpp
  src/player/native/bundle/NativeDiagnostics.cpp
  src/player/native/bundle/NativeDiagnostics.hpp
  src/player/native/bundle/NativeManifest.cpp
  src/player/native/bundle/NativeJsonHelpers.hpp
  src/player/native/bundle/NativeManifest.hpp
  src/player/native/bundle/NativePaths.cpp
  src/player/native/bundle/NativePaths.hpp
  src/player/native/bundle/NativePeImage.cpp
  src/player/native/bundle/NativePeImage.hpp
  src/player/native/bundle/NativePrefs.cpp
  src/player/native/bundle/NativePrefs.hpp
  src/player/native/bundle/NativeRuntimeSelection.cpp
  src/player/native/bundle/NativeRuntimeSelection.hpp
  # Native component store, GPU NVML probe & AnimeJaNai runtime
  src/player/native/components/AnimeJanaiBuildLog.hpp
  src/player/native/components/AnimeJanaiCatalogWatcher.cpp
  src/player/native/components/AnimeJanaiCatalogWatcher.hpp
  src/player/native/components/AnimeJanaiInstallation.cpp
  src/player/native/components/AnimeJanaiRuntime.cpp
  src/player/native/components/AnimeJanaiRuntimeStore.cpp
  src/player/native/components/AnimeJanaiRuntimeStore.hpp
  src/player/native/components/AnimeJanaiRuntime.hpp
  src/player/native/components/AnimeJanaiConfig.cpp
  src/player/native/components/AnimeJanaiConfig.hpp
  src/player/native/components/NativeComponentCatalog.cpp
  src/player/native/components/NativeComponentCatalog.hpp
  src/player/native/components/NativeComponentProvisioning.cpp
  src/player/native/components/NativeComponentProvisioning.hpp
  src/player/native/components/NativeComponentStore.cpp
  src/player/native/components/NativeComponentStore.hpp
  src/player/native/components/NativeInstallRecovery.cpp
  src/player/native/components/NativeInstallRecovery.hpp
  src/player/native/components/NativeComponentToolchain.cpp
  src/player/native/components/NativeComponentToolchain.hpp
  src/player/native/components/NativeGpuProbe.cpp
  src/player/native/components/NativeGpuProbe.hpp
  # Native model inventory, profiles & recipes
  src/player/native/models/NativeCatalog.hpp
  src/player/native/models/NativeModelInventory.cpp
  src/player/native/models/NativeModelInventory.hpp
  src/player/native/models/NativeProfiles.cpp
  src/player/native/models/NativeProfiles.hpp
  src/player/native/models/NativeRecipe.cpp
  src/player/native/models/NativeRecipe.hpp
  src/player/native/models/NativeRife.cpp
  src/player/native/models/NativeRife.hpp
  src/player/native/models/NativeSpatialAssets.cpp
  src/player/native/models/NativeSpatialAssets.hpp
  src/player/native/models/NativeModelFiles.cpp
  src/player/native/models/NativeModelFiles.hpp
  src/player/native/models/NativeUpscalers.cpp
  src/player/native/models/NativeUpscalers.hpp
  src/player/native/models/NativeUserRecipes.cpp
  src/player/native/models/NativeUserRecipes.hpp
  # Native preparation & artifact builder
  src/player/native/prepare/NativeArtifactStore.cpp
  src/player/native/prepare/NativeArtifactStore.hpp
  src/player/native/prepare/NativeBuilder.cpp
  src/player/native/prepare/NativeBuilder.hpp
  src/player/native/prepare/NativeBuilderInternal.hpp
  src/player/native/prepare/NativeBuilderTools.cpp
  src/player/native/prepare/NativeFrameFixture.cpp
  src/player/native/prepare/NativeFrameFixture.hpp
  src/player/native/prepare/NativePreparationContext.hpp
  src/player/native/prepare/NativePreparationPlan.cpp
  src/player/native/prepare/NativePreparationPlan.hpp
  src/player/native/prepare/NativePreparationReferences.cpp
  src/player/native/prepare/NativePreparationReferences.hpp
  src/player/native/prepare/NativePreparedPlan.cpp
  src/player/native/prepare/NativePreparedPlan.hpp
  src/player/native/prepare/NativeWorkLease.cpp
  src/player/native/prepare/NativeWorkLease.hpp
  # Native status wire codec, consumer & playback controller
  src/player/native/status/NativeFilterCommand.cpp
  src/player/native/status/NativeFilterCommand.hpp
  src/player/native/status/NativeMenu.cpp
  src/player/native/status/NativeMenu.hpp
  src/player/native/status/NativePlaybackController.cpp
  src/player/native/status/NativePlaybackController.hpp
  src/player/native/status/NativeStatus.cpp
  src/player/native/status/NativeStatus.hpp
  src/player/native/status/NativeStatusConsumer.cpp
  src/player/native/status/NativeStatusInternal.hpp
  src/player/native/status/NativeTypes.hpp
)
target_include_directories(mikai_native_support PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/src/player
  ${CMAKE_CURRENT_SOURCE_DIR}/src/player/core
  ${MIKAI_MPV_HEADERS}
)
target_link_libraries(mikai_native_support PUBLIC Qt6::Core mikai_backend ${CMAKE_DL_LIBS})
set_target_properties(mikai_native_support PROPERTIES POSITION_INDEPENDENT_CODE ON AUTOMOC ON)
# X-D12: the probe-document parser in NativeBuilder is probe-only; the option
# is a PUBLIC define so the header guard agrees in every dependent TU (the
# probe and TestNativeBuilder are only built under this option).
if(MIKAI_BUILD_PROBES)
  target_compile_definitions(mikai_native_support PUBLIC MIKAI_BUILD_PROBES=1)
endif()

add_executable(mikai_bundle EXCLUDE_FROM_ALL native/tools/bundle_tool.cpp)
target_link_libraries(mikai_bundle PRIVATE mikai_native_support)

if(MIKAI_WITH_NATIVE)
  add_subdirectory(native)
endif()

set(ORT_INCLUDE_DIR "" CACHE PATH "Directory containing onnxruntime_c_api.h")
if(MIKAI_WITH_MODEL_INSPECTION)
  find_path(MIKAI_ORT_HEADERS onnxruntime_c_api.h HINTS ${ORT_INCLUDE_DIR} REQUIRED)
  add_library(mikai_model_inspection STATIC
    src/player/native/models/NativeInspectedPlan.cpp
    src/player/native/models/NativeInspectedPlan.hpp
    src/player/native/models/NativeModelImport.cpp
    src/player/native/models/NativeModelInspect.cpp
    src/player/native/models/NativeModelInspect.hpp
    src/player/native/prepare/NativeFrameReference.cpp
    src/player/native/prepare/NativeFrameReference.hpp
  )
  target_include_directories(mikai_model_inspection PRIVATE ${MIKAI_ORT_HEADERS})
  target_link_libraries(mikai_model_inspection PUBLIC mikai_native_support)
  add_executable(native_inspect EXCLUDE_FROM_ALL native/tools/native_inspect.cpp)
  target_link_libraries(native_inspect PRIVATE mikai_model_inspection)
endif()

# ---------------------------------------------------------------------------
# 3. mikai_player — OpenGL VideoSurface, Shaders, Shell Chrome & Compare UI
# ---------------------------------------------------------------------------
set(PLAYER_SOURCES
  src/gui/IdleInhibitor.cpp
  src/gui/VideoDropTarget.cpp
  src/gui/SystemDefaultPlayer.cpp
  src/gui/SystemDefaultPlayerLaunch.cpp
  src/gui/XdgDesktopIntegration.cpp
  src/gui/Win32Support.cpp
  # Playback session, OpenGL render bridge & widget adapter
  src/player/core/MpvRenderContext.cpp
  src/player/core/VideoRenderBridge.cpp
  src/player/core/VideoSession.cpp
  src/player/core/VideoSurface.cpp
  src/player/core/VideoSurfaceAnimeJanai.cpp
  src/player/core/VideoSurfaceNative.cpp
  src/player/core/VideoSurfaceMediaInformation.cpp
  # Shader presets & shortcuts
  src/player/shaders/Anime4K.cpp
  src/player/shaders/PresetShortcuts.cpp
  # Player shell, popups, PiP float & dialog
  src/player/shell/EpisodeNavButton.cpp
  src/player/shell/FramePreviewService.cpp
  src/player/shell/HoverPreview.cpp
  src/player/shell/OpenSubtitlesClient.cpp
  src/player/shell/OpenSubtitlesClient.hpp
  src/player/shell/ClipExport.cpp
  src/player/shell/ClipSizeEstimate.cpp
  src/player/shell/MediaInformationDialog.cpp
  src/player/shell/MediaInformationPresentation.cpp
  src/player/shell/MediaInformationTree.cpp
  src/player/shell/MediaInformationOverview.cpp
  src/player/shell/OpeningOverlay.cpp
  src/player/shell/PlayerPopups.cpp
  src/player/shell/ShellSliders.cpp
  src/player/shell/ShellTheme.cpp
  src/player/shell/ShellWidgets.cpp
  # Visual Compare Workstation
  src/player/compare/CompareCanvas.cpp
  src/player/compare/CompareGrid.cpp
  src/player/compare/CompareGif.cpp
  src/player/compare/CompareClip.cpp
  src/player/compare/CompareExportDialog.cpp
  src/player/compare/CompareExportComplete.cpp
  src/player/compare/CompareLayout.cpp
  src/player/compare/ComparePane.cpp
  src/player/compare/PictureMetrics.cpp
  src/player/compare/CompareRenderer.cpp
  src/player/compare/CompareWindow.cpp
)

set(PLAYER_HEADERS
  src/gui/IdleInhibitor.hpp
  src/gui/UiProfile.hpp
  src/gui/VideoDropTarget.hpp
  src/gui/SystemDefaultPlayer.hpp
  src/gui/SystemDefaultPlayerLaunch.hpp
  src/gui/XdgDesktopIntegration.hpp
  src/gui/Win32Support.hpp
  src/player/core/MpvRenderContext.hpp
  src/player/core/VideoPresenter.hpp
  src/player/core/VideoRenderBridge.hpp
  src/player/core/VideoSession.hpp
  src/player/core/VideoSurface.hpp
  src/player/core/MediaInformation.hpp
  src/player/shaders/Anime4K.hpp
  src/player/shaders/PresetShortcuts.hpp
  src/player/shell/EpisodeNavButton.hpp
  src/player/shell/FramePreviewService.hpp
  src/player/shell/HoverPreview.hpp
  src/player/shell/ClipExport.hpp
  src/player/shell/ClipSizeEstimate.hpp
  src/player/shell/MediaInformationDialog.hpp
  src/player/shell/MediaInformationPresentation.hpp
  src/player/shell/MediaInformationTree.hpp
  src/player/shell/MediaInformationOverview.hpp
  src/player/shell/OpeningOverlay.hpp
  src/player/shell/PlayerPopups.hpp
  src/player/shell/ProcessingSettingsIntent.hpp
  src/player/shell/ShellSliders.hpp
  src/player/shell/ShellTheme.hpp
  src/player/shell/ShellWidgets.hpp
  src/player/compare/CompareCanvas.hpp
  src/player/compare/CompareGrid.hpp
  src/player/compare/CompareGif.hpp
  src/player/compare/CompareClip.hpp
  src/player/compare/CompareExportDialog.hpp
  src/player/compare/CompareExportComplete.hpp
  src/player/compare/CompareLayout.hpp
  src/player/compare/ComparePane.hpp
  src/player/compare/PictureMetrics.hpp
  src/player/compare/CompareRenderer.hpp
  src/player/compare/CompareWindow.hpp
)

add_library(mikai_player STATIC ${PLAYER_SOURCES} ${PLAYER_HEADERS})
set_target_properties(mikai_player PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)

target_include_directories(mikai_player PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src/player
  ${CMAKE_CURRENT_SOURCE_DIR}/src/player/core
  ${CMAKE_CURRENT_SOURCE_DIR}/src/player/shaders
  ${CMAKE_CURRENT_SOURCE_DIR}/src/player/shell
  ${CMAKE_CURRENT_SOURCE_DIR}/src/player/compare
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${MIKAI_MPV_HEADERS}
)

if(WIN32)
  set(MIKAI_PLATFORM_GL_LIBS opengl32 gdi32 advapi32 shell32)
  set(MIKAI_PLATFORM_SESSION_LIBS "")
else()
  find_package(OpenGL REQUIRED)
  set(MIKAI_PLATFORM_GL_LIBS OpenGL::GL ${CMAKE_DL_LIBS})
  # The session idle lock goes through logind or the screen saver on D-Bus.
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    set(MIKAI_PLATFORM_SESSION_LIBS Qt6::DBus)
  else()
    set(MIKAI_PLATFORM_SESSION_LIBS "")
  endif()
endif()

target_link_libraries(mikai_player PUBLIC
  mikai_backend
  mikai_native_support
  Qt6::Core
  Qt6::Gui
  Qt6::Widgets
  Qt6::OpenGL
  Qt6::OpenGLWidgets
  ${MIKAI_PLATFORM_GL_LIBS}
  ${MIKAI_PLATFORM_SESSION_LIBS}
)

# P0-03: Win32Support's DPAPI credential helper needs CryptProtectData.
if(WIN32)
  target_link_libraries(mikai_player PRIVATE crypt32)
endif()

# MpvVideoItem exposes mplayer::VideoSession to QML through a QML_FOREIGN gadget
# with no QML annotations in the core header, so qmltyperegistrar needs this
# library's metatypes JSON. Extraction also creates the moc --collect-json rule
# and the INTERFACE_QT_META_TYPES_BUILD_FILE property read below.
qt_extract_metatypes(mikai_player)

# ---------------------------------------------------------------------------
# 3c. mikai_player_quick — the Mikai.Player QML module
# ---------------------------------------------------------------------------
# Static so the module's plugin is the static registration route on this shared
# Qt build; hosts link the plugin and import its generated class name.
# AUTOMOC must already be on when the module target is created: Qt extracts the
# metatypes during qt_add_qml_module, not at target finalization. block() keeps
# every other target in this directory on its own explicit AUTOMOC setting.
set(MIKAI_PLAYER_QML_FILES
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/PlayerView.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/PlayerControls.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/Timeline.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/VolumeControl.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/PipControls.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/OverlayRoot.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/CascadingMenu.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/PlayerPanel.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/PlayerButton.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/PlayerIcon.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/TrackPanels.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/EpisodeDrawer.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/PlayerSettings.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/ShortcutSheet.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/HoverPreview.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/PlayerDialogs.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/PreparationView.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/ClipView.qml"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/ClipTimeline.qml"
)
foreach(_mikai_player_qml IN LISTS MIKAI_PLAYER_QML_FILES)
  get_filename_component(_mikai_player_qml_alias "${_mikai_player_qml}" NAME)
  set_source_files_properties("${_mikai_player_qml}" PROPERTIES
    QT_RESOURCE_ALIAS "${_mikai_player_qml_alias}")
endforeach()
unset(_mikai_player_qml)
unset(_mikai_player_qml_alias)

block()
  set(CMAKE_AUTOMOC ON)
  qt_add_qml_module(mikai_player_quick
    URI Mikai.Player
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/Mikai/Player
    STATIC
    SOURCES
      src/player/quick/MpvVideoItem.cpp
      src/player/quick/MpvVideoItem.hpp
      src/player/quick/PlayerMenuModel.cpp
      src/player/quick/PlayerMenuModel.hpp
      src/player/quick/PlayerIconProvider.cpp
      src/player/quick/PlayerIconProvider.hpp
      src/player/quick/PlayerController.hpp
      src/player/quick/PlayerController.cpp
      src/player/quick/PlayerControllerMedia.cpp
      src/player/quick/PlayerControllerProcessing.cpp
      src/player/quick/PlayerControllerMenus.cpp
      src/player/quick/PlayerWindow.hpp
      src/player/quick/PlayerWindow.cpp
      src/player/quick/PreparationWindow.hpp
      src/player/quick/PreparationWindow.cpp
      src/player/quick/ClipSelection.hpp
      src/player/quick/ClipSelection.cpp
      src/player/quick/ClipController.hpp
      src/player/quick/ClipController.cpp
      src/player/quick/ClipControllerEstimate.cpp
      src/player/quick/ClipWindow.hpp
      src/player/quick/ClipWindow.cpp
      src/player/cast/CastDialog.hpp
      src/player/cast/CastDialog.cpp
      src/player/cast/CastPreparation.hpp
      src/player/cast/CastPreparation.cpp
      src/player/cast/ProcessingSelection.hpp
      src/player/cast/ProcessingSelection.cpp
      src/player/cast/EncoderProcess.hpp
      src/player/cast/EncoderProcess.cpp
      src/player/cast/ProgressiveEncoder.hpp
      src/player/cast/ProgressiveEncoder.cpp
      src/player/cast/LanMediaSession.hpp
      src/player/cast/LanMediaSession.cpp
    QML_FILES ${MIKAI_PLAYER_QML_FILES}
    IMPORTS QtQuick
  )
endblock()
find_package(Qt6 6.12 QUIET COMPONENTS WebSockets)
if(TARGET Qt6::WebSockets)
  target_sources(mikai_player_quick PRIVATE
    src/player/cast/VlcReceiver.hpp src/player/cast/VlcReceiver.cpp)
  target_link_libraries(mikai_player_quick PUBLIC Qt6::WebSockets)
  target_compile_definitions(mikai_player_quick PUBLIC MIKAI_CAST_VLC_WEBSOCKETS)
endif()
qt_add_resources(mikai_player_quick "mikai_cast"
  PREFIX "/mikai/cast"
  BASE "src/player/cast"
  FILES src/player/cast/receiver.html src/player/cast/chromecast.py)
set_target_properties(mikai_player_quick PROPERTIES
  POSITION_INDEPENDENT_CODE ON
)
# qmltyperegistrar only reads foreign types from the module target's own sources
# that end in metatypes.json, so the core library's file must be one of them.
get_target_property(_mikai_core_metatypes mikai_player INTERFACE_QT_META_TYPES_BUILD_FILE)
if(NOT _mikai_core_metatypes)
  message(FATAL_ERROR
    "mikai_player exposes no metatypes.json; the Mikai.Player module cannot resolve VideoSession")
endif()
target_sources(mikai_player_quick PRIVATE "${_mikai_core_metatypes}")
target_include_directories(mikai_player_quick PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick
)
target_link_libraries(mikai_player_quick PUBLIC
  mikai_player
  Qt6::Qml
  Qt6::Quick
  Qt6::QuickControls2
)

# ---------------------------------------------------------------------------
# 3b. QML player root modules
# ---------------------------------------------------------------------------
# The reusable player scene is Mikai.Player; only an executable can be the
# target of Qt's QML deployment scan, so every executable hosting the Quick
# player carries its own Mikai.App root module. That module is built from the
# one real entry file the window loads, not a scanner-only scene, and each host
# writes its generated module into its own directory so two executables never
# share a generated qmldir or type registration.
set(MIKAI_PLAYER_ENTRY_QML
  "${CMAKE_CURRENT_SOURCE_DIR}/src/player/quick/qml/PlayerEntry.qml")

function(mikai_add_player_app_module target)
  if(NOT TARGET mikai_player_quick OR NOT TARGET mikai_player_quickplugin)
    message(FATAL_ERROR
      "mikai_add_player_app_module(${target}) needs the mikai_player_quick QML module")
  endif()
  if(NOT EXISTS "${MIKAI_PLAYER_ENTRY_QML}")
    message(FATAL_ERROR "the Quick player entry is missing: ${MIKAI_PLAYER_ENTRY_QML}")
  endif()
  # Function scope: Qt appends the module's URI path below this directory, so
  # the generated qmldir for this host lands in its own tree.
  set_target_properties(${target} PROPERTIES AUTOMOC ON)
  set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml-${target}")
  set_source_files_properties("${MIKAI_PLAYER_ENTRY_QML}"
    TARGET_DIRECTORY ${target}
    PROPERTIES QT_RESOURCE_ALIAS "PlayerEntry.qml")
  qt_policy(SET QTP0005 NEW)
  qt_add_qml_module(${target}
    URI Mikai.App
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    NO_GENERATE_QTCONF
    QML_FILES "${MIKAI_PLAYER_ENTRY_QML}"
    IMPORTS TARGET mikai_player_quick
  )
  # The Mikai.Player plugin is a static plugin on a shared Qt build, so nothing
  # references it and its types would never register. Import the plugin class
  # Qt generated for the module rather than a hard-coded module name.
  get_target_property(plugin_class mikai_player_quickplugin QT_PLUGIN_CLASS_NAME)
  if(NOT plugin_class)
    message(FATAL_ERROR
      "mikai_player_quickplugin has no generated plugin class name")
  endif()
  set(plugin_import "${CMAKE_CURRENT_BINARY_DIR}/mikai-${target}-qml-import.cpp")
  file(GENERATE OUTPUT "${plugin_import}" CONTENT
"// Generated by mikai_add_player_app_module(): registers the static Mikai.Player plugin.
#include <QtQml/qqmlextensionplugin.h>
Q_IMPORT_QML_PLUGIN(${plugin_class})
")
  set_source_files_properties("${plugin_import}" PROPERTIES GENERATED TRUE)
  target_sources(${target} PRIVATE "${plugin_import}")
  target_link_libraries(${target} PRIVATE
    mikai_player_quick
    mikai_player_quickplugin
    Qt6::Qml
    Qt6::Quick
  )
endfunction()

# ---------------------------------------------------------------------------
# 4. mikai_app & mikai — Desktop Client Pages, Dialogs, State & Workers
# ---------------------------------------------------------------------------
set(APP_SOURCES
  src/gui/ImageDecode.cpp
  src/app/support/CrashLog.cpp
  src/app/support/I18n.cpp
  src/app/support/Labels.cpp
  src/app/support/SystemStartup.cpp
  src/app/support/SystemContextMenu.cpp
  src/app/support/WindowRaisePolicy.cpp
  src/app/theme/Appearance.cpp
  src/app/theme/Icons.cpp
  src/app/theme/Palette.cpp
  src/app/theme/AntialiasedStyle.cpp
  src/app/theme/AntialiasedStyle.hpp
  src/app/theme/Theme.cpp
  src/app/state/AppearanceStore.cpp
  src/app/state/Feeds.cpp
  src/app/state/NativeComponentProvisioner.cpp
  src/app/state/NativePlaybackAssembly.cpp
  src/app/companion/PreparedProcessing.cpp
  src/app/companion/CompanionApi.cpp
  src/app/state/FavouriteTeams.cpp
  src/app/state/QualityCache.cpp
  src/app/state/WatchHistory.cpp
  src/app/support/PlaybackLink.cpp
  src/app/support/PlaybackSelection.cpp
  src/app/workers/Runner.cpp
  src/app/widgets/FailureView.cpp
  src/app/widgets/RangePager.cpp
  src/app/widgets/RateLimitLabel.cpp
  src/app/widgets/PageGlow.cpp
  src/app/widgets/SwatchButton.cpp
  src/app/widgets/TitleCard.cpp
  src/app/widgets/CarouselButton.cpp
  src/app/widgets/CarouselButton.hpp
  src/app/widgets/ToggleSwitch.cpp
  src/app/dialogs/ComponentStoreTab.cpp
  src/app/dialogs/AnimeJanaiStoragePanel.cpp
  src/app/dialogs/AnimeJanaiStoragePanel.hpp
  src/app/dialogs/ComponentStoreTabAcquisition.cpp
  src/app/dialogs/CoverViewer.cpp
  src/app/dialogs/NativeAssetsPanel.cpp
  src/app/dialogs/UpscalersPanel.cpp
  src/app/dialogs/UpscalersPanel.hpp
  src/app/dialogs/NativeAssetsPanelWorkflow.cpp
  src/app/dialogs/NativeRifeControls.cpp
  src/app/dialogs/SettingsDialog.cpp
  src/app/dialogs/AnimeJanaiManagerPanel.cpp
  src/app/dialogs/settings/BenchmarkPlayback.cpp
  src/app/dialogs/settings/BenchmarkReport.cpp
  src/app/dialogs/settings/SettingsBenchmarkTab.cpp
  src/app/dialogs/settings/SettingsCustomizationTab.cpp
  src/app/dialogs/settings/SettingsGeneralTab.cpp
  src/app/dialogs/settings/SettingsHelpers.cpp
  src/app/dialogs/settings/SettingsPresetsTab.cpp
  src/app/dialogs/settings/SettingsProcessingTab.cpp
  src/app/dialogs/settings/SettingsUi.cpp
  src/app/pages/CompanionSession.cpp
  src/app/pages/MainWindow.cpp
  src/app/pages/SearchPage.cpp
  src/app/pages/SearchPageFilters.cpp
  src/app/pages/SearchPageTeams.cpp
  src/app/pages/SearchPageResults.cpp
  src/app/pages/TitlePage.cpp
  src/app/pages/TitlePageRecommendations.cpp
  src/app/pages/TitlePageEpisodes.cpp
  src/app/pages/TitlePagePlayerSession.cpp
)

set(APP_HEADERS
  src/gui/Clipboard.hpp
  src/gui/ImageDecode.hpp
  src/app/support/CrashLog.hpp
  src/app/support/I18n.hpp
  src/app/support/Labels.hpp
  src/app/support/SystemStartup.hpp
  src/app/support/SystemContextMenu.hpp
  src/app/support/WindowRaisePolicy.hpp
  src/app/theme/Appearance.hpp
  src/app/theme/Colors.hpp
  src/app/theme/Icons.hpp
  src/app/theme/Palette.hpp
  src/app/theme/Metrics.hpp
  src/app/theme/Theme.hpp
  src/app/state/AppearanceStore.hpp
  src/app/state/Feeds.hpp
  src/app/state/NativeComponentProvisioner.hpp
  src/app/state/NativePlaybackAssembly.hpp
  src/app/state/QualityCache.hpp
  src/app/state/SettingsKeys.hpp
  src/app/state/WatchHistory.hpp
  src/app/workers/Runner.hpp
  src/app/widgets/FailureView.hpp
  src/app/widgets/FlowLayout.hpp
  src/app/widgets/RangePager.hpp
  src/app/widgets/RateLimitLabel.hpp
  src/app/widgets/PageGlow.hpp
  src/app/widgets/SwatchButton.hpp
  src/app/widgets/TitleCard.hpp
  src/app/widgets/ToggleSwitch.hpp
  src/app/dialogs/ComponentCardState.hpp
  src/app/dialogs/ComponentStoreTab.hpp
  src/app/dialogs/ComponentStoreTabInternal.hpp
  src/app/dialogs/CoverViewer.hpp
  src/app/dialogs/NativeAssetsPanel.hpp
  src/app/dialogs/NativeRifeControls.hpp
  src/app/dialogs/SettingsDialog.hpp
  src/app/dialogs/AnimeJanaiManagerPanel.hpp
  src/app/dialogs/settings/BenchmarkPlayback.hpp
  src/app/dialogs/settings/BenchmarkReport.hpp
  src/app/dialogs/settings/SettingsHelpers.hpp
  src/app/dialogs/settings/SettingsUi.hpp
  src/app/pages/EpisodeGrid.hpp
  src/app/companion/CompanionApi.hpp
  src/app/pages/CompanionSession.hpp
  src/app/pages/MainWindow.hpp
  src/app/pages/SearchPage.hpp
  src/app/pages/TitlePage.hpp
)

add_library(mikai_app STATIC ${APP_SOURCES} ${APP_HEADERS})
qt_add_resources(mikai_app "mikai_companion"
  PREFIX "/mikai/companion"
  BASE src/app/companion
  FILES src/app/companion/index.html src/app/companion/app.css src/app/companion/app.js
    src/app/companion/tv-remote.js src/app/companion/hls.js src/app/companion/hls.LICENSE)
qt_add_resources(mikai_app "mikai_assets"
  PREFIX "/icons"
  BASE resources
  FILES
    resources/app/mikai-mono.png
)
set_target_properties(mikai_app PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
target_include_directories(mikai_app PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src/app
  ${CMAKE_CURRENT_SOURCE_DIR}/src/app/support
)
target_link_libraries(mikai_app PUBLIC
  mikai_backend
  mikai_player_quick
  Qt6::Core
  Qt6::Gui
  Qt6::Widgets
  Qt6::Network
)

if(WIN32)
  target_link_libraries(mikai_app PRIVATE advapi32 shell32)
endif()

if(MIKAI_WITH_MODEL_INSPECTION)
  target_link_libraries(mikai_app PUBLIC mikai_model_inspection)
  target_compile_definitions(mikai_app PRIVATE MIKAI_WITH_MODEL_INSPECTION=1)
endif()

qt_add_executable(mikai src/app/main.cpp)
# main.cpp fixes the Quick scene graph's graphics API and the shipped Controls
# style before the first window, so the executable needs those Qt modules itself
# (mikai_app stays Widgets-only for the shell).
target_link_libraries(mikai PRIVATE mikai_app Qt6::Quick Qt6::QuickControls2)
mikai_add_player_app_module(mikai)

# Every build has to be tellable apart from the last one, or "the update did not
# apply" cannot be answered. The revision is the build's identity: a release tag
# names the release, not the commit inside it.
# A cross build runs where the checkout may not be readable (a container with a
# different owner, or no git at all), so the revision is a cache variable the
# packaging command can state instead of one only the configure host can find.
set(MIKAI_BUILD_REVISION "" CACHE STRING "Git revision to stamp into the build")
if(NOT MIKAI_BUILD_REVISION)
  execute_process(
    COMMAND git -C "${CMAKE_CURRENT_SOURCE_DIR}" rev-parse --short HEAD
    OUTPUT_VARIABLE MIKAI_BUILD_REVISION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
endif()
if(NOT MIKAI_BUILD_REVISION)
  set(MIKAI_BUILD_REVISION "unknown")
endif()
execute_process(
  COMMAND git -C "${CMAKE_CURRENT_SOURCE_DIR}" status --porcelain --untracked-files=no
  OUTPUT_VARIABLE MIKAI_BUILD_DIRTY
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET)
if(MIKAI_BUILD_DIRTY)
  string(APPEND MIKAI_BUILD_REVISION "-dirty")
endif()
# P2-06: string(TIMESTAMP) honours SOURCE_DATE_EPOCH when it is set (CMake
# >= 3.8), so a reproducible build pins the stamp with no code path here.
string(TIMESTAMP MIKAI_BUILD_STAMP "%Y-%m-%dT%H:%M:%SZ" UTC)
target_compile_definitions(mikai PRIVATE
  MIKAI_PROJECT_VERSION="${PROJECT_VERSION}"
  MIKAI_BUILD_REVISION="${MIKAI_BUILD_REVISION}"
  MIKAI_BUILD_STAMP="${MIKAI_BUILD_STAMP}")
target_compile_definitions(mikai_app PUBLIC
  MIKAI_PROJECT_VERSION="${PROJECT_VERSION}"
  MIKAI_BUILD_REVISION="${MIKAI_BUILD_REVISION}"
  MIKAI_BUILD_STAMP="${MIKAI_BUILD_STAMP}")
qt_add_resources(mikai "mikai_brand"
  PREFIX "/app"
  BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources/app"
  FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/app/mikai.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/app/mikai.svg"
)
set_target_properties(mikai PROPERTIES WIN32_EXECUTABLE TRUE VERSION "${PROJECT_VERSION}")
target_compile_definitions(mikai PRIVATE MIKAI_VERSION="${PROJECT_VERSION}")

if(WIN32)
  set(MIKAI_VERSION_TWEAK "${PROJECT_VERSION_TWEAK}")
  if(MIKAI_VERSION_TWEAK STREQUAL "")
    set(MIKAI_VERSION_TWEAK "0")
  endif()
  set(mikai_manifest "${CMAKE_CURRENT_BINARY_DIR}/mikai.exe.manifest")
  configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/mikai.exe.manifest.in"
                 "${mikai_manifest}" @ONLY)
  configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/mikai_manifest.rc.in"
                 "${CMAKE_CURRENT_BINARY_DIR}/mikai_manifest.rc" @ONLY)
  target_sources(mikai PRIVATE "${mikai_manifest}"
                               "${CMAKE_CURRENT_BINARY_DIR}/mikai_manifest.rc")
  set_source_files_properties("${mikai_manifest}"
                              "${CMAKE_CURRENT_BINARY_DIR}/mikai_manifest.rc"
                              PROPERTIES GENERATED TRUE)
endif()

set(MIKAI_TRANSLATION_TARGETS mikai mikai_app mikai_backend mikai_player mikai_player_quick
  mikai_native_support)
if(TARGET mikai_model_inspection)
  list(APPEND MIKAI_TRANSLATION_TARGETS mikai_model_inspection)
endif()

qt_add_translations(mikai
  SOURCE_TARGETS ${MIKAI_TRANSLATION_TARGETS}
  TS_FILES ${CMAKE_CURRENT_SOURCE_DIR}/translations/mikai_uk.ts
  RESOURCE_PREFIX "/i18n"
  LUPDATE_TARGET update_translations
  LUPDATE_OPTIONS -no-obsolete
  LRELEASE_TARGET release_translations
  LRELEASE_OPTIONS -nounfinished
)

# Qt's distribution layout is not always <prefix>/translations (for example,
# Arch installs catalogs in share/qt6/translations). Use the selected Qt's paths.
get_filename_component(MIKAI_QT_TRANSLATIONS_DIR "${QT6_INSTALL_TRANSLATIONS}"
  ABSOLUTE BASE_DIR "${QT6_INSTALL_PREFIX}")
set(MIKAI_QTBASE_UK_CATALOG "${MIKAI_QT_TRANSLATIONS_DIR}/qtbase_uk.qm")
if(EXISTS "${MIKAI_QTBASE_UK_CATALOG}")
  add_custom_command(TARGET mikai POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:mikai>/translations"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${MIKAI_QTBASE_UK_CATALOG}"
      "$<TARGET_FILE_DIR:mikai>/translations/qtbase_uk.qm"
    COMMENT "Deploying Qt Ukrainian base translations"
  )
else()
  message(WARNING "Qt Ukrainian base translations not found at ${MIKAI_QTBASE_UK_CATALOG}")
endif()

if(WIN32 AND MIKAI_MPV_DLL AND EXISTS "${MIKAI_MPV_DLL}")
  add_custom_command(TARGET mikai POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:mikai>/mpv"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${MIKAI_MPV_DLL}" "$<TARGET_FILE_DIR:mikai>/mpv/libmpv-2.dll"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${MIKAI_MPV_SCENE_LIBRARY}" "$<TARGET_FILE_DIR:mikai>/mpv/ajn-mvtools.dll"
    COMMENT "Deploying the pinned libmpv runtime library"
    VERBATIM
  )
endif()

file(GLOB MIKAI_SHADER_FILES CONFIGURE_DEPENDS
  "${MIKAI_ANIME4K_SHADERS_DIR}/*.glsl")
set(MIKAI_SHADER_DEPLOYMENT_STAMP
  "${CMAKE_CURRENT_BINARY_DIR}/mikai-shaders-$<CONFIG>.stamp")
add_custom_command(
  OUTPUT "${MIKAI_SHADER_DEPLOYMENT_STAMP}"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${MIKAI_ANIME4K_SHADERS_DIR}"
    "$<TARGET_FILE_DIR:mikai>/shaders"
  COMMAND ${CMAKE_COMMAND} -E touch "${MIKAI_SHADER_DEPLOYMENT_STAMP}"
  DEPENDS ${MIKAI_SHADER_FILES}
  COMMENT "Deploying Anime4K shaders to output directory"
  VERBATIM
)
add_custom_target(mikai_shader_deployment DEPENDS "${MIKAI_SHADER_DEPLOYMENT_STAMP}")
add_dependencies(mikai mikai_shader_deployment)

# ---------------------------------------------------------------------------
# 5. Distribution, Probes, Tests & Release Tuning
# ---------------------------------------------------------------------------
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/MikaiPackaging.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/MikaiLinux.cmake")
if(WIN32)
  set(MIKAI_SELECTED_MPV_MODULE "${MIKAI_MPV_DLL}")
  set(MIKAI_SELECTED_MPV_DEPENDENCY_ROOT "")
  set(MIKAI_SELECTED_MPV_BUNDLED FALSE)
  set(MIKAI_SELECTED_MPV_PLATFORM "windows-x64")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  if(MIKAI_LINUX_MPV_BUNDLE)
    set(MIKAI_SELECTED_MPV_MODULE "${MIKAI_LINUX_MPV_BUNDLE_ROOT}/libmpv.so.2")
    set(MIKAI_SELECTED_MPV_DEPENDENCY_ROOT "${MIKAI_LINUX_MPV_BUNDLE_ROOT}")
    set(MIKAI_SELECTED_MPV_BUNDLED TRUE)
  else()
    set(MIKAI_SELECTED_MPV_MODULE "${mpv_system_real_library}")
    set(MIKAI_SELECTED_MPV_DEPENDENCY_ROOT "")
    set(MIKAI_SELECTED_MPV_BUNDLED FALSE)
  endif()
  set(MIKAI_SELECTED_MPV_PLATFORM "linux-x86_64")
endif()
if(DEFINED MIKAI_SELECTED_MPV_MODULE AND NOT MIKAI_SELECTED_MPV_MODULE STREQUAL "")
  if(MIKAI_SELECTED_MPV_BUNDLED)
    set(_mikai_runtime_bundled_json true)
  else()
    set(_mikai_runtime_bundled_json false)
  endif()
  file(TO_CMAKE_PATH "${MIKAI_SELECTED_MPV_MODULE}" _mikai_runtime_module_json)
  file(TO_CMAKE_PATH "${MIKAI_SELECTED_MPV_DEPENDENCY_ROOT}" _mikai_runtime_root_json)
  if(DEFINED MIKAI_LINUX_MPV_ARCHIVE_PINNED_RELEASE AND NOT MIKAI_LINUX_MPV_ARCHIVE_PINNED_RELEASE)
    set(_mikai_runtime_archive_pinned_json false)
  else()
    set(_mikai_runtime_archive_pinned_json true)
  endif()
  file(GENERATE
    OUTPUT "${CMAKE_BINARY_DIR}/mikai-runtime-$<CONFIG>.json"
    CONTENT
      "{\n  \"schema\": \"mikai.runtime.bundle/1\",\n  \"module\": \"${_mikai_runtime_module_json}\",\n  \"dependencyRoot\": \"${_mikai_runtime_root_json}\",\n  \"bundled\": ${_mikai_runtime_bundled_json},\n  \"platform\": \"${MIKAI_SELECTED_MPV_PLATFORM}\",\n  \"archiveSha256\": \"${MIKAI_LINUX_MPV_BUNDLE_ARCHIVE_SHA256}\",\n  \"archivePinnedRelease\": ${_mikai_runtime_archive_pinned_json}\n}\n")
endif()

add_subdirectory(tests/fixtures)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/MikaiProbes.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/MikaiTests.cmake)
if(TARGET mikai_tests AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_compile_definitions(mikai_tests PRIVATE
    MIKAI_LINUX_BUNDLE_MPV=$<BOOL:${MIKAI_LINUX_MPV_BUNDLE}>)
  if(MIKAI_LINUX_MPV_BUNDLE)
    target_compile_definitions(mikai_tests PRIVATE
      MIKAI_LINUX_MPV_MODULE_RELATIVE="mpv/libmpv.so.2")
    mikai_linux_deploy_mpv_build_tree(mikai_tests
      "Deploying pinned Linux libmpv for runtime-selection tests")
  else()
    target_compile_definitions(mikai_tests PRIVATE
      MIKAI_LINUX_SYSTEM_MPV_MODULE="${mpv_system_real_library}")
  endif()
endif()

# LTO is the Release default, but it is not portable across every cross
# toolchain: a MinGW build of this tree with gcc 13 refuses the duplicated weak
# destructor thunks of a QObject with two bases, which a non-LTO link merges.
# Packaging with a cross compiler opts out instead of patching the link.
option(MIKAI_DISABLE_IPO "Build Release without link-time optimization" OFF)

set(MIKAI_IPO OFF)
if(NOT MIKAI_DISABLE_IPO AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  include(CheckIPOSupported)
  check_ipo_supported(RESULT MIKAI_IPO_OUTPUT LANGUAGES CXX)
  if(MIKAI_IPO_OUTPUT)
    set(MIKAI_IPO ON)
  else()
    message(STATUS "LTO unsupported by this toolchain: building Release without IPO")
  endif()
endif()

mikai_deploy_mingw_runtime_targets()

set(MIKAI_TUNED_TARGETS mikai_native_support mikai_player mikai_player_quick mikai_backend
  mikai_app mikai)
foreach(t IN LISTS MIKAI_TUNED_TARGETS)
  if(TARGET ${t})
    if(MIKAI_IPO)
      set_property(TARGET ${t} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    endif()
    target_compile_options(${t} PRIVATE
      $<$<AND:$<CONFIG:Release>,$<COMPILE_LANG_AND_ID:CXX,GNU,Clang>>:-march=x86-64>
      $<$<AND:$<CONFIG:Release>,$<COMPILE_LANG_AND_ID:CXX,GNU,Clang>>:-ffunction-sections>
      $<$<AND:$<CONFIG:Release>,$<COMPILE_LANG_AND_ID:CXX,GNU,Clang>>:-fdata-sections>
    )
  endif()
endforeach()
if(TARGET mikai)
  target_link_options(mikai PRIVATE
    $<$<AND:$<CONFIG:Release>,$<LINK_LANG_AND_ID:CXX,GNU,Clang>>:-Wl,--gc-sections>
  )
endif()
