cmake_minimum_required(VERSION 3.22)

project(LACHStrummer VERSION 0.1.0 LANGUAGES C CXX)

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

set(LCH_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND LCH_FORMATS AU)
endif()

# Loaded as an instrument that makes no sound and sends MIDI out: this is the way
# Ableton accepts it (another track takes "MIDI From: LACH Strummer").
juce_add_plugin(LACHStrummer
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachstrummer
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lstr
    PRODUCT_NAME "LACH Strummer"
    FORMATS ${LCH_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)

set(LCH_SOURCES
    Source/StrumEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(LACHStrummer PRIVATE ${LCH_SOURCES})

juce_add_binary_data(LACHStrummerAssets SOURCES Resources/lach_logo.png)

set(LCH_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHStrummer PUBLIC ${LCH_DEFS})

target_link_libraries(LACHStrummer
    PRIVATE
        LACHStrummerAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: strum order and timing, note lengths kept, no stuck notes, and pictures of the interface.
option(LCH_BUILD_TESTS "Build the test program" ON)
if(LCH_BUILD_TESTS)
    juce_add_console_app(LACHStrummerTests PRODUCT_NAME "LACHStrummerTests")
    target_sources(LACHStrummerTests PRIVATE Tests/Tests.cpp ${LCH_SOURCES})
    target_compile_definitions(LACHStrummerTests PRIVATE ${LCH_DEFS}
        JucePlugin_Name="LACH Strummer")
    target_link_libraries(LACHStrummerTests PRIVATE
        LACHStrummerAssets
        juce::juce_audio_utils
        juce::juce_recommended_config_flags)
endif()
