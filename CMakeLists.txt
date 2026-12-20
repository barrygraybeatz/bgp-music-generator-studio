cmake_minimum_required(VERSION 3.22)
project(HitmakrToneVault VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(BGP_JUCE_DIR "" CACHE PATH "Local JUCE checkout")
include(FetchContent)
if(BGP_JUCE_DIR)
  add_subdirectory("${BGP_JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce")
else()
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.9 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

enable_testing()
set(pedal_formats Standalone VST3)
if(APPLE)
  list(APPEND pedal_formats AU)
endif()
set(hitmaker_app_icon "${CMAKE_CURRENT_SOURCE_DIR}/assets/hitmaker-generate-bell.png")
juce_add_binary_data(HitmakerArtwork HEADER_NAME HitmakerArtwork.h NAMESPACE HitmakerArtwork
  SOURCES assets/hitmaker-generate-bell.png
          assets/fx-liquid-chrome.jpg
          assets/fx-enclosure-shell.png
          assets/fx-metal-knob.png
          assets/hitmaker-workstation-bell.png
          assets/hitmaker-workstation-rail.jpg
          assets/hitmaker-workstation-grain.jpg
          assets/title-fonts/tone-vault.ttf)

  juce_add_plugin(HitmakerPedalboard COMPANY_NAME "B-G-P" PLUGIN_MANUFACTURER_CODE BgpS PLUGIN_CODE HmFx
    PRODUCT_NAME "HITMAKER Pedalboard" PLUGIN_NAME "HITMAKR Tone Vault" IS_SYNTH FALSE VST3_CATEGORIES Fx
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "HITMAKER Tone Vault uses your audio input to process live sound."
    ICON_BIG "${hitmaker_app_icon}" FORMATS ${pedal_formats})
  target_sources(HitmakerPedalboard PRIVATE src/PedalPlugin.cpp)
  target_compile_definitions(HitmakerPedalboard PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(HitmakerPedalboard PRIVATE HitmakerArtwork juce::juce_audio_utils)
  add_executable(bgp_verify_pedals src/VerifyPedals.cpp)
  target_include_directories(bgp_verify_pedals PRIVATE "$<TARGET_PROPERTY:juce::juce_audio_utils,INTERFACE_INCLUDE_DIRECTORIES>")
  target_compile_definitions(bgp_verify_pedals PRIVATE "$<TARGET_PROPERTY:HitmakerPedalboard,COMPILE_DEFINITIONS>")
  target_link_libraries(bgp_verify_pedals PRIVATE HitmakerPedalboard)
  add_test(NAME pedals COMMAND bgp_verify_pedals)
