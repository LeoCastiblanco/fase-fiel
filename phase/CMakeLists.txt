cmake_minimum_required(VERSION 3.22)

project(LACHPhase VERSION 0.1.0 LANGUAGES C CXX)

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

set(LPH_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND LPH_FORMATS AU)
endif()

juce_add_plugin(LACHPhase
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachphaseprism
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lpha
    PRODUCT_NAME "LACH Phase Prism"
    FORMATS ${LPH_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(LPH_SOURCES
    Source/PhaseAnalyzer.cpp
    Source/LinearFixer.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(LACHPhase PRIVATE ${LPH_SOURCES})

juce_add_binary_data(LACHPhaseAssets SOURCES Resources/lach_logo.png)

set(LPH_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHPhase PUBLIC ${LPH_DEFS})

target_link_libraries(LACHPhase
    PRIVATE
        LACHPhaseAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: checks the per-band correlation on known signals (mono, inverted, wide lows,
# delayed side) and renders pictures of the interface.
option(LPH_BUILD_TESTS "Build the test program" ON)
if(LPH_BUILD_TESTS)
    juce_add_console_app(LACHPhaseTests PRODUCT_NAME "LACHPhaseTests")
    target_sources(LACHPhaseTests PRIVATE Tests/Tests.cpp ${LPH_SOURCES})
    target_compile_definitions(LACHPhaseTests PRIVATE ${LPH_DEFS}
        JucePlugin_Name="LACH Phase Prism")
    target_link_libraries(LACHPhaseTests PRIVATE
        LACHPhaseAssets
        juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
