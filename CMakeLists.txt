cmake_minimum_required(VERSION 3.22)
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # no VC++ runtime to install
project(Kaats VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
option(KAATS_COPY_AFTER_BUILD "Install into the user plug-in folders after building" OFF)
option(KAATS_BUILD_TESTS "Build the offline test runner" ON)

add_subdirectory(JUCE)

if(APPLE)
    set(KAATS_FORMATS AU VST3)
else()
    set(KAATS_FORMATS VST3)
endif()
set(KAATS_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
               JUCE_MODAL_LOOPS_PERMITTED=0 _USE_MATH_DEFINES=1 NOMINMAX=1)

juce_add_plugin(Kaats
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Kaats"
    BUNDLE_ID "com.kaats.kaats"
    PLUGIN_MANUFACTURER_CODE Frkp
    PLUGIN_CODE Kats
    FORMATS ${KAATS_FORMATS}
    PRODUCT_NAME "Kaats"
    DESCRIPTION "A ping pong delay that is a ball in a box"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Delay
    COPY_PLUGIN_AFTER_BUILD ${KAATS_COPY_AFTER_BUILD})
target_sources(Kaats PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(Kaats PUBLIC ${KAATS_DEFS})
target_link_libraries(Kaats
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

if(KAATS_BUILD_TESTS)
    juce_add_console_app(KaatsTest PRODUCT_NAME "KaatsTest")
    target_sources(KaatsTest PRIVATE tests/Test.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(KaatsTest PRIVATE ${KAATS_DEFS}
        JucePlugin_Name="Kaats" JucePlugin_Build_Standalone=1
        JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=0 JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0
        JucePlugin_ManufacturerCode=0x46726b70 JucePlugin_PluginCode=0x4b617473 JucePlugin_VersionString="${PROJECT_VERSION}"
        JucePlugin_Manufacturer="Kaats" JucePlugin_Desc="Kaats" JucePlugin_VersionCode=0x10000)
    target_link_libraries(KaatsTest PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
