cmake_minimum_required(VERSION 3.22)
project(StainedGlassSuite VERSION 6.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: use a local checkout if present, otherwise fetch the pinned release.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(SG_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND SG_FORMATS AU)
endif()

set(SG_COMMON_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

# product = bundle file name (kept from v1 so the update installs over it), display = name shown in Ableton
function(sg_plugin target product display code category bundle)
    juce_add_plugin(${target}
        COMPANY_NAME "Randy McFarland"
        BUNDLE_ID ${bundle}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        PLUGIN_MANUFACTURER_CODE Rmcf
        PLUGIN_CODE ${code}
        FORMATS ${SG_FORMATS}
        PRODUCT_NAME "${product}"
        PLUGIN_NAME "${display}"
        DESCRIPTION "${display} by Randy McFarland"
        VST3_CATEGORIES Instrument ${category}
        AU_MAIN_TYPE kAudioUnitType_MusicDevice)
    target_include_directories(${target} PRIVATE Source)
    target_compile_definitions(${target} PUBLIC ${SG_COMMON_DEFS})
    target_link_libraries(${target}
        PRIVATE juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
endfunction()

sg_plugin(StainedGlass "Stained Glass" "Synths" Stgl Synth com.randymcfarland.stainedglass)
target_sources(StainedGlass PRIVATE Source/Synth/SynthProcessor.cpp Source/Synth/SynthEditor.cpp)

sg_plugin(MarbleDrums "Marble Drums" "Drums" Mrbl Drum com.randymcfarland.marbledrums)
target_sources(MarbleDrums PRIVATE Source/Drums/DrumsProcessor.cpp Source/Drums/DrumModels.cpp Source/Drums/DrumsEditor.cpp)

# Offline render test: plays every sound, checks for silence, clipping and NaNs, and writes WAV demos.
option(SG_BUILD_TESTS "Build the offline render test" ON)
if(SG_BUILD_TESTS)
    juce_add_console_app(RenderTest PRODUCT_NAME "RenderTest")
    target_sources(RenderTest PRIVATE tests/RenderTest.cpp
        Source/Synth/SynthProcessor.cpp Source/Synth/SynthEditor.cpp
        Source/Drums/DrumsProcessor.cpp Source/Drums/DrumModels.cpp Source/Drums/DrumsEditor.cpp)
    target_include_directories(RenderTest PRIVATE Source)
    target_compile_definitions(RenderTest PRIVATE SG_NO_PLUGIN_ENTRY=1 ${SG_COMMON_DEFS})
    target_link_libraries(RenderTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    # Sound check: loudness, low end and brightness per sound, and how smoothly bass sounds join notes.
    juce_add_console_app(SoundCheck PRODUCT_NAME "SoundCheck")
    target_sources(SoundCheck PRIVATE tests/SoundCheck.cpp Source/Synth/SynthProcessor.cpp Source/Synth/SynthEditor.cpp)
    target_include_directories(SoundCheck PRIVATE Source)
    target_compile_definitions(SoundCheck PRIVATE SG_NO_PLUGIN_ENTRY=1 ${SG_COMMON_DEFS})
    target_link_libraries(SoundCheck PRIVATE juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

# ---- Vocal Chain: an audio effect for vocals (VST3 + AU)
set(VC_FORMATS VST3)
if(APPLE)
    list(APPEND VC_FORMATS AU)
endif()
juce_add_plugin(VocalChain
    COMPANY_NAME "Randy McFarland"
    BUNDLE_ID com.randymcfarland.vocalchain
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Rmcf
    PLUGIN_CODE Vocl
    FORMATS ${VC_FORMATS}
    PRODUCT_NAME "Vocal Chain"
    PLUGIN_NAME "Vocal Chain"
    VERSION 2.1.0
    DESCRIPTION "Vocal Chain by Randy McFarland"
    VST3_CATEGORIES Fx Dynamics EQ
    AU_MAIN_TYPE kAudioUnitType_Effect)
target_include_directories(VocalChain PRIVATE Source)
target_compile_definitions(VocalChain PUBLIC ${SG_COMMON_DEFS})
target_sources(VocalChain PRIVATE Source/Vocal/VocalProcessor.cpp Source/Vocal/VocalEditor.cpp)
target_link_libraries(VocalChain
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(SG_BUILD_TESTS)
    juce_add_console_app(VocalTest PRODUCT_NAME "VocalTest")
    target_sources(VocalTest PRIVATE tests/VocalTest.cpp Source/Vocal/VocalProcessor.cpp Source/Vocal/VocalEditor.cpp)
    target_include_directories(VocalTest PRIVATE Source)
    target_compile_definitions(VocalTest PRIVATE VC_NO_PLUGIN_ENTRY=1 JUCE_MODAL_LOOPS_PERMITTED=1 ${SG_COMMON_DEFS})
    target_link_libraries(VocalTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

# ---- Vocal Tune lives in its own file
include(cmake/VocalTune.cmake)
