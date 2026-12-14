cmake_minimum_required(VERSION 3.22)
project(REYMasterSuiteVST VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.6 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(juce)

juce_add_binary_data(REYUI SOURCES ui/index.html)

juce_add_plugin(REYMasterSuite
  COMPANY_NAME "REY Entertainment"
  PLUGIN_MANUFACTURER_CODE ReyE
  PLUGIN_CODE RMS1
  FORMATS VST3
  PRODUCT_NAME "REY Master Suite"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_WEBVIEW2 TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(REYMasterSuite PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp)

target_compile_definitions(REYMasterSuite PUBLIC
  JUCE_WEB_BROWSER=1
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1)

target_link_libraries(REYMasterSuite
  PRIVATE REYUI juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
