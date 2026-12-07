cmake_minimum_required(VERSION 3.22)
project(HitmakerGCloud VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)
add_subdirectory("${JUCE_DIR}" juce)
set(assets "${root}/assets")
juce_add_binary_data(HitmakerArtwork HEADER_NAME HitmakerArtwork.h NAMESPACE HitmakerArtwork
    SOURCES "${assets}/hitmaker-masthead.png" "${assets}/hitmaker-glove.png"
            "${assets}/hitmaker-glove-impact.png" "${assets}/fx-liquid-chrome.jpg"
            "${assets}/fx-enclosure-shell.png" "${assets}/fx-metal-knob.png"
            "${assets}/hitmaker-generate-bell.png")
set_target_properties(HitmakerArtwork PROPERTIES POSITION_INDEPENDENT_CODE ON)
juce_add_gui_app(juce_jni PRODUCT_NAME juce_jni)
target_sources(juce_jni PRIVATE Handheld.cpp
    "${root}/src/Studio.cpp" "${root}/src/PedalPlugin.cpp"
    "${root}/src/Engine.cpp" "${root}/src/SampleAnalysis.cpp" "${root}/src/Library.cpp")
target_include_directories(juce_jni PRIVATE "${root}/src")
target_compile_definitions(juce_jni PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(juce_jni PRIVATE HitmakerArtwork juce::juce_audio_utils android log)
