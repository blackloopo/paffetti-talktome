cmake_minimum_required(VERSION 3.22)
project(TalkToMe VERSION 0.6.4)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: cartella passata da fuori (-DJUCE_DIR=...) oppure ./JUCE
if(NOT DEFINED JUCE_DIR)
    set(JUCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/JUCE)
endif()
add_subdirectory(${JUCE_DIR} JUCE)

option(TTM_BUILD_PLUGIN "Compila il plugin" ON)
option(TTM_BUILD_TESTS  "Compila il banco di prova (solo Linux)" OFF)
option(TTM_BUILD_CHECK  "Compila il controllo breve (decoder mp3, mappa delle parole)" OFF)
option(TTM_NO_LTO       "Senza ottimizzazione al collegamento (solo per provare in fretta)" OFF)

juce_add_binary_data(TTMBinary SOURCES
    Resources/Fonts/BebasNeue-Regular.ttf
    Resources/Fonts/CourierPrime-Regular.ttf
    Resources/Fonts/CourierPrime-Bold.ttf)
set_target_properties(TTMBinary PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(TTM_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Writer.cpp
    Source/Eleven.cpp
    Source/Takes.cpp
    Source/Sing.cpp
    Source/Melody.cpp
    Source/Styles.cpp
    Source/Engine.cpp)

set(TTM_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    TTM_VERSION="${PROJECT_VERSION}")

set(TTM_LIBS
    TTMBinary
    juce::juce_audio_processors
    juce::juce_audio_formats
    juce::juce_dsp
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
if(NOT TTM_NO_LTO)
    list(APPEND TTM_LIBS juce::juce_recommended_lto_flags)
endif()

if(APPLE)
    set(TTM_FORMATS VST3 AU)
else()
    set(TTM_FORMATS VST3)
endif()

if(TTM_BUILD_PLUGIN)
    juce_add_plugin(TalkToMe
        COMPANY_NAME "Black Loops"
        COMPANY_WEBSITE "https://blackloops.bandcamp.com"
        BUNDLE_ID com.blackloops.talktome
        PLUGIN_MANUFACTURER_CODE Blkl
        PLUGIN_CODE Tk2m
        FORMATS ${TTM_FORMATS}
        PRODUCT_NAME "TALKTOME"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        VST3_CATEGORIES Instrument Sampler)
    target_sources(TalkToMe PRIVATE ${TTM_SOURCES})
    target_compile_definitions(TalkToMe PUBLIC ${TTM_DEFS})
    target_link_libraries(TalkToMe PRIVATE ${TTM_LIBS})
endif()

if(TTM_BUILD_TESTS)
    juce_add_console_app(TTMTest PRODUCT_NAME "TTMTest")
    target_sources(TTMTest PRIVATE ${TTM_SOURCES} Tests/TestMain.cpp)
    target_compile_definitions(TTMTest PRIVATE ${TTM_DEFS} JUCE_ALSA=0 JUCE_JACK=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="TALKTOME" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1
        JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(TTMTest PRIVATE ${TTM_LIBS})
endif()

if(TTM_BUILD_CHECK)
    juce_add_console_app(TTMMacCheck PRODUCT_NAME "TTMMacCheck")
    target_sources(TTMMacCheck PRIVATE Source/Takes.cpp Source/Sing.cpp Source/Melody.cpp Source/Engine.cpp Tests/MacCheck.cpp)
    target_compile_definitions(TTMMacCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
    target_link_libraries(TTMMacCheck PRIVATE juce::juce_audio_formats juce::juce_data_structures juce::juce_audio_processors juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
