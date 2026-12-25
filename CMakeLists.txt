cmake_minimum_required(VERSION 3.22)

# macOS : binaire universel (Apple Silicon + Intel), macOS 10.13 minimum (avant project())
if(APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "" FORCE)
endif()

project(LoudMix VERSION 1.3.0)

# JUCE 8.0.15 : dossier JUCE/ à côté de ce fichier, ou -DJUCE_DIR=..., sinon archive zip téléchargée (sans git)
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
  add_subdirectory("${JUCE_DIR}" JUCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
  add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/JUCE" JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE
    URL https://github.com/juce-framework/JUCE/archive/refs/tags/8.0.15.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_binary_data(LoudmixAssets SOURCES
  logo/NineHandsLogoWhite.svg
  fonts/Poppins-Regular.ttf fonts/Poppins-Medium.ttf fonts/Poppins-Bold.ttf fonts/IBMPlexMono-SemiBold.ttf)

juce_add_plugin(Loudmix
  COMPANY_NAME "Nine Hands DSP"
  PLUGIN_MANUFACTURER_CODE Wiga
  PLUGIN_CODE WgLd
  FORMATS VST3
  VST3_CATEGORIES Fx Analyzer Tools
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  PRODUCT_NAME "LoudMix"
  BUNDLE_ID "com.ninehandsdsp.loudmix"
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Loudmix PRIVATE PluginProcessor.cpp PluginEditor.cpp)

# verrou de taille de la fenetre du DAW (jamais sous 60 %, jamais au-dela de 150 %)
if(APPLE)
  target_sources(Loudmix PRIVATE WindowMinSize.mm)
  target_link_libraries(Loudmix PRIVATE "-framework Cocoa")
else()
  target_sources(Loudmix PRIVATE WindowMinSize.cpp)
endif()
if(WIN32)
  target_link_libraries(Loudmix PRIVATE comctl32 user32)
endif()

target_compile_definitions(Loudmix PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Loudmix
  PRIVATE
    LoudmixAssets
    juce::juce_audio_utils
    juce::juce_dsp
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
