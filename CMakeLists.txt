cmake_minimum_required(VERSION 3.22)
project(ShivakVox VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.14
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(ShivakVox
  COMPANY_NAME "Shivak"
  PLUGIN_MANUFACTURER_CODE Shvk
  PLUGIN_CODE Svox
  FORMATS VST3
  PRODUCT_NAME "SHIVAKVOX"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  VST3_CATEGORIES Fx Tools)

target_sources(ShivakVox PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)

target_compile_definitions(ShivakVox PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_USE_MP3AUDIOFORMAT=1)

target_link_libraries(ShivakVox
  PRIVATE juce::juce_audio_utils juce::juce_audio_formats
  PUBLIC juce::juce_recommended_config_flags)
