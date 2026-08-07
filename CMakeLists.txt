cmake_minimum_required(VERSION 3.22)

project(DropPedal VERSION 1.0.0)

add_subdirectory(JUCE)

juce_add_plugin(DropPedal
    COMPANY_NAME "LuanAudio"
    PLUGIN_MANUFACTURER_CODE Luan
    PLUGIN_CODE DroP
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "Drop Pedal"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    VST3_CATEGORIES "Fx" "Pitch Shift"
    AU_MAIN_TYPE kAudioUnitType_Effect
)

target_sources(DropPedal PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_compile_definitions(DropPedal PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(DropPedal
    PRIVATE
        juce_audio_utils
        juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

juce_add_console_app(PitchTest
    COMPANY_NAME "LuanAudio"
    PRODUCT_NAME "PitchTest"
)
target_sources(PitchTest PRIVATE tests/test_pv.cpp)
target_include_directories(PitchTest PRIVATE Source)
target_link_libraries(PitchTest PRIVATE juce_dsp juce_audio_basics)
target_compile_definitions(PitchTest PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
