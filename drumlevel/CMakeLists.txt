cmake_minimum_required(VERSION 3.22)

project(LACHDrumLevel VERSION 0.1.0 LANGUAGES C CXX)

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

set(DL_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND DL_FORMATS AU)
endif()

juce_add_plugin(LACHDrumLevel
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachdrumlevel
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Ldlv
    PRODUCT_NAME "LACH Drum Level"
    FORMATS ${DL_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(DL_SOURCES
    Source/DrumLevelEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/GoldLook.cpp)

target_sources(LACHDrumLevel PRIVATE ${DL_SOURCES})

juce_add_binary_data(LACHDrumLevelAssets SOURCES Resources/lach_logo.png)

set(DL_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHDrumLevel PUBLIC ${DL_DEFS})

target_link_libraries(LACHDrumLevel
    PRIVATE
        LACHDrumLevelAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: synthetic drums (kick, snare, hats, ghost notes) with very uneven hits; checks every hit
# lands on the target, that the shape of each hit is untouched, and renders the interface.
option(DL_BUILD_TESTS "Build the test program" ON)
if(DL_BUILD_TESTS)
    juce_add_console_app(LACHDrumLevelTests PRODUCT_NAME "LACHDrumLevelTests")
    target_sources(LACHDrumLevelTests PRIVATE Tests/Tests.cpp ${DL_SOURCES})
    target_compile_definitions(LACHDrumLevelTests PRIVATE ${DL_DEFS}
        JucePlugin_Name="LACH Drum Level"
        JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(LACHDrumLevelTests PRIVATE
        LACHDrumLevelAssets
        juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
