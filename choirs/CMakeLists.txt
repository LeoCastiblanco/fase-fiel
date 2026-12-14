cmake_minimum_required(VERSION 3.22)

project(LACHLevelChoirs VERSION 0.1.0 LANGUAGES C CXX)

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

set(PML_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PML_FORMATS AU)
endif()

juce_add_plugin(LACHChoirs
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachlevelchoirs
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lchr
    PRODUCT_NAME "LACH Level Choirs"
    FORMATS ${PML_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(PML_SOURCES
    Source/LevelEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ConsoleLook.cpp)

target_sources(LACHChoirs PRIVATE ${PML_SOURCES})

juce_add_binary_data(LACHChoirsAssets SOURCES Resources/lach_logo.png)

set(PML_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHChoirs PUBLIC ${PML_DEFS})

target_link_libraries(LACHChoirs
    PRIVATE
        LACHChoirsAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: levels a synthetic vocal (soft/loud syllables, breaths, "s" sounds), runs the plugin
# through a simulated capture and playback, and renders pictures of the interface.
option(PML_BUILD_TESTS "Build the test program" ON)
if(PML_BUILD_TESTS)
    juce_add_console_app(LACHChoirsTests PRODUCT_NAME "LACHChoirsTests")
    target_sources(LACHChoirsTests PRIVATE Tests/Tests.cpp ${PML_SOURCES})
    target_compile_definitions(LACHChoirsTests PRIVATE ${PML_DEFS}
        JucePlugin_Name="LACH Level Choirs")
    target_link_libraries(LACHChoirsTests PRIVATE
        LACHChoirsAssets
        juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
