cmake_minimum_required(VERSION 3.22)

project(LACHGuitarPolish VERSION 0.1.0 LANGUAGES C CXX)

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

set(LGP_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND LGP_FORMATS AU)
endif()

juce_add_plugin(LACHGuitarPolish
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachguitarpolish
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lgpl
    PRODUCT_NAME "LACH Guitar Polish"
    FORMATS ${LGP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx EQ
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(LGP_SOURCES
    Source/ToneEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(LACHGuitarPolish PRIVATE ${LGP_SOURCES})

juce_add_binary_data(LACHGuitarPolishAssets SOURCES
    Resources/lach_logo.png
    Resources/reels.jpg
    Resources/room.jpg)

set(LGP_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(LACHGuitarPolish PUBLIC ${LGP_DEFS})

target_link_libraries(LACHGuitarPolish
    PRIVATE
        LACHGuitarPolishAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: checks the sound (curve, smart cuts, compressor, tape, room, zero latency, no clicks),
# the plugin (undo, presets, chain order, state) and renders a picture of the interface.
option(LGP_BUILD_TESTS "Build the test program" ON)
if(LGP_BUILD_TESTS)
    juce_add_console_app(LACHGuitarPolishTests PRODUCT_NAME "LACHGuitarPolishTests")
    target_sources(LACHGuitarPolishTests PRIVATE Tests/Tests.cpp ${LGP_SOURCES})
    target_compile_definitions(LACHGuitarPolishTests PRIVATE ${LGP_DEFS}
        JucePlugin_Name="LACH Guitar Polish"
        JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(LACHGuitarPolishTests PRIVATE
        LACHGuitarPolishAssets
        juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
