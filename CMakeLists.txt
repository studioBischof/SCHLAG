cmake_minimum_required(VERSION 3.22)

project(SCHLAGMockup VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    add_compile_options(/Zc:__cplusplus)
    add_compile_definitions(_USE_MATH_DEFINES)
endif()

set(KLANG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../KLANG")

add_subdirectory("${KLANG_DIR}/vendor/JUCE" "${CMAKE_CURRENT_BINARY_DIR}/JUCE")

# Pattern bytes of the imported ELABS RLX pattern sets (64 slots x 3663 bytes
# per project, see src/PatternLibraryData.h), embedded as BinaryData.
juce_add_binary_data(SchlagPatterns
    NAMESPACE SchlagPatterns
    HEADER_NAME SchlagPatternsData.h
    SOURCES presets/library/patterns.bin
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
)

target_include_directories(SCHLAGMockup PRIVATE
    src
    "${KLANG_DIR}/shared"
    "${KLANG_DIR}/shared/ui"
)

target_compile_definitions(SCHLAGMockup PRIVATE
    KLANG_NEW_THEME=1
    KLANG_CUSTOM_FONT=0
    KLANG_THEME_CUSTOMIZATION=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_REPORT_APP_USAGE=0
)

target_link_libraries(SCHLAGMockup PRIVATE
    SchlagPatterns
    juce::juce_audio_processors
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
if(NOT SCHLAG_ENGINE_SOURCE_COUNT EQUAL 48)
    message(FATAL_ERROR "lxr_engine: expected 48 C sources, got ${SCHLAG_ENGINE_SOURCE_COUNT}")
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
        DEPENDS "${src}" "${SCHLAG_ZIG_HAL_HEADER}"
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

add_library(lxr_engine STATIC ${SCHLAG_ENGINE_OBJS})
set_target_properties(lxr_engine PROPERTIES LINKER_LANGUAGE C)
target_include_directories(lxr_engine PUBLIC
    engine
    engine/shim
    engine/firmware/Core/Inc
    engine/firmware/Core/Inc/Soundengine
    engine/firmware/Core/Inc/Soundengine/DSPAudio
)
target_compile_definitions(lxr_engine PUBLIC _USE_MATH_DEFINES)

# ---------------------------------------------------------------------------
# SCHLAG plugin: VST3 + Standalone; CLAP with -DSCHLAG_CLAP=ON in a separate
# build directory (like KLANG's KLANG_CLAP_PROTOTYPE).
# ---------------------------------------------------------------------------

option(SCHLAG_CLAP "Also build the CLAP format (SCHLAG_CLAP target)" OFF)

set(SCHLAG_SHARED_SOURCES
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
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
)

set(SCHLAG_SHARED_INCLUDE_DIRS
    src
    "${KLANG_DIR}/shared"
    "${KLANG_DIR}/shared/ui"
)

set(SCHLAG_SHARED_DEFINES
    KLANG_NEW_THEME=1
    KLANG_CUSTOM_FONT=0
    KLANG_THEME_CUSTOMIZATION=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_VST3_CAN_REPLACE_VST2=0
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
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Bjrn
    PLUGIN_CODE Schg
    FORMATS VST3 Standalone
    VST3_CATEGORIES "Instrument"
)

target_sources(SCHLAG PRIVATE ${SCHLAG_SHARED_SOURCES})
target_include_directories(SCHLAG PRIVATE ${SCHLAG_SHARED_INCLUDE_DIRS})
target_compile_definitions(SCHLAG PRIVATE ${SCHLAG_SHARED_DEFINES})
target_link_libraries(SCHLAG PRIVATE
    lxr_engine
    SchlagPatterns
    juce::juce_audio_processors
    juce::juce_audio_utils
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

# ---------------------------------------------------------------------------
# Headless render / smoke / snapshot console app (SCHLAGRender)
# ---------------------------------------------------------------------------

juce_add_console_app(SCHLAGRender
    PRODUCT_NAME "SCHLAGRender"
)

target_sources(SCHLAGRender PRIVATE
    src/RenderTest.cpp
    ${SCHLAG_SHARED_SOURCES}
)

target_include_directories(SCHLAGRender PRIVATE ${SCHLAG_SHARED_INCLUDE_DIRS})
target_compile_definitions(SCHLAGRender PRIVATE ${SCHLAG_SHARED_DEFINES})
target_link_libraries(SCHLAGRender PRIVATE
    lxr_engine
    SchlagPatterns
    juce::juce_audio_processors
    juce::juce_audio_formats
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
