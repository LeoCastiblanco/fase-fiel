cmake_minimum_required(VERSION 3.22)

project(PimpMyDrums VERSION 0.1.0 LANGUAGES C CXX)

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

set(PMD_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PMD_FORMATS AU)
endif()

juce_add_plugin(PimpMyDrums
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.pimpmydrums
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lpmd
    PRODUCT_NAME "LACH Drums"
    FORMATS ${PMD_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(PMD_SOURCES
    Source/DrumEngine.cpp
    Source/DrumGroup.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/SunburstLook.cpp)

target_sources(PimpMyDrums PRIVATE ${PMD_SOURCES})

juce_add_binary_data(PimpMyDrumsAssets SOURCES Resources/lach_logo.png)

set(PMD_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(PimpMyDrums PUBLIC ${PMD_DEFS})

target_link_libraries(PimpMyDrums
    PRIVATE
        PimpMyDrumsAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: a synthetic multitrack kit (with a long crash) is aligned; checks that the hits land
# on the grid, that every microphone keeps its exact timing (phase), that no crossfade clicks
# or dips, runs several copies of the plugin through a simulated Ableton, and renders a
# picture of the interface.
option(PMD_BUILD_TESTS "Build the test program" ON)
if(PMD_BUILD_TESTS)
    juce_add_console_app(PimpMyDrumsTests PRODUCT_NAME "PimpMyDrumsTests")
    target_sources(PimpMyDrumsTests PRIVATE Tests/Tests.cpp ${PMD_SOURCES})
    target_compile_definitions(PimpMyDrumsTests PRIVATE ${PMD_DEFS}
        JucePlugin_Name="LACH Drums")
    target_link_libraries(PimpMyDrumsTests PRIVATE
        PimpMyDrumsAssets
        juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
