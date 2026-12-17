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

# JUCE 8.0.6 crashes when an ASIO driver asks to be restarted and then cannot be
# loaded again: it goes on using the driver it no longer has. With this it gets
# an error instead, and Nebula Tide X finds another output (AudioGuard). Only
# this build's own copy of JUCE is changed, never one borrowed from elsewhere.
if(WIN32)
    set(asio_file "${juce_SOURCE_DIR}/modules/juce_audio_devices/native/juce_ASIO_windows.cpp")
    file(READ "${asio_file}" asio_text)
    string(FIND "${asio_text}" "nebula: driver lost" asio_done)
    string(FIND "${juce_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/" asio_ours)
    if(asio_done EQUAL -1 AND NOT asio_ours EQUAL 0)
        message(WARNING "JUCE is shared with another project, so its ASIO restart crash is not fixed in this build: ${juce_SOURCE_DIR}")
    elseif(asio_done EQUAL -1)
        set(asio_reset "            setSampleRate (getSampleRate());")
        set(asio_again "            if (oldCallback != nullptr)")
        string(FIND "${asio_text}" "${asio_reset}" asio_at)
        string(FIND "${asio_text}" "${asio_again}" asio_at2)
        if(asio_at EQUAL -1 OR asio_at2 EQUAL -1)
            message(FATAL_ERROR "The ASIO restart fix no longer fits this version of JUCE")
        endif()
        string(REPLACE "${asio_reset}" "            if (asioObject == nullptr || initError.isNotEmpty())    // nebula: driver lost
            {
                removeCurrentDriver();
                needToReset = deviceIsOpen = isStarted = false;
                error = \"The driver stopped and could not be started again\";
                return error;
            }

${asio_reset}" asio_text "${asio_text}")
        string(REPLACE "${asio_again}" "            if (oldCallback != nullptr && deviceIsOpen)" asio_text "${asio_text}")
        file(WRITE "${asio_file}" "${asio_text}")
    endif()
endif()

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
# a setlist, a metronome and a mixer with its own outputs. It is its own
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
        src/x/XPlay.cpp
        src/x/XTimeline.cpp
        src/x/XDaw.cpp
        src/x/XEditor.cpp
        src/x/XPages.cpp
        src/x/XAudio.cpp
        src/x/XLicence.cpp
        src/x/XTheme.cpp
        src/x/XGlass.cpp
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
    if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(loop_files ON)
    else()
        set(loop_files OFF)
    endif()
    option(NEBULA_X_LOOP_FILES "Read the loops from files beside the app instead of building them in" ${loop_files})
    if(NEBULA_X_LOOP_FILES)
        set(NEBULA_X_LOOP_NAMES "")
        foreach(loop ${NEBULA_X_LOOPS})
            get_filename_component(loop "${loop}" NAME)
            string(APPEND NEBULA_X_LOOP_NAMES "\n        \"${loop}\",")
        endforeach()
        configure_file(src/x/XLoopFiles.h.in "${CMAKE_CURRENT_BINARY_DIR}/xloops/XLoopData.h" @ONLY)
        add_library(NebulaTideXLoops INTERFACE)
        target_include_directories(NebulaTideXLoops INTERFACE "${CMAKE_CURRENT_BINARY_DIR}/xloops")
        juce_add_console_app(NebulaXFilesTest PRODUCT_NAME "NebulaXFilesTest")
        target_sources(NebulaXFilesTest PRIVATE tools/xfiles/main.cpp)
        target_compile_definitions(NebulaXFilesTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(NebulaXFilesTest PRIVATE NebulaTideXLoops juce::juce_core juce::juce_recommended_config_flags)
    else()
        juce_add_binary_data(NebulaTideXLoops HEADER_NAME XLoopData.h NAMESPACE XLoopData SOURCES ${NEBULA_X_LOOPS})
    endif()

    # The one-shot FX (risers, drops, impacts) that ship inside the app.
    file(GLOB NEBULA_X_FX CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/fx/*.flac"
        "${CMAKE_CURRENT_SOURCE_DIR}/fx/*.wav"
        "${CMAKE_CURRENT_SOURCE_DIR}/fx/*.ogg")
    juce_add_binary_data(NebulaTideXFx HEADER_NAME XFxData.h NAMESPACE XFxData SOURCES ${NEBULA_X_FX})

    # Its typeface: Geist, SIL Open Font License (assets/fonts/OFL-Geist.txt).
    file(GLOB NEBULA_X_FONTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/*.ttf")
    juce_add_binary_data(NebulaTideXFonts HEADER_NAME XFontData.h NAMESPACE XFontData SOURCES ${NEBULA_X_FONTS})

    # The Mac app asks for a key; Windows and Android don't (the studio's choice,
    # 17 December 2026). Turn it on by hand to run the lock's own test on Windows.
    if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(NEBULA_X_LOCKED ON)
    else()
        set(NEBULA_X_LOCKED OFF)
    endif()
    option(NEBULA_X_REQUIRE_LICENSE "Require a license key for Nebula Tide X" ${NEBULA_X_LOCKED})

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
        NebulaTideXFonts
        juce::juce_cryptography
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_opengl
        PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )

    # ASIO on Windows. The SDK is Steinberg's and is not in this repository:
    # point NEBULA_ASIO_SDK_DIR (or the ASIO_SDK_DIR environment variable) at
    # it, or keep it in the company sdks folder, where it is found by itself.
    # Selling a build made with it needs Steinberg's signed ASIO licence.
    if(WIN32)
        set(NEBULA_ASIO_SDK_DIR "$ENV{ASIO_SDK_DIR}" CACHE PATH "Steinberg ASIO SDK folder")
        if(NOT NEBULA_ASIO_SDK_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../sdks/ASIOSDK/common/iasiodrv.h")
            get_filename_component(NEBULA_ASIO_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../sdks/ASIOSDK" ABSOLUTE)
        endif()
        if(EXISTS "${NEBULA_ASIO_SDK_DIR}/common/iasiodrv.h")
            target_include_directories(NebulaTideX PRIVATE "${NEBULA_ASIO_SDK_DIR}/common")
            target_compile_definitions(NebulaTideX PRIVATE JUCE_ASIO=1)
            message(STATUS "Nebula Tide X: ASIO on (${NEBULA_ASIO_SDK_DIR})")
        else()
            message(STATUS "Nebula Tide X: ASIO off, no SDK found")
        endif()
    endif()

    # ── NebulaXLicenceTest: X's license client against a pretend server ──
    # Makes its own signing key each run; the real one never leaves the server.
    if(WIN32)
        juce_add_console_app(NebulaXLicenceTest PRODUCT_NAME "NebulaXLicenceTest")
        target_sources(NebulaXLicenceTest PRIVATE tools/xlicence/main.cpp)
        target_compile_definitions(NebulaXLicenceTest PRIVATE
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 NEBULA_X=1 AMANORSAC_LICENSE_TEST=1)
        target_link_libraries(NebulaXLicenceTest PRIVATE bcrypt crypt32
            juce::juce_cryptography juce::juce_events juce::juce_core juce::juce_recommended_config_flags)
    endif()

    # ── NebulaXTest: offline checks for the loop engine ──
    juce_add_console_app(NebulaXTest PRODUCT_NAME "NebulaXTest")
    target_sources(NebulaXTest PRIVATE tools/xtest/main.cpp)
    target_compile_definitions(NebulaXTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        NEBULA_REPO_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(NebulaXTest PRIVATE
        juce::juce_audio_formats
        juce::juce_audio_basics
        juce::juce_dsp
        juce::juce_core
        juce::juce_recommended_config_flags)
endif()

# ── NebulaXUiTest: the real X processor and window, driven without a screen ──
# Checks tempo lock, setlists, transitions and outputs, and saves a picture of
# every page. NebulaXUiTest <folder for pictures>
if(NEBULA_BUILD_X AND WIN32)
    juce_add_console_app(NebulaXUiTest PRODUCT_NAME "NebulaXUiTest")
    target_sources(NebulaXUiTest PRIVATE tools/xuitest/main.cpp)
    target_include_directories(NebulaXUiTest PRIVATE $<TARGET_PROPERTY:NebulaTideX,INCLUDE_DIRECTORIES>)
    target_compile_definitions(NebulaXUiTest PRIVATE $<TARGET_PROPERTY:NebulaTideX,COMPILE_DEFINITIONS>)
    target_compile_definitions(NebulaXUiTest PRIVATE NEBULA_X_FX_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fx")
    target_link_libraries(NebulaXUiTest PRIVATE NebulaTideX)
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
