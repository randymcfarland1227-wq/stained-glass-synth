# Harmonies has its own build so it can be built and released without touching the other plugins.
#   cmake -S Source/Harmonies -B build-harmonies -DCMAKE_BUILD_TYPE=Release
cmake_minimum_required(VERSION 3.22)
project(Harmonies VERSION 1.0.0)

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

set(HM_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

set(HM_SOURCES
    ${REPO_ROOT}/Source/Harmonies/HarmoniesProcessor.cpp
    ${REPO_ROOT}/Source/Harmonies/HarmoniesEditor.cpp)

set(HM_FORMATS VST3)
if(APPLE)
    list(APPEND HM_FORMATS AU)
endif()

juce_add_plugin(Harmonies
    COMPANY_NAME "Randy McFarland"
    BUNDLE_ID com.randymcfarland.harmonies
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Rmcf
    PLUGIN_CODE Hrmn
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Pitch Shift
    FORMATS ${HM_FORMATS}
    PRODUCT_NAME "Harmonies"
    PLUGIN_NAME "Harmonies"
    DESCRIPTION "Harmonies by Randy McFarland"
    VERSION 1.0.0)

target_include_directories(Harmonies PRIVATE ${REPO_ROOT}/Source)
target_compile_definitions(Harmonies PUBLIC ${HM_DEFS})
target_sources(Harmonies PRIVATE ${HM_SOURCES})
target_link_libraries(Harmonies
    PRIVATE juce::juce_audio_processors juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Sound test: renders vocals through every preset and checks notes, levels, timing and safety.
juce_add_console_app(HarmoniesTest PRODUCT_NAME "HarmoniesTest")
target_sources(HarmoniesTest PRIVATE ${REPO_ROOT}/tests/HarmoniesTest.cpp ${HM_SOURCES})
target_include_directories(HarmoniesTest PRIVATE ${REPO_ROOT}/Source)
target_compile_definitions(HarmoniesTest PRIVATE HM_NO_PLUGIN_ENTRY=1 JUCE_MODAL_LOOPS_PERMITTED=1 ${HM_DEFS})
target_link_libraries(HarmoniesTest PRIVATE juce::juce_audio_processors juce::juce_gui_extra juce::juce_audio_formats
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
