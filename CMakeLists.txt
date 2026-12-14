# ReviBeep Talk (keiso) - beeper speech singing voice instrument.
# Plugin code RVBT, manufacturer Keis, bundle com.keiso.revibeeptalk.
cmake_minimum_required(VERSION 3.22)
# Deployment target MUST be set before project() (standing rule).
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
project(ReviBeepTalk VERSION 1.1.0)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(ReviBeepTalk
    COMPANY_NAME "keiso"
    COMPANY_COPYRIGHT "Copyright (c) 2026 keiso"
    BUNDLE_ID "com.keiso.revibeeptalk"
    PLUGIN_MANUFACTURER_CODE Keis
    PLUGIN_CODE RVBT
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "ReviBeep Talk"
    DESCRIPTION "Beeper speech singing voice instrument"
    IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)
juce_generate_juce_header(ReviBeepTalk)
target_sources(ReviBeepTalk PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ParameterSnapshot.h Source/PluginDSP.h)
target_compile_definitions(ReviBeepTalk PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(ReviBeepTalk PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless DSP test harness (Linux local check). Build with
# -DREVIBEEPTALK_BUILD_TESTS=ON and run the produced console app.
option(REVIBEEPTALK_BUILD_TESTS "Build the DSP test harness" OFF)
if(REVIBEEPTALK_BUILD_TESTS)
    juce_add_console_app(ReviBeepTalkTest PRODUCT_NAME "ReviBeepTalkTest" VERSION 1.1.0)
    juce_generate_juce_header(ReviBeepTalkTest)
    target_sources(ReviBeepTalkTest PRIVATE Test/TestMain.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ParameterSnapshot.h Source/PluginDSP.h)
    target_compile_definitions(ReviBeepTalkTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="ReviBeep Talk" JucePlugin_Desc="Beeper speech singing voice instrument" JucePlugin_Manufacturer="keiso" JucePlugin_ManufacturerCode=0x4b656973 JucePlugin_PluginCode=0x52564254 JucePlugin_VersionString="1.1.0")
    target_link_libraries(ReviBeepTalkTest PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

# UI capture tool (Linux local check): renders the editor without a
# window frame to ui-capture.png in the project folder. Build with
# -DREVIBEEPTALK_BUILD_CAPTURE=ON, run the console app from the
# project folder, then LOOK at the PNG for overflow / overlap /
# clipped labels (standing rule, 2026-12-07).
option(REVIBEEPTALK_BUILD_CAPTURE "Build the UI capture tool" OFF)
if(REVIBEEPTALK_BUILD_CAPTURE)
    juce_add_console_app(ReviBeepTalkCapture PRODUCT_NAME "ReviBeepTalkCapture" VERSION 1.1.0)
    juce_generate_juce_header(ReviBeepTalkCapture)
    target_sources(ReviBeepTalkCapture PRIVATE Tools/CaptureMain.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ParameterSnapshot.h Source/PluginDSP.h)
    target_compile_definitions(ReviBeepTalkCapture PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="ReviBeep Talk" JucePlugin_Desc="Beeper speech singing voice instrument" JucePlugin_Manufacturer="keiso" JucePlugin_ManufacturerCode=0x4b656973 JucePlugin_PluginCode=0x52564254 JucePlugin_VersionString="1.1.0")
    target_link_libraries(ReviBeepTalkCapture PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
