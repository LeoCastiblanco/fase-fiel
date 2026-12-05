cmake_minimum_required(VERSION 3.22)

project(FaseFiel VERSION 0.1.0 LANGUAGES C CXX)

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

set(FASEFIEL_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FASEFIEL_FORMATS AU)
endif()

juce_add_plugin(FaseFiel
    COMPANY_NAME "LACH Music"
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Fsfl
    PRODUCT_NAME "LACH Sound Replacement"
    FORMATS ${FASEFIEL_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Drum
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(FASEFIEL_SOURCES
    Source/DrumSlot.cpp
    Source/DefaultSamples.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/RackLookAndFeel.cpp)

target_sources(FaseFiel PRIVATE ${FASEFIEL_SOURCES})

# Images shown in the interface (LEO's LACH music logo).
juce_add_binary_data(FaseFielAssets SOURCES Resources/lach_logo.png)

target_compile_definitions(FaseFiel PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(FaseFiel
    PRIVATE
        FaseFielAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Tests: checks that replaced hits land in phase with the original track,
# and renders a picture of the interface.
option(FASEFIEL_BUILD_TESTS "Build the test program" ON)
if(FASEFIEL_BUILD_TESTS)
    juce_add_console_app(FaseFielTests PRODUCT_NAME "FaseFielTests")
    target_sources(FaseFielTests PRIVATE Tests/Tests.cpp ${FASEFIEL_SOURCES})
    target_compile_definitions(FaseFielTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 FASEFIEL_TESTS=1)
    target_link_libraries(FaseFielTests PRIVATE
        FaseFielAssets
        juce::juce_audio_utils juce::juce_audio_formats
        juce::juce_recommended_config_flags)
endif()
