juce_add_plugin(FMSynthPlugin
    PRODUCT_NAME "FM Synth"
    COMPANY_NAME "Yaam"
    BUNDLE_ID "com.yaam.fmsynth"
    PLUGIN_MANUFACTURER_CODE Yaam
    PLUGIN_CODE Fms1
    FORMATS VST3 AU Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)

target_sources(FMSynthPlugin PRIVATE
    Parameters.cpp
    PluginEditor.cpp
    PluginProcessor.cpp
    ui/OscPage.cpp
    ui/FilterPage.cpp
    ui/ExplorePage.cpp
    ui/Scope.cpp
    ui/AlgorithmView.cpp
    ui/Pages.cpp
    ui/Theme.cpp
    ui/Widgets.cpp)

target_compile_definitions(FMSynthPlugin PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(FMSynthPlugin
    PRIVATE
        fmsynth_engine
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

if(FMSYNTH_LTO)
    target_link_libraries(FMSynthPlugin PUBLIC juce::juce_recommended_lto_flags)
endif()
