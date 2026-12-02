cmake_minimum_required(VERSION 3.22)

# macOS 11 (Big Sur) on Intel is the minimum; build universal (x86_64 + arm64).
# No -march flags anywhere: the DSP is scalar C++ and runs on any x86-64 (no AVX2 needed).
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "macOS architectures")
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # static CRT: no VC++ redist needed
endif()
project(ClatterKeys VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- Core engine (no JUCE dependency, unit-testable) ----
add_library(clatterkeys_engine STATIC
    Source/engine/Engine.cpp
    Source/engine/Presets.cpp)
target_include_directories(clatterkeys_engine PUBLIC Source/engine)
set_target_properties(clatterkeys_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

option(CLATTERKEYS_BUILD_TESTS "Build engine tests" ON)
if(CLATTERKEYS_BUILD_TESTS)
    add_executable(clatterkeys_tests tests/EngineTests.cpp)
    target_link_libraries(clatterkeys_tests PRIVATE clatterkeys_engine)
    enable_testing()
    add_test(NAME engine COMMAND clatterkeys_tests)
endif()

option(CLATTERKEYS_BUILD_PLUGIN "Build the JUCE plugin" ON)
if(NOT CLATTERKEYS_BUILD_PLUGIN)
    return()
endif()

# ---- JUCE ----
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(CLATTERKEYS_PLUGIN_SOURCES
    Source/plugin/PluginProcessor.cpp
    Source/plugin/PluginEditor.cpp
    Source/plugin/Themes.cpp)

set(CLATTERKEYS_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND CLATTERKEYS_FORMATS AU)
endif()

juce_add_plugin(ClatterKeys
    COMPANY_NAME "Clatter Keys Audio"
    PLUGIN_MANUFACTURER_CODE Cltk
    PLUGIN_CODE Clk1
    FORMATS ${CLATTERKEYS_FORMATS}
    PRODUCT_NAME "Clatter Keys"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)
target_sources(ClatterKeys PRIVATE ${CLATTERKEYS_PLUGIN_SOURCES})
target_compile_definitions(ClatterKeys PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(ClatterKeys
    PRIVATE
        clatterkeys_engine
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- UI snapshot + plugin smoke test (renders the editor to PNG for docs; not shipped) ----
option(CLATTERKEYS_BUILD_SNAPSHOT "Build the UI snapshot / smoke-test tool" OFF)
if(CLATTERKEYS_BUILD_SNAPSHOT)
    juce_add_console_app(ClatterKeysSnapshot PRODUCT_NAME "ClatterKeysSnapshot")
    target_sources(ClatterKeysSnapshot PRIVATE tools/Snapshot.cpp ${CLATTERKEYS_PLUGIN_SOURCES})
    target_compile_definitions(ClatterKeysSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="Clatter Keys" JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(ClatterKeysSnapshot PRIVATE clatterkeys_engine juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
