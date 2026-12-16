# ---- Vocal Tune: pitch correction for vocals (VST3 + AU). Kept in its own file so it builds on its own.
set(VT_FORMATS VST3)
if(APPLE)
    list(APPEND VT_FORMATS AU)
endif()
juce_add_plugin(VocalTune
    COMPANY_NAME "Randy McFarland"
    BUNDLE_ID com.randymcfarland.vocaltune
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Rmcf
    PLUGIN_CODE Vtun
    FORMATS ${VT_FORMATS}
    PRODUCT_NAME "Vocal Tune"
    PLUGIN_NAME "Vocal Tune"
    DESCRIPTION "Vocal Tune by Randy McFarland"
    VST3_CATEGORIES Fx "Pitch Shift"
    AU_MAIN_TYPE kAudioUnitType_Effect)
target_include_directories(VocalTune PRIVATE Source)
target_compile_definitions(VocalTune PUBLIC ${SG_COMMON_DEFS})
target_sources(VocalTune PRIVATE Source/Tune/TuneProcessor.cpp Source/Tune/TuneEditor.cpp)
target_link_libraries(VocalTune
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(SG_BUILD_TESTS)
    juce_add_console_app(TuneTest PRODUCT_NAME "TuneTest")
    target_sources(TuneTest PRIVATE tests/TuneTest.cpp Source/Tune/TuneProcessor.cpp Source/Tune/TuneEditor.cpp)
    target_include_directories(TuneTest PRIVATE Source)
    target_compile_definitions(TuneTest PRIVATE VT_NO_PLUGIN_ENTRY=1 JUCE_MODAL_LOOPS_PERMITTED=1 ${SG_COMMON_DEFS})
    target_link_libraries(TuneTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
