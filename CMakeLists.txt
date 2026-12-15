cmake_minimum_required(VERSION 3.22)
project(NebulaTide VERSION 2.2.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

# Per-platform plugin formats:
#   Windows/Linux: Standalone + VST3
#   macOS:         Standalone + VST3 + AU (Logic / GarageBand)
#   iOS:           Standalone + AUv3 (cmake -G Xcode -DCMAKE_SYSTEM_NAME=iOS)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(NEBULA_FORMATS Standalone AUv3)
elseif(APPLE)
    set(NEBULA_FORMATS Standalone VST3 AU)
else()
    set(NEBULA_FORMATS Standalone VST3)
endif()

# Version 2 is a separate paid product that installs beside version 1, so it
# needs its own identity everywhere a host or an OS looks. The plugin code and
# the bundle id are what actually keep them apart: a DAW keys on the plugin
# code, so reusing Ntid would make projects built on version 1 load version 2
# instead, and mixes would come back sounding different.
# The version shown to a store or an installer. It follows project() above
# unless a build overrides it, which is how the App Store submission can carry
# its own number without the code, the sounds or any other platform changing.
set(NEBULA_VERSION_STRING "${PROJECT_VERSION}" CACHE STRING "Version shown to stores and installers")
# Apple needs every upload of one version to have a different build number.
set(NEBULA_BUILD_NUMBER "${NEBULA_VERSION_STRING}" CACHE STRING "Build number for App Store uploads")

juce_add_plugin(NebulaTide
    VERSION "${NEBULA_VERSION_STRING}"
    BUILD_VERSION "${NEBULA_BUILD_NUMBER}"
    COMPANY_NAME "NebulaTide"
    PRODUCT_NAME "Nebula Tide V2"
    BUNDLE_ID com.amanorsac.nebulatide
    PLUGIN_MANUFACTURER_CODE Nblt
    PLUGIN_CODE Nt2d
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/logo.png"
    FORMATS ${NEBULA_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    # ── iPhone + iPad ──
    TARGETED_DEVICE_FAMILY "1,2"           # universal
    IPAD_SCREEN_ORIENTATIONS   UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    REQUIRES_FULL_SCREEN TRUE
    STATUS_BAR_HIDDEN TRUE
    BACKGROUND_AUDIO_ENABLED TRUE          # pads keep playing when the app is backgrounded
    PLIST_TO_MERGE "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info-extra.plist"
)

# Whether the build demands a license key. ON ships a paid product; OFF ships
# the same binary with the gate removed, for a free release or for testing.
# The license client is compiled in either way - only the gate changes.
option(NEBULA_REQUIRE_LICENSE "Require a license key to run" ON)

target_sources(NebulaTide PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/PresetStudio.cpp
)

# iOS: lock-screen player, headphone-pull signal, night brightness, and the
# local notifications behind the bedtime reminder and wake-up.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    target_sources(NebulaTide PRIVATE src/MobileMedia_ios.mm)
    target_link_libraries(NebulaTide PRIVATE "-framework MediaPlayer" "-framework AVFoundation" "-framework UserNotifications")
    target_compile_definitions(NebulaTide PRIVATE JUCE_PUSH_NOTIFICATIONS=1)
endif()

# Optionally embed audio from /presets into the binary. Default OFF: presets
# ship as a folder next to the app, so audio can be updated without rebuilding
# and the binary stays small even with long pads.
option(NEBULA_EMBED_PRESETS "Embed presets folder into the binary" OFF)
file(GLOB PRESET_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/presets/*.wav"
    "${CMAKE_CURRENT_SOURCE_DIR}/presets/*.mp3"
    "${CMAKE_CURRENT_SOURCE_DIR}/presets/*.ogg"
    "${CMAKE_CURRENT_SOURCE_DIR}/presets/*.flac"
    "${CMAKE_CURRENT_SOURCE_DIR}/presets/*.aiff"
    "${CMAKE_CURRENT_SOURCE_DIR}/presets/manifest.json"
)
if(NEBULA_EMBED_PRESETS AND PRESET_FILES)
    juce_add_binary_data(NebulaTidePresets SOURCES ${PRESET_FILES})
    target_link_libraries(NebulaTide PRIVATE NebulaTidePresets)
    target_compile_definitions(NebulaTide PRIVATE NEBULA_HAS_EMBEDDED_PRESETS=1)
else()
    target_compile_definitions(NebulaTide PRIVATE NEBULA_HAS_EMBEDDED_PRESETS=0)
endif()

# Applies to every build, embedded presets or not.
target_compile_definitions(NebulaTide PRIVATE
    NEBULA_REQUIRE_LICENSE=$<BOOL:${NEBULA_REQUIRE_LICENSE}>)

# iOS: the encrypted sound container ships inside the app bundle (and inside the
# AUv3 extension, so the plugin works in GarageBand/Logic too). Build it first
# with NebulaPack --ogg (CI does this). Nothing is downloaded after install.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/NebulaTide.ntlib")
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/NebulaTide.ntlib" PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources" HEADER_FILE_ONLY TRUE)
    foreach(tgt NebulaTide_Standalone NebulaTide_AUv3)
        if(TARGET ${tgt})
            target_sources(${tgt} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/NebulaTide.ntlib")
        endif()
    endforeach()
    message(STATUS "iOS: bundling encrypted sound container into app + AUv3")
endif()

# Beta builds expire: set NEBULA_BETA_EXPIRY to "YYYY-MM-DD" (empty = never)
set(NEBULA_BETA_EXPIRY "" CACHE STRING "Beta expiry date YYYY-MM-DD, empty for release builds")

target_compile_definitions(NebulaTide PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1
    NEBULA_BETA_EXPIRY="${NEBULA_BETA_EXPIRY}"
    # The About screen says the same number the store does.
    NEBULA_VERSION="${NEBULA_VERSION_STRING}"
)

target_link_libraries(NebulaTide PRIVATE
    juce::juce_cryptography
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_opengl
    juce::juce_cryptography
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# ── Nebula Tide X ────────────────────────────────────────────────────
# A separate variation of Nebula Tide 2 with a new screen, a loop player,
# scenes, a metronome and a mixer with its own outputs. It is its own
# product with its own name, bundle id and plugin code, so it installs beside
# V2 and a DAW never mistakes one for the other. Off by default, so V2
# builds are exactly what they were. Build with -DNEBULA_BUILD_X=ON.
option(NEBULA_BUILD_X "Also build Nebula Tide X" OFF)
if(NEBULA_BUILD_X)
    set(NEBULA_X_VERSION "1.0.0" CACHE STRING "Nebula Tide X version")
    juce_add_plugin(NebulaTideX
        VERSION "${NEBULA_X_VERSION}"
        BUILD_VERSION "${NEBULA_X_VERSION}"
        COMPANY_NAME "NebulaTide"
        PRODUCT_NAME "Nebula Tide X"
        BUNDLE_ID com.amanorsac.nebulatidex
        PLUGIN_MANUFACTURER_CODE Nblt
        PLUGIN_CODE Ntx1
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/logo.png"
        FORMATS ${NEBULA_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        TARGETED_DEVICE_FAMILY "1,2"
        IPAD_SCREEN_ORIENTATIONS   UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
        IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
        REQUIRES_FULL_SCREEN TRUE
        STATUS_BAR_HIDDEN TRUE
        BACKGROUND_AUDIO_ENABLED TRUE
        PLIST_TO_MERGE "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info-extra.plist"
    )
    target_sources(NebulaTideX PRIVATE
        src/PluginProcessor.cpp
        src/PluginEditor.cpp
        src/PresetStudio.cpp
        src/x/XProcessor.cpp
        src/x/XEditor.cpp
    )
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        target_sources(NebulaTideX PRIVATE src/MobileMedia_ios.mm)
        target_link_libraries(NebulaTideX PRIVATE "-framework MediaPlayer" "-framework AVFoundation" "-framework UserNotifications")
        target_compile_definitions(NebulaTideX PRIVATE JUCE_PUSH_NOTIFICATIONS=1)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/NebulaTide.ntlib")
            foreach(tgt NebulaTideX_Standalone NebulaTideX_AUv3)
                if(TARGET ${tgt})
                    target_sources(${tgt} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/NebulaTide.ntlib")
                endif()
            endforeach()
        endif()
    endif()

    # The loops that ship inside the app.
    file(GLOB NEBULA_X_LOOPS CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/loops/*.ogg"
        "${CMAKE_CURRENT_SOURCE_DIR}/loops/*.wav"
        "${CMAKE_CURRENT_SOURCE_DIR}/loops/manifest.json")
    juce_add_binary_data(NebulaTideXLoops HEADER_NAME XLoopData.h NAMESPACE XLoopData SOURCES ${NEBULA_X_LOOPS})

    # The one-shot FX (risers, drops, impacts) that ship inside the app.
    file(GLOB NEBULA_X_FX CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/fx/*.flac"
        "${CMAKE_CURRENT_SOURCE_DIR}/fx/*.wav"
        "${CMAKE_CURRENT_SOURCE_DIR}/fx/*.ogg")
    juce_add_binary_data(NebulaTideXFx HEADER_NAME XFxData.h NAMESPACE XFxData SOURCES ${NEBULA_X_FX})

    # X has no product on the licence server yet, so it runs without a key
    # until one exists. Turn this on once it does.
    option(NEBULA_X_REQUIRE_LICENSE "Require a license key for Nebula Tide X" OFF)

    target_compile_definitions(NebulaTideX PRIVATE
        NEBULA_X=1
        NEBULA_HAS_EMBEDDED_PRESETS=0
        NEBULA_REQUIRE_LICENSE=$<BOOL:${NEBULA_X_REQUIRE_LICENSE}>
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_USE_OGGVORBIS=1
        NEBULA_BETA_EXPIRY="${NEBULA_BETA_EXPIRY}"
        NEBULA_VERSION="${NEBULA_X_VERSION}"
    )
    target_link_libraries(NebulaTideX PRIVATE
        NebulaTideXLoops
        NebulaTideXFx
        juce::juce_cryptography
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_opengl
        PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endif()

# ── NebulaConvert: CLI audio→FLAC converter used by Nebula Forge ──
juce_add_console_app(NebulaConvert PRODUCT_NAME "NebulaConvert")
target_sources(NebulaConvert PRIVATE tools/convert/main.cpp)
target_compile_definitions(NebulaConvert PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
)
target_link_libraries(NebulaConvert PRIVATE
    juce::juce_audio_formats
    juce::juce_events
    juce::juce_core
)

# ── NebulaPack: builds the encrypted .ntlib sound container ──
juce_add_console_app(NebulaPack PRODUCT_NAME "NebulaPack")
target_sources(NebulaPack PRIVATE tools/pack/main.cpp)
target_compile_definitions(NebulaPack PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1
)
target_link_libraries(NebulaPack PRIVATE
    juce::juce_cryptography
    juce::juce_audio_formats
    juce::juce_events
    juce::juce_core
)

# ── NebulaTest: offline checks for the v2 DSP and chord logic ──
juce_add_console_app(NebulaTest PRODUCT_NAME "NebulaTest")
target_sources(NebulaTest PRIVATE tools/test/main.cpp)
target_compile_definitions(NebulaTest PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    NEBULA_REPO_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)
if(WIN32)
    target_link_libraries(NebulaTest PRIVATE bcrypt crypt32)
endif()
target_link_libraries(NebulaTest PRIVATE
    juce::juce_cryptography
    juce::juce_audio_formats
    juce::juce_audio_basics
    juce::juce_gui_basics
    juce::juce_events
    juce::juce_core
)
