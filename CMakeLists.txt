cmake_minimum_required(VERSION 3.22)

project(SCHLAGMockup VERSION 1.1.3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    add_compile_options(/Zc:__cplusplus)
    add_compile_definitions(_USE_MATH_DEFINES)
endif()

# KLANG is pinned as a git submodule (external/KLANG, currently 9065e5f,
# KLANG v1.7.2 with the shared UI kit split and the schlag_ui legacy theme
# target) and provides the shared UI kit (klang_ui / schlag_ui), vendored JUCE,
# clap-juce-extensions and the deploy helper. Bump deliberately:
#   git -C external/KLANG fetch --tags
#   git -C external/KLANG checkout <commit-or-tag>
#   git add external/KLANG
# For local KLANG development override with -DKLANG_DIR=../KLANG.
set(KLANG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/KLANG" CACHE PATH
    "Pinned KLANG checkout providing the shared UI kit, JUCE and deploy helper")

if (NOT EXISTS "${KLANG_DIR}/shared/CMakeLists.txt")
    message(FATAL_ERROR
        "KLANG checkout not found at ${KLANG_DIR}. Run "
        "'git submodule update --init --recursive' or pass -DKLANG_DIR=<path>.")
endif()

add_subdirectory("${KLANG_DIR}/vendor/JUCE" "${CMAKE_CURRENT_BINARY_DIR}/JUCE")

# Shared V05 design system / UI kit from KLANG (canonical source).
# SCHLAG explicitly selects the schlag_ui theme family (V05 Dark / Mid-Dark /
# Cream, no Film slot) and never relies on the shared kit's neutral defaults.
# KLANG_VIDEO_THEME and KLANG_CUSTOM_FONT were removed from the shared kit in
# KLANG 1.7.x; only options still consumed by shared/CMakeLists.txt stay.
set(KLANG_NEW_THEME ON)
set(KLANG_FILM_THEME OFF)
set(KLANG_THEME_CUSTOMIZATION OFF)

# All shared headers, compile settings and JUCE UI dependencies come via the
# schlag_ui family target (API version 2+).
add_subdirectory("${KLANG_DIR}/shared" "${CMAKE_CURRENT_BINARY_DIR}/klang_ui")
set(SCHLAG_REQUIRED_KLANG_UI_API 2)
if (NOT "${KLANG_UI_API_VERSION}" STREQUAL "${SCHLAG_REQUIRED_KLANG_UI_API}")
    message(FATAL_ERROR
        "SCHLAG requires KLANG UI kit API ${SCHLAG_REQUIRED_KLANG_UI_API}, "
        "but ${KLANG_DIR} provides ${KLANG_UI_API_VERSION}. Update KLANG "
        "or point KLANG_DIR at a compatible checkout.")
endif()
if (NOT TARGET schlag_ui)
    message(FATAL_ERROR
        "${KLANG_DIR}/shared (API ${KLANG_UI_API_VERSION}) does not provide "
        "the schlag_ui target required by SCHLAG (needs KLANG >= 9065e5f).")
endif()

# Pattern bytes of the imported ELABS RLX pattern sets plus the built-in
# ELABS/ENTROPIA demo projects (64 slots x 3663 bytes per project, see
# src/PatternLibraryData.h), embedded as BinaryData.
juce_add_binary_data(SchlagPatterns
    NAMESPACE SchlagPatterns
    HEADER_NAME SchlagPatternsData.h
    SOURCES presets/library/patterns.bin presets/elabs_patterns.bin
)

# Factory user samples shipped with SCHLAG (oscillator waves 6..: the 9 short
# Catalyst one-shot WAVs from the Catalyst reference project followed by the
# 16 TR-Patches one-shots from Björn Fogelberg's TR-707/808/909 patch set).
# User-imported samples live in Documents/SCHLAG/samples and are appended
# after these.
juce_add_binary_data(SchlagSamples
    NAMESPACE SchlagSamples
    HEADER_NAME SchlagSamplesData.h
    SOURCES
        presets/samples/catalyst/00-cut.wav
        presets/samples/catalyst/01-unohit.wav
        presets/samples/catalyst/02-dee.wav
        presets/samples/catalyst/03-lah.wav
        presets/samples/catalyst/04-re.wav
        presets/samples/catalyst/06-ta.wav
        presets/samples/catalyst/08-stik.wav
        presets/samples/catalyst/09-klang.wav
        presets/samples/catalyst/10-sproing.wav
        "presets/samples/TR-Patches/01-TR-707 Kick.wav"
        "presets/samples/TR-Patches/02-TR-707 Snare.wav"
        "presets/samples/TR-Patches/03-TR-808 Snare.wav"
        "presets/samples/TR-Patches/04-TR-909 Snare.wav"
        "presets/samples/TR-Patches/05-TR-909 Clap.wav"
        "presets/samples/TR-Patches/06-DR-110 Hat Closed.wav"
        "presets/samples/TR-Patches/07-TR-808 Hat Open.wav"
        "presets/samples/TR-Patches/08-TR-808 Ride.wav"
        "presets/samples/TR-Patches/09-TR-909 Hat Open.wav"
        "presets/samples/TR-Patches/10-TR-909 Crash.wav"
        "presets/samples/TR-Patches/11-TR-909 Ride.wav"
        "presets/samples/TR-Patches/12-Superkick.wav"
        "presets/samples/TR-Patches/13-TR-808 Rimshot.wav"
        "presets/samples/TR-Patches/14-TR-808 Cowbell.wav"
        "presets/samples/TR-Patches/15-TR-707 Rimshot.wav"
        "presets/samples/TR-Patches/16-TR-707 Hat Open.wav"
)

juce_add_gui_app(SCHLAGMockup
    PRODUCT_NAME "SCHLAG Mockup"
    COMPANY_NAME "studioBischof"
    BUNDLE_ID "com.studiobischof.schlag.mockup"
    VERSION ${PROJECT_VERSION}
)

target_sources(SCHLAGMockup PRIVATE
    src/Main.cpp
    src/SchlagData.h
    src/SchlagParameters.cpp
    src/ui/SchlagEditorComponent.cpp
    src/ui/SchlagLogo.cpp
    src/ui/FxPage.cpp
    src/ui/SeqPage.cpp
    src/ui/MorphPage.cpp
    src/ui/SettingsPage.cpp
    src/ui/Snapshot.cpp
    src/model/PatternModel.cpp
    src/model/PresetManager.cpp
    src/model/SampleLibrary.cpp
)

target_include_directories(SCHLAGMockup PRIVATE
    src
)

target_compile_definitions(SCHLAGMockup PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_REPORT_APP_USAGE=0
    SCHLAG_VERSION_STRING="${PROJECT_VERSION}"
)

target_link_libraries(SCHLAGMockup PRIVATE
    schlag_ui
    SchlagPatterns
    SchlagSamples
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
)

# ---------------------------------------------------------------------------
# LXR-02 firmware engine as STATIC lib.
# The 48 C sources are compiled to COFF objects by zig cc (MSVC target) and
# imported into the library as external objects; MSVC links everything.
# ---------------------------------------------------------------------------

set(SCHLAG_ZIG_DEFAULT "${CMAKE_CURRENT_SOURCE_DIR}/../LXR-02/.toolchain/zig-x86_64-windows-0.17.1/zig.exe")
if(NOT EXISTS "${SCHLAG_ZIG_DEFAULT}")
    set(SCHLAG_ZIG_DEFAULT "zig")
endif()
set(SCHLAG_ZIG "${SCHLAG_ZIG_DEFAULT}" CACHE FILEPATH "Zig compiler used to build the LXR engine COFF objects")

set(SCHLAG_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/engine")
set(SCHLAG_ZIG_HAL_HEADER "${SCHLAG_ENGINE_DIR}/shim/stm32f7xx_hal.h")
set(SCHLAG_ENGINE_OBJ_DIR "${CMAKE_CURRENT_BINARY_DIR}/lxr_engine_obj")

file(GLOB_RECURSE SCHLAG_ENGINE_SOUNDENGINE_SOURCES "${SCHLAG_ENGINE_DIR}/firmware/Core/Src/Soundengine/*.c")
list(SORT SCHLAG_ENGINE_SOUNDENGINE_SOURCES)

set(SCHLAG_ENGINE_EXCLUDE
    "Soundengine/Soundengine.c"
    "Soundengine/cs4344_cs5343.c"
    "Soundengine/AudioCodecManager.c"
    "Soundengine/TriggerOut.c"
    "Soundengine/USB/"
    "Soundengine/MIDI/Uart.c"
    "Soundengine/MIDI/CortexParser.c"
)

# Engine objects only depend on their .c source explicitly; list all firmware
# headers so OscInfo/struct layout changes rebuild every object consistently.
file(GLOB_RECURSE SCHLAG_ENGINE_HEADERS
    "${SCHLAG_ENGINE_DIR}/firmware/Core/Inc/*.h"
    "${SCHLAG_ENGINE_DIR}/shim/*.h")

set(SCHLAG_ENGINE_SOURCES)
foreach(src IN LISTS SCHLAG_ENGINE_SOUNDENGINE_SOURCES)
    file(RELATIVE_PATH rel "${SCHLAG_ENGINE_DIR}/firmware/Core/Src" "${src}")
    string(REPLACE "\\" "/" rel "${rel}")
    set(excluded FALSE)
    foreach(pat IN LISTS SCHLAG_ENGINE_EXCLUDE)
        string(FIND "${rel}" "${pat}" pos)
        if(NOT pos EQUAL -1)
            set(excluded TRUE)
        endif()
    endforeach()
    if(NOT excluded)
        list(APPEND SCHLAG_ENGINE_SOURCES "${src}")
    endif()
endforeach()

list(APPEND SCHLAG_ENGINE_SOURCES
    "${SCHLAG_ENGINE_DIR}/firmware/Core/Src/Preset/initKit.c"
    "${SCHLAG_ENGINE_DIR}/firmware/Core/Src/menu/Cc2Text.c"
    "${SCHLAG_ENGINE_DIR}/lxr_bridge.c"
    "${SCHLAG_ENGINE_DIR}/lxr_entropia.c"
    "${SCHLAG_ENGINE_DIR}/lxr_stubs.c"
)

list(LENGTH SCHLAG_ENGINE_SOURCES SCHLAG_ENGINE_SOURCE_COUNT)
message(STATUS "lxr_engine: ${SCHLAG_ENGINE_SOURCE_COUNT} C sources (zig cc -> COFF), zig: ${SCHLAG_ZIG}")
if(NOT SCHLAG_ENGINE_SOURCE_COUNT EQUAL 49)
    message(FATAL_ERROR "lxr_engine: expected 49 C sources, got ${SCHLAG_ENGINE_SOURCE_COUNT}")
endif()

set(SCHLAG_ENGINE_OBJS)
foreach(src IN LISTS SCHLAG_ENGINE_SOURCES)
    if(src MATCHES "/firmware/Core/Src/(.+)$")
        set(rel "${CMAKE_MATCH_1}")
    else()
        get_filename_component(rel "${src}" NAME)
    endif()
    string(REPLACE "\\" "/" rel "${rel}")
    string(REPLACE "/" "_" obj_name "${rel}")
    set(obj "${SCHLAG_ENGINE_OBJ_DIR}/${obj_name}.obj")

    add_custom_command(
        OUTPUT "${obj}"
        COMMAND "${SCHLAG_ZIG}" cc
            -target x86_64-windows-msvc
            -std=gnu11 -O3 -w
            -D_USE_MATH_DEFINES -D_CRT_SECURE_NO_WARNINGS
            "-Dsection(x)=used" "-Dinline="
            -include "${SCHLAG_ZIG_HAL_HEADER}"
            "-I${SCHLAG_ENGINE_DIR}/shim"
            "-I${SCHLAG_ENGINE_DIR}/firmware/Core/Inc"
            "-I${SCHLAG_ENGINE_DIR}/firmware/Core/Inc/Soundengine"
            "-I${SCHLAG_ENGINE_DIR}/firmware/Core/Inc/Soundengine/DSPAudio"
            -c "${src}"
            -o "${obj}"
        DEPENDS "${src}" "${SCHLAG_ZIG_HAL_HEADER}" ${SCHLAG_ENGINE_HEADERS}
            "${SCHLAG_ENGINE_DIR}/lxr_bridge.h"
        COMMENT "zig cc ${obj_name}.obj"
        VERBATIM
    )
    list(APPEND SCHLAG_ENGINE_OBJS "${obj}")
endforeach()

# Runtime shim (__extendhfsf2 / __truncsfhf2 / _fltused) must be compiled by the
# same zig cc toolchain: its __fp16 parameters / return values have to match the
# xmm0 calling convention of the engine objects. MSVC cl has no __fp16.
set(SCHLAG_RUNTIME_SHIM_OBJ "${SCHLAG_ENGINE_OBJ_DIR}/runtime_shim.c.obj")
add_custom_command(
    OUTPUT "${SCHLAG_RUNTIME_SHIM_OBJ}"
    COMMAND "${SCHLAG_ZIG}" cc
        -target x86_64-windows-msvc
        -std=gnu11 -O3 -w
        -D_CRT_SECURE_NO_WARNINGS
        -c "${SCHLAG_ENGINE_DIR}/runtime_shim.c"
        -o "${SCHLAG_RUNTIME_SHIM_OBJ}"
    DEPENDS "${SCHLAG_ENGINE_DIR}/runtime_shim.c"
    COMMENT "zig cc runtime_shim.c.obj"
    VERBATIM
)
list(APPEND SCHLAG_ENGINE_OBJS "${SCHLAG_RUNTIME_SHIM_OBJ}")

set_source_files_properties(${SCHLAG_ENGINE_OBJS} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)

# The engine keeps all of its state in C globals, so the plugin may not link
# it directly: multiple plugin instances in one process would share those
# globals. Instead the objects are linked into lxr_engine.dll, embedded into
# the plugin binaries, and every LxrEngine loads its own private copy.
add_library(lxr_engine_dll SHARED ${SCHLAG_ENGINE_OBJS} engine/lxr_dll_anchor.c)
set_target_properties(lxr_engine_dll PROPERTIES
    LINKER_LANGUAGE C
    OUTPUT_NAME "lxr_engine"
    PREFIX ""
    WINDOWS_EXPORT_ALL_SYMBOLS TRUE
    ARCHIVE_OUTPUT_NAME "lxr_engine_dll"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/engine_dll"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/engine_dll"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/engine_dll"
)
target_include_directories(lxr_engine_dll PUBLIC
    engine
    engine/shim
    engine/firmware/Core/Inc
    engine/firmware/Core/Inc/Soundengine
    engine/firmware/Core/Inc/Soundengine/DSPAudio
)
target_compile_definitions(lxr_engine_dll PUBLIC _USE_MATH_DEFINES)

find_package(Python3 COMPONENTS Interpreter QUIET)
if(NOT Python3_EXECUTABLE)
    find_program(Python3_EXECUTABLE NAMES python python3 REQUIRED)
endif()
set(SCHLAG_ENGINE_EMBED_CPP "${CMAKE_BINARY_DIR}/generated/LxrEngineDllData.cpp")
add_custom_command(
    OUTPUT "${SCHLAG_ENGINE_EMBED_CPP}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_binary.py"
            "$<TARGET_FILE:lxr_engine_dll>" "${SCHLAG_ENGINE_EMBED_CPP}"
            "kLxrEngineDll" "kLxrEngineDllSize"
    DEPENDS lxr_engine_dll "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_binary.py"
    COMMENT "Embedding lxr_engine.dll"
    VERBATIM
)
set_source_files_properties("${SCHLAG_ENGINE_EMBED_CPP}" PROPERTIES GENERATED TRUE)

# ---------------------------------------------------------------------------
# SCHLAG plugin: VST3 + Standalone; CLAP with -DSCHLAG_CLAP=ON in a separate
# build directory (like KLANG's KLANG_CLAP_PROTOTYPE).
# ---------------------------------------------------------------------------

option(SCHLAG_CLAP "Also build the CLAP format (SCHLAG_CLAP target)" OFF)

set(SCHLAG_SHARED_SOURCES
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/McpControl.cpp
    src/SchlagParameters.cpp
    src/engine/LxrEngine.cpp
    src/engine/LxrResampler.cpp
    src/engine/SeqClock.cpp
    src/model/PatternModel.cpp
    src/model/PresetManager.cpp
    src/ui/SchlagEditorComponent.cpp
    src/ui/SchlagLogo.cpp
    src/ui/FxPage.cpp
    src/ui/SeqPage.cpp
    src/ui/MorphPage.cpp
    src/ui/SettingsPage.cpp
    src/ui/Snapshot.cpp
    src/model/SampleLibrary.cpp
)

set(SCHLAG_SHARED_INCLUDE_DIRS
    src
)

set(SCHLAG_SHARED_DEFINES
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_ASIO=1
    SCHLAG_VERSION_STRING="${PROJECT_VERSION}"
)

if (SCHLAG_CLAP)
    add_subdirectory("${KLANG_DIR}/vendor/clap-juce-extensions"
                     "${CMAKE_CURRENT_BINARY_DIR}/clap-juce-extensions"
                     EXCLUDE_FROM_ALL)
endif()

juce_add_plugin(SCHLAG
    PRODUCT_NAME "SCHLAG"
    COMPANY_NAME "studioBischof"
    BUNDLE_ID "com.studiobischof.schlag"
    VERSION ${PROJECT_VERSION}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Bjrn
    PLUGIN_CODE Schg
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/icons/SCHLAG_icon.svg"
    FORMATS VST3 Standalone
    VST3_CATEGORIES "Instrument"
)

set(SCHLAG_ENGINE_INCLUDE_DIRS
    engine
    engine/shim
    engine/firmware/Core/Inc
    engine/firmware/Core/Inc/Soundengine
    engine/firmware/Core/Inc/Soundengine/DSPAudio
)

target_sources(SCHLAG PRIVATE ${SCHLAG_SHARED_SOURCES} ${SCHLAG_ENGINE_EMBED_CPP})
target_include_directories(SCHLAG PRIVATE ${SCHLAG_SHARED_INCLUDE_DIRS} ${SCHLAG_ENGINE_INCLUDE_DIRS})
target_compile_definitions(SCHLAG PRIVATE ${SCHLAG_SHARED_DEFINES})
target_link_libraries(SCHLAG PRIVATE
    schlag_ui
    SchlagPatterns
    SchlagSamples
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
)

if (SCHLAG_CLAP)
    target_compile_definitions(SCHLAG PRIVATE SCHLAG_CLAP=1)
    clap_juce_extensions_plugin(TARGET SCHLAG
        CLAP_ID "com.studiobischof.schlag"
        CLAP_FEATURES instrument synthesizer
        CLAP_PROCESS_EVENTS_RESOLUTION_SAMPLES 64
    )
endif()

# The standalone app is built only on request, never as part of a default
# build: cmake --build build --config Release --target SCHLAG_Standalone
if (TARGET SCHLAG_Standalone)
    set_target_properties(SCHLAG_Standalone PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()

# ---------------------------------------------------------------------------
# Deploy built plugin bundles to the DAW scan folders Bitwig reads:
#   ../VST3/SCHLAG.vst3 and ../CLAP/SCHLAG.clap
# The KLANG deploy helper also handles bundles locked by a running host.
# ---------------------------------------------------------------------------

get_filename_component(SCHLAG_DEPLOY_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(SCHLAG_DEPLOY_SCRIPT "${KLANG_DIR}/cmake/deploy-vst3.ps1")
set(SCHLAG_VST3_DEPLOY_SOURCE
    "${CMAKE_CURRENT_BINARY_DIR}/SCHLAG_artefacts/$<CONFIG>/VST3/SCHLAG.vst3")
set(SCHLAG_CLAP_DEPLOY_SOURCE
    "${CMAKE_CURRENT_BINARY_DIR}/SCHLAG_artefacts/$<CONFIG>/CLAP/SCHLAG.clap")

if (TARGET SCHLAG_VST3 AND EXISTS "${SCHLAG_DEPLOY_SCRIPT}")
    add_custom_command(TARGET SCHLAG_VST3 POST_BUILD
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                -File "${SCHLAG_DEPLOY_SCRIPT}"
                -Source "${SCHLAG_VST3_DEPLOY_SOURCE}"
                -Dest "${SCHLAG_DEPLOY_ROOT}/VST3/SCHLAG.vst3"
        COMMENT "Deploying SCHLAG.vst3 to ${SCHLAG_DEPLOY_ROOT}/VST3"
        VERBATIM)
endif()

if (TARGET SCHLAG_CLAP AND EXISTS "${SCHLAG_DEPLOY_SCRIPT}")
    add_custom_command(TARGET SCHLAG_CLAP POST_BUILD
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                -File "${SCHLAG_DEPLOY_SCRIPT}"
                -Source "${SCHLAG_CLAP_DEPLOY_SOURCE}"
                -Dest "${SCHLAG_DEPLOY_ROOT}/CLAP/SCHLAG.clap"
        COMMENT "Deploying SCHLAG.clap to ${SCHLAG_DEPLOY_ROOT}/CLAP"
        VERBATIM)
endif()

# ---------------------------------------------------------------------------
# Headless render / smoke / snapshot console app (SCHLAGRender)
# ---------------------------------------------------------------------------

juce_add_console_app(SCHLAGRender
    PRODUCT_NAME "SCHLAGRender"
)

target_sources(SCHLAGRender PRIVATE
    src/RenderTest.cpp
    ${SCHLAG_SHARED_SOURCES}
    ${SCHLAG_ENGINE_EMBED_CPP}
)

# Audio-safety check limits: single source of truth is
# tools/audio-safety-limits.json; CMake generates AudioSafetyLimits.h for
# SCHLAGRender. Mirrors the KLANG audio-safety gate.
set(SCHLAG_SAFETY_LIMITS_JSON "${CMAKE_CURRENT_SOURCE_DIR}/tools/audio-safety-limits.json")
set(SCHLAG_SAFETY_LIMITS_TEMPLATE "${CMAKE_CURRENT_SOURCE_DIR}/src/AudioSafetyLimits.h.in")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${SCHLAG_SAFETY_LIMITS_JSON}" "${SCHLAG_SAFETY_LIMITS_TEMPLATE}")
file(READ "${SCHLAG_SAFETY_LIMITS_JSON}" SCHLAG_SAFETY_LIMITS_RAW)
string(JSON SCHLAG_SAFETY_HPF_HZ GET "${SCHLAG_SAFETY_LIMITS_RAW}" outputStage hpfHz)
string(JSON SCHLAG_SAFETY_KNEE_START GET "${SCHLAG_SAFETY_LIMITS_RAW}" outputStage kneeStart)
string(JSON SCHLAG_SAFETY_CEILING_LINEAR GET "${SCHLAG_SAFETY_LIMITS_RAW}" outputStage ceilingLinear)
string(JSON SCHLAG_SAFETY_DC_GUARD_THRESHOLD GET "${SCHLAG_SAFETY_LIMITS_RAW}" outputStage dcGuardThreshold)
string(JSON SCHLAG_SAFETY_DC_GUARD_RELEASE GET "${SCHLAG_SAFETY_LIMITS_RAW}" outputStage dcGuardRelease)
string(JSON SCHLAG_SAFETY_MAX_PEAK GET "${SCHLAG_SAFETY_LIMITS_RAW}" checks maxPeak)
string(JSON SCHLAG_SAFETY_MAX_RMS100 GET "${SCHLAG_SAFETY_LIMITS_RAW}" checks maxRms100)
string(JSON SCHLAG_SAFETY_MAX_DC GET "${SCHLAG_SAFETY_LIMITS_RAW}" checks maxDc)
string(JSON SCHLAG_SAFETY_MAX_SLEW GET "${SCHLAG_SAFETY_LIMITS_RAW}" checks maxSlew)
string(JSON SCHLAG_SAFETY_MAX_SUB_RMS GET "${SCHLAG_SAFETY_LIMITS_RAW}" checks maxSubRms)
string(JSON SCHLAG_SAFETY_MAX_ULTRA_RMS GET "${SCHLAG_SAFETY_LIMITS_RAW}" checks maxUltraRms)
string(JSON SCHLAG_SAFETY_IDLE_PEAK GET "${SCHLAG_SAFETY_LIMITS_RAW}" checks idlePeak)
string(JSON SCHLAG_SAFETY_SUSTAINED_TAIL_MIN_RMS GET "${SCHLAG_SAFETY_LIMITS_RAW}" checks sustainedTailMinRms)
configure_file("${SCHLAG_SAFETY_LIMITS_TEMPLATE}" "${CMAKE_CURRENT_BINARY_DIR}/generated/AudioSafetyLimits.h" @ONLY)
if (TARGET SCHLAG)
    target_include_directories(SCHLAG PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
endif()

target_include_directories(SCHLAGRender PRIVATE ${SCHLAG_SHARED_INCLUDE_DIRS} ${SCHLAG_ENGINE_INCLUDE_DIRS} "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(SCHLAGRender PRIVATE ${SCHLAG_SHARED_DEFINES}
    SCHLAG_DISABLE_SAVED_UI_SETTINGS=1)
target_link_libraries(SCHLAGRender PRIVATE
    schlag_ui
    SchlagPatterns
    SchlagSamples
    juce::juce_audio_processors
    juce::juce_audio_formats
    juce::juce_dsp
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
)

# ---------------------------------------------------------------------------
# Standalone unit tests (PatternModel, ported from LXR-02/src/seq.rs)
# ---------------------------------------------------------------------------

add_executable(SCHLAGTests
    tests/PatternModelTest.cpp
    src/model/PatternModel.cpp
)
target_include_directories(SCHLAGTests PRIVATE src)
set_target_properties(SCHLAGTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/SCHLAGTests_artefacts"
)
