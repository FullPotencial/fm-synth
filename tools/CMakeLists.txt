add_executable(fmsynth_render render.cpp)
target_link_libraries(fmsynth_render PRIVATE fmsynth_engine)

# Renders and checks the factory presets through the plugin's parameter
# code. Needs JUCE, so only when the plugin is built.
if(FMSYNTH_BUILD_PLUGIN)
    juce_add_console_app(fmsynth_presets PRODUCT_NAME "fmsynth_presets")
    target_sources(fmsynth_presets PRIVATE
        preset_render.cpp
        ${PROJECT_SOURCE_DIR}/plugin/Parameters.cpp
        ${PROJECT_SOURCE_DIR}/plugin/Presets.cpp)
    target_include_directories(fmsynth_presets PRIVATE ${PROJECT_SOURCE_DIR}/plugin)
    target_compile_definitions(fmsynth_presets PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(fmsynth_presets
        PRIVATE
            fmsynth_engine
            juce::juce_audio_processors
            juce::juce_audio_formats
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    if(FMSYNTH_BUILD_TESTS)
        add_test(NAME factory_presets COMMAND fmsynth_presets --check)
    endif()
endif()
