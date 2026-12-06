cmake_minimum_required(VERSION 3.22)

project(LACHMirror VERSION 0.1.0 LANGUAGES C CXX)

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

juce_add_plugin(LACHMirror
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachmirror
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lmir
    PRODUCT_NAME "LACH Mirror"
    FORMATS ${PML_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect)

file(GLOB WORLD_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/third_party/world/*.cpp)
add_library(world STATIC ${WORLD_SOURCES})
target_include_directories(world PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/world)
set_target_properties(world PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(PML_SOURCES
    Source/LevelEngine.cpp
    Source/MirrorEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ChromeLook.cpp)

target_sources(LACHMirror PRIVATE ${PML_SOURCES})

juce_add_binary_data(LACHMirrorAssets SOURCES Resources/lach_logo.png)

set(PML_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHMirror PUBLIC ${PML_DEFS})

target_link_libraries(LACHMirror
    PRIVATE
        world
        LACHMirrorAssets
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
    juce_add_console_app(LACHMirrorTests PRODUCT_NAME "LACHMirrorTests")
    target_sources(LACHMirrorTests PRIVATE Tests/Tests.cpp ${PML_SOURCES})
    target_compile_definitions(LACHMirrorTests PRIVATE ${PML_DEFS}
        JucePlugin_Name="LACH Mirror")
    target_link_libraries(LACHMirrorTests PRIVATE
        world
        LACHMirrorAssets
        juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
