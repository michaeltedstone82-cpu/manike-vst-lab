cmake_minimum_required(VERSION 3.22)

project(ManikeGain VERSION 0.3.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(JUCE)

juce_add_plugin(ManikeGain
    COMPANY_NAME "Manike Music"
    BUNDLE_ID com.manike.gain
    PLUGIN_MANUFACTURER_CODE Mnik
    PLUGIN_CODE Mgai
    FORMATS VST3
    NEEDS_WEB_BROWSER TRUE
    PRODUCT_NAME "Manike Gain"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(ManikeGain PRIVATE
    Source/PluginProcessor.cpp
)

target_compile_definitions(ManikeGain PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(ManikeGain PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC
    juce::juce_recommended_config_flags
)

juce_add_binary_data(ManikeWebAssets
    SOURCES
        WebUI/index.html
        WebUI/controls.js
        JUCE/modules/juce_gui_extra/native/javascript/index.js
        JUCE/modules/juce_gui_extra/native/javascript/check_native_interop.js
)

target_link_libraries(ManikeGain PRIVATE
    ManikeWebAssets
    juce::juce_gui_extra
)
