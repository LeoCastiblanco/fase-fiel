cmake_minimum_required(VERSION 3.22)

project(LACHClean VERSION 0.1.0 LANGUAGES C CXX)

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

set(LCL_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND LCL_FORMATS AU)
endif()

juce_add_plugin(LACHClean
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachclean
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lcln
    PRODUCT_NAME "LACH Clean"
    FORMATS ${LCL_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(LCL_SOURCES
    Source/LevelEngine.cpp
    Source/CleanEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/CleanLook.cpp)

target_sources(LACHClean PRIVATE ${LCL_SOURCES})

juce_add_binary_data(LACHCleanAssets SOURCES Resources/lach_logo.png)

set(LCL_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHClean PUBLIC ${LCL_DEFS})

target_link_libraries(LACHClean
    PRIVATE
        LACHCleanAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: a synthetic multitrack session (voice with breaths, kick, tom mic with kick bleed),
# checks what is kept and silenced, hand edits, undo, export, and renders the interface.
option(LCL_BUILD_TESTS "Build the test program" ON)
if(LCL_BUILD_TESTS)
    juce_add_console_app(LACHCleanTests PRODUCT_NAME "LACHCleanTests")
    target_sources(LACHCleanTests PRIVATE Tests/Tests.cpp ${LCL_SOURCES})
    target_compile_definitions(LACHCleanTests PRIVATE ${LCL_DEFS}
        JucePlugin_Name="LACH Clean"
        JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(LACHCleanTests PRIVATE
        LACHCleanAssets
        juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
