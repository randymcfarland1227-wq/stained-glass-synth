# Vocal Align has its own build so it can be built and released without touching the other plugins.
#   cmake -S Source/Align -B build-align -DCMAKE_BUILD_TYPE=Release
cmake_minimum_required(VERSION 3.22)
project(VocalAlign VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# JUCE: a local checkout (JUCE_DIR or <repo>/JUCE) if there is one, otherwise the pinned release.
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
elseif(EXISTS "${REPO_ROOT}/JUCE/CMakeLists.txt")
    add_subdirectory("${REPO_ROOT}/JUCE" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(VA_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

set(VA_SOURCES
    ${REPO_ROOT}/Source/Align/AlignProcessor.cpp
    ${REPO_ROOT}/Source/Align/AlignEditor.cpp)

set(VA_FORMATS VST3)
if(APPLE)
    list(APPEND VA_FORMATS AU)
endif()

juce_add_plugin(VocalAlign
    COMPANY_NAME "Randy McFarland"
    BUNDLE_ID com.randymcfarland.vocalalign
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Rmcf
    PLUGIN_CODE Valn
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Tools
    FORMATS ${VA_FORMATS}
    PRODUCT_NAME "Vocal Align"
    PLUGIN_NAME "Vocal Align"
    DESCRIPTION "Vocal Align by Randy McFarland"
    VERSION 1.0.0)

target_include_directories(VocalAlign PRIVATE ${REPO_ROOT}/Source)
target_compile_definitions(VocalAlign PUBLIC ${VA_DEFS})
target_sources(VocalAlign PRIVATE ${VA_SOURCES})
target_link_libraries(VocalAlign
    PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Test: sings synthetic leads and sloppy doubles, aligns them and measures the timing, then runs the
# plugin end to end on a fake Ableton timeline.
juce_add_console_app(AlignTest PRODUCT_NAME "AlignTest")
target_sources(AlignTest PRIVATE ${REPO_ROOT}/tests/AlignTest.cpp ${VA_SOURCES})
target_include_directories(AlignTest PRIVATE ${REPO_ROOT}/Source)
target_compile_definitions(AlignTest PRIVATE VA_NO_PLUGIN_ENTRY=1 JUCE_MODAL_LOOPS_PERMITTED=1 ${VA_DEFS})
target_link_libraries(AlignTest PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
