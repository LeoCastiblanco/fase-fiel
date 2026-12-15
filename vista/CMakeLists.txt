cmake_minimum_required(VERSION 3.22)

project(LACHVista VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
endif()

# JUCE: use a local copy if JUCE_DIR is given, otherwise download it.
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

set(LVI_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND LVI_FORMATS AU)
endif()

juce_add_plugin(LACHVista
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachvista
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lvis
    PRODUCT_NAME "LACH Vista"
    FORMATS ${LVI_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(LVI_SOURCES
    Source/Loudness.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(LACHVista PRIVATE ${LVI_SOURCES})

juce_add_binary_data(LACHVistaAssets SOURCES Resources/lach_logo.png)

set(LVI_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHVista PUBLIC ${LVI_DEFS})

target_link_libraries(LACHVista
    PRIVATE
        LACHVistaAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: EBU test signals (loudness, gating, LRA, true peak), sound untouched,
# and pictures of the interface.
option(LVI_BUILD_TESTS "Build the test program" ON)
if(LVI_BUILD_TESTS)
    juce_add_console_app(LACHVistaTests PRODUCT_NAME "LACHVistaTests")
    target_sources(LACHVistaTests PRIVATE Tests/Tests.cpp ${LVI_SOURCES})
    target_compile_definitions(LACHVistaTests PRIVATE ${LVI_DEFS}
        JucePlugin_Name="LACH Vista")
    target_link_libraries(LACHVistaTests PRIVATE
        LACHVistaAssets
        juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
