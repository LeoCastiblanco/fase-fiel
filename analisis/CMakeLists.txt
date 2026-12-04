cmake_minimum_required(VERSION 3.22)

project(LACHPIAnalisis VERSION 0.1.0 LANGUAGES C CXX)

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

set(PIA_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PIA_FORMATS AU)
endif()

juce_add_plugin(PIAnalisis
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.lachpianalisis
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lpia
    PRODUCT_NAME "LACH P.I Analisis"
    FORMATS ${PIA_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(PIA_SOURCES
    Source/Analyzer.cpp
    Source/PluginList.cpp
    Source/PluginBrowser.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(PIAnalisis PRIVATE ${PIA_SOURCES})

juce_add_binary_data(PIAnalisisAssets SOURCES Resources/lach_logo.png)

# Hosting: it loads VST3 plugins (and Audio Units on Mac) inside itself.
set(PIA_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0)
if(APPLE)
    list(APPEND PIA_DEFS JUCE_PLUGINHOST_AU=1)
endif()

target_compile_definitions(PIAnalisis PUBLIC ${PIA_DEFS})

target_link_libraries(PIAnalisis
    PRIVATE
        PIAnalisisAssets
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: measures known test "plugins" (gain, EQ, delay, saturation) and checks the answers,
# then renders pictures of the interface.
option(PIA_BUILD_TESTS "Build the test program" ON)
if(PIA_BUILD_TESTS)
    juce_add_console_app(PIAnalisisTests PRODUCT_NAME "PIAnalisisTests")
    target_sources(PIAnalisisTests PRIVATE Tests/Tests.cpp ${PIA_SOURCES})
    target_compile_definitions(PIAnalisisTests PRIVATE ${PIA_DEFS}
        JucePlugin_Name="LACH P.I Analisis" JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(PIAnalisisTests PRIVATE
        PIAnalisisAssets
        juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
