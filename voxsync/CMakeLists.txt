cmake_minimum_required(VERSION 3.22)

project(LACHBackground VERSION 0.1.0 LANGUAGES C CXX)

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

set(VOXSYNC_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND VOXSYNC_FORMATS AU)
endif()

juce_add_plugin(VoxSync
    COMPANY_NAME "LACH Music"
    BUNDLE_ID com.lachmusic.voxsync
    PLUGIN_MANUFACTURER_CODE Leom
    PLUGIN_CODE Lvxs
    PRODUCT_NAME "LACH Background"
    FORMATS ${VOXSYNC_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(VOXSYNC_SOURCES
    Source/AlignEngine.cpp
    Source/ClipLocator.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/NeonLookAndFeel.cpp)

target_sources(VoxSync PRIVATE ${VOXSYNC_SOURCES})
# Signalsmith Stretch + Linear (MIT): the natural-sounding time-stretch.
set(VOXSYNC_THIRDPARTY ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/signalsmith-stretch ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/signalsmith-linear/include)
target_include_directories(VoxSync PRIVATE ${VOXSYNC_THIRDPARTY})

juce_add_binary_data(VoxSyncAssets SOURCES Resources/lach_logo.png)

set(VOXSYNC_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(VoxSync PUBLIC ${VOXSYNC_DEFS})

target_link_libraries(VoxSync
    PRIVATE
        VoxSyncAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests: aligns synthetic vocals and checks every syllable lands on the guide,
# runs the plugin through a simulated capture, and renders a picture of the interface.
option(VOXSYNC_BUILD_TESTS "Build the test program" ON)
if(VOXSYNC_BUILD_TESTS)
    juce_add_console_app(VoxSyncTests PRODUCT_NAME "VoxSyncTests")
    target_sources(VoxSyncTests PRIVATE Tests/Tests.cpp ${VOXSYNC_SOURCES})
    target_include_directories(VoxSyncTests PRIVATE ${VOXSYNC_THIRDPARTY})
    target_compile_definitions(VoxSyncTests PRIVATE ${VOXSYNC_DEFS}
        JucePlugin_Name="LACH Background" JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(VoxSyncTests PRIVATE
        VoxSyncAssets
        juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags)

    # Offline bench with real vocals: VoxSyncAlignFiles guide.wav dub.wav out.wav
    juce_add_console_app(VoxSyncAlignFiles PRODUCT_NAME "VoxSyncAlignFiles")
    target_sources(VoxSyncAlignFiles PRIVATE Tests/AlignFiles.cpp Source/AlignEngine.cpp)
    target_include_directories(VoxSyncAlignFiles PRIVATE ${VOXSYNC_THIRDPARTY})
    target_compile_definitions(VoxSyncAlignFiles PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(VoxSyncAlignFiles PRIVATE
        juce::juce_audio_formats juce::juce_dsp juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()
