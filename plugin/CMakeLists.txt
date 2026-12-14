set(MVFX_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND MVFX_FORMATS AU)
endif()
if(MVFX_AAX)
    list(APPEND MVFX_FORMATS AAX)
endif()

juce_add_plugin(MoceanVocalFX1
    PRODUCT_NAME                "Mocean Vocal FX 1"
    COMPANY_NAME                "Mikey Ocean"
    COMPANY_WEBSITE             ""
    BUNDLE_ID                   "com.mikeyocean.moceanvocalfx1"
    PLUGIN_MANUFACTURER_CODE    Mkoc
    PLUGIN_CODE                 Mvf1
    FORMATS                     ${MVFX_FORMATS}
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE     # MIDI-note stutter trigger (VST3/Standalone)
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    AU_MAIN_TYPE                kAudioUnitType_Effect   # stay a normal 'aufx' insert in Logic
    VST3_CATEGORIES             Fx Reverb Delay
    AAX_CATEGORY                AAX_ePlugInCategory_Reverb
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT  "Mocean Vocal FX 1 standalone uses audio input to process your vocal.")

if(MVFX_CLAP)
    clap_juce_extensions_plugin(TARGET MoceanVocalFX1
        CLAP_ID "com.mikeyocean.moceanvocalfx1"
        CLAP_FEATURES audio-effect reverb delay glitch)
endif()

juce_add_binary_data(MoceanVocalFX1Assets
    NAMESPACE MvfxAssets
    SOURCES resources/ocean_logo.png
            resources/fonts/Inter-Regular.ttf
            resources/fonts/Inter-SemiBold.ttf)

target_sources(MoceanVocalFX1 PRIVATE
    source/PluginProcessor.cpp
    source/PluginEditor.cpp
    source/CapturePanel.cpp
    source/Presets.cpp
    source/ScopeView.cpp
    source/Parameters.cpp)

target_include_directories(MoceanVocalFX1 PRIVATE source)

target_compile_definitions(MoceanVocalFX1 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(MoceanVocalFX1
    PRIVATE
        ocean::dsp
        MoceanVocalFX1Assets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
