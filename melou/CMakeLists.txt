cmake_minimum_required(VERSION 3.22)

project(LACHMelou VERSION 0.1.0 LANGUAGES C CXX)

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

juce_add_plugin(LACHMelou
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachmelou
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lmel
    PRODUCT_NAME "LACH Mellow"
    FORMATS ${LCH_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)

set(LCH_SOURCES
    Source/Theory.cpp
    Source/Synth.cpp
    Source/Presets.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/MelouLook.cpp
    Source/StrumEngine.cpp)

target_sources(LACHMelou PRIVATE ${LCH_SOURCES})

juce_add_binary_data(LACHMelouAssets SOURCES Resources/lach_logo.png)

set(LCH_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHMelou PUBLIC ${LCH_DEFS})

target_link_libraries(LACHMelou
    PRIVATE
        LACHMelouAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: theory, ladder filter, arpeggiator, every preset renders cleanly,
# MIDI drag file, state, and a picture of the interface.
option(LCH_BUILD_TESTS "Build the test program" ON)
if(LCH_BUILD_TESTS)
    juce_add_console_app(LACHMelouTests PRODUCT_NAME "LACHMelouTests")
    target_sources(LACHMelouTests PRIVATE Tests/Tests.cpp ${LCH_SOURCES})
    target_compile_definitions(LACHMelouTests PRIVATE ${LCH_DEFS}
        JucePlugin_Name="LACH Mellow")
    target_link_libraries(LACHMelouTests PRIVATE
        LACHMelouAssets
        juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
