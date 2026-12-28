cmake_minimum_required(VERSION 3.24)

# ---------------------------------------------------------------------------
# The ONE version number for PointWave. The app, the installer and the git
# tag (vX.Y.Z) all come from this. See RELEASING.md.
# ---------------------------------------------------------------------------
project(PointWave VERSION 6.28.0 LANGUAGES C CXX)

# GitHub "owner/repo" the in-app updater checks for new releases.
set(POINTWAVE_GITHUB_REPO "JoshCohen803/PointWave")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static MSVC runtime: the installer doesn't need to ship the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Written for CI, which checks that the pushed tag matches this version.
file(WRITE "${CMAKE_BINARY_DIR}/version.txt" "${PROJECT_VERSION}")

# --- JUCE --------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(JUCE
    URL      https://github.com/juce-framework/JUCE/archive/refs/tags/9.0.7.tar.gz
    URL_HASH SHA256=3c05d36036cd218d4102183e202175a73560b97b083ae3b31a39e02ea012d4d9
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(JUCE)

# --- App ---------------------------------------------------------------------
juce_add_gui_app(PointWave
    PRODUCT_NAME "PointWave"
    COMPANY_NAME "PointWave"
    ICON_BIG     "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
    ICON_SMALL   "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
    VERSION      "${PROJECT_VERSION}")

target_sources(PointWave PRIVATE
    src/Main.cpp
    src/app/MainWindow.cpp
    src/app/MainComponent.cpp
    src/app/MainComponentEditing.cpp
    src/app/MainComponentPlugins.cpp
    src/app/MainComponentMultitrack.cpp
    src/app/MainComponentRender.cpp
    src/app/MainComponentClips.cpp
    src/app/MainComponentRecord.cpp
    src/app/MainComponentShortcuts.cpp
    src/app/MainComponentMarkers.cpp
    src/app/MainComponentRecovery.cpp
    src/app/CrashLog.cpp
    src/multitrack/Session.cpp
    src/multitrack/SessionFile.cpp
    src/plugins/PluginHost.cpp
    src/audio/AudioWriter.cpp
    src/edit/EditOps.cpp
    src/edit/Envelope.cpp
    src/effects/Dynamics.cpp
    src/effects/Effects.cpp
    src/effects/NoiseReduction.cpp
    src/analysis/Loudness.cpp
    src/audio/AudioData.cpp
    src/audio/WavFallback.cpp
    src/platform/WindowsDecoder.cpp
    src/audio/PlaybackEngine.cpp
    src/audio/TimeStretcher.cpp
    src/ui/FileList.cpp
    src/ui/Icons.cpp
    src/ui/LevelMeter.cpp
    src/ui/SpectrogramRenderer.cpp
    src/ui/UpdateBar.cpp
    src/ui/WaveformView.cpp
    src/ui/MultitrackView.cpp
    src/platform/NativeWindow.cpp
    src/platform/Mp3Encoder.cpp
    src/audio/Render.cpp
    src/audio/ScotChunk.cpp
    src/audio/Recorder.cpp
    src/update/UpdateManager.cpp)

target_include_directories(PointWave PRIVATE src)

target_compile_definitions(PointWave PRIVATE
    POINTWAVE_VERSION="${PROJECT_VERSION}"
    POINTWAVE_GITHUB_REPO="${POINTWAVE_GITHUB_REPO}"
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:PointWave,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:PointWave,JUCE_VERSION>"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_ARA=0)

target_link_libraries(PointWave
    PRIVATE
        juce::juce_gui_extra
        juce::juce_audio_utils
        juce::juce_cryptography
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(PointWave PRIVATE /MP)
endif()

# --- Installer (Inno Setup) ----------------------------------------------------
# Build with:  cmake --build build --config Release --target installer
find_program(ISCC_EXECUTABLE ISCC
    PATHS "C:/Program Files (x86)/Inno Setup 6"
          "C:/Program Files/Inno Setup 6"
          "$ENV{LOCALAPPDATA}/Programs/Inno Setup 6")

if(ISCC_EXECUTABLE)
    add_custom_target(installer
        COMMAND "${ISCC_EXECUTABLE}" /Q
                "/DAppVersion=${PROJECT_VERSION}"
                "/DAppExe=$<TARGET_FILE:PointWave>"
                "/DOutputDir=${CMAKE_BINARY_DIR}/installer"
                "${CMAKE_SOURCE_DIR}/installer/PointWave.iss"
        DEPENDS PointWave
        COMMENT "Building PointWave ${PROJECT_VERSION} installer"
        VERBATIM)
else()
    message(STATUS "Inno Setup (ISCC.exe) not found: the 'installer' target is unavailable")
endif()

# --- Command-line checks -------------------------------------------------------
juce_add_console_app(PointWaveTests PRODUCT_NAME "PointWaveTests")
target_sources(PointWaveTests PRIVATE tests/AnalyzeTool.cpp tests/EffectsTest.cpp tests/MultitrackTest.cpp tests/StretchTest.cpp tests/EnvelopeTest.cpp tests/RenderTest.cpp tests/MarkerTest.cpp tests/OpenTest.cpp
                                      src/audio/Render.cpp src/audio/ScotChunk.cpp src/platform/Mp3Encoder.cpp
                                      src/audio/TimeStretcher.cpp src/analysis/Loudness.cpp
                                      src/audio/AudioData.cpp src/audio/WavFallback.cpp src/platform/WindowsDecoder.cpp src/multitrack/Session.cpp
                                      src/multitrack/SessionFile.cpp src/audio/AudioWriter.cpp src/edit/EditOps.cpp src/edit/Envelope.cpp
                                      src/effects/Effects.cpp src/effects/Dynamics.cpp src/effects/NoiseReduction.cpp)
target_include_directories(PointWaveTests PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(PointWaveTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1
                           POINTWAVE_TEST_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
target_link_libraries(PointWaveTests PRIVATE juce::juce_audio_formats juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
