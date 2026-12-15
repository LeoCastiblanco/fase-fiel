cmake_minimum_required(VERSION 3.22)

project(LACHWall VERSION 0.1.0 LANGUAGES C CXX)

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

set(LW_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND LW_FORMATS AU)
endif()

juce_add_plugin(LACHWall
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachwall
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lwal
    PRODUCT_NAME "LACH Wall"
    FORMATS ${LW_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics Mastering
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(LW_SOURCES
    Source/WallEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(LACHWall PRIVATE ${LW_SOURCES})

juce_add_binary_data(LACHWallAssets SOURCES Resources/lach_logo.png)

set(LW_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHWall PUBLIC ${LW_DEFS})

target_link_libraries(LACHWall
    PRIVATE
        LACHWallAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: true-peak ceiling on sweeps, impulses and inter-sample test signals, latency and
# DELTA alignment, loudness meter accuracy; renders pictures of the interface and processes WAV files.
option(LW_BUILD_TESTS "Build the test program" ON)
if(LW_BUILD_TESTS)
    juce_add_console_app(LACHWallTests PRODUCT_NAME "LACHWallTests")
    target_sources(LACHWallTests PRIVATE Tests/Tests.cpp ${LW_SOURCES})
    target_compile_definitions(LACHWallTests PRIVATE ${LW_DEFS}
        JucePlugin_Name="LACH Wall")
    target_link_libraries(LACHWallTests PRIVATE
        LACHWallAssets
        juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
