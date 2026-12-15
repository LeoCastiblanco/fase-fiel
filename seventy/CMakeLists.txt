cmake_minimum_required(VERSION 3.22)

project(LACHSeventy VERSION 0.1.0 LANGUAGES C CXX)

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

set(LSV_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND LSV_FORMATS AU)
endif()

juce_add_plugin(LACHSeventy
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachseventy
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lsev
    PRODUCT_NAME "LACH Seventy"
    FORMATS ${LSV_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Drum
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)

set(LSV_SOURCES
    Source/DrumSynth.cpp
    Source/Patterns.cpp
    Source/FX.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/SeventyLook.cpp)

target_sources(LACHSeventy PRIVATE ${LSV_SOURCES})

juce_add_binary_data(LACHSeventyAssets SOURCES
    Resources/lach_logo.png
    Resources/BebasNeue.ttf
    Resources/Inter-Bold.ttf
    Resources/Inter-ExtraBold.ttf
    Resources/LibreBaskerville-Regular.ttf
    Resources/LibreBaskerville-Italic.ttf)

set(LSV_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHSeventy PUBLIC ${LSV_DEFS})

target_link_libraries(LACHSeventy
    PRIVATE
        LACHSeventyAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: every sound renders cleanly, the sequencer hits on time, state survives
# a save/load, accents are right, and pictures of the interface.
option(LSV_BUILD_TESTS "Build the test program" ON)
if(LSV_BUILD_TESTS)
    juce_add_console_app(LACHSeventyTests PRODUCT_NAME "LACHSeventyTests")
    target_sources(LACHSeventyTests PRIVATE Tests/Tests.cpp ${LSV_SOURCES})
    target_compile_definitions(LACHSeventyTests PRIVATE ${LSV_DEFS}
        JucePlugin_Name="LACH Seventy")
    target_link_libraries(LACHSeventyTests PRIVATE
        LACHSeventyAssets
        juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
