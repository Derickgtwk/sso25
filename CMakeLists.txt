cmake_minimum_required(VERSION 3.22)
project(LowreyFestival VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: point JUCE_DIR at a local checkout, or let CMake download JUCE 8.0.4.
set(JUCE_DIR "" CACHE PATH "Path to a JUCE checkout (leave empty to download)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(LOWREY_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND LOWREY_FORMATS AU)
endif()

juce_add_plugin(LowreyFestival
    COMPANY_NAME "Lowrey Project"
    PLUGIN_MANUFACTURER_CODE Lwry
    PLUGIN_CODE Lfst
    FORMATS ${LOWREY_FORMATS}
    PRODUCT_NAME "Lowrey Festival"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

# Fonts for the panel lettering (Liberation, SIL Open Font License: Resources/fonts/OFL.txt)
juce_add_binary_data(LowreyAssets
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES
        Resources/fonts/LiberationSans-Bold.ttf
        Resources/fonts/LiberationSans-Regular.ttf
        Resources/fonts/LiberationMono-Regular.ttf)

target_sources(LowreyFestival PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Skin.cpp)

target_include_directories(LowreyFestival PRIVATE Source)

target_compile_definitions(LowreyFestival PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(LowreyFestival
    PRIVATE
        LowreyAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Offline engine test (no JUCE): renders demo WAVs and checks tuning, locking and foldback.
add_executable(EngineTest tests/EngineTest.cpp)
target_include_directories(EngineTest PRIVATE Source)

# Development helper: GUI screenshot + processBlock smoke test (needs a display, e.g. xvfb-run).
option(LOWREY_BUILD_DEV_TOOLS "Build the GUI snapshot helper" OFF)
if(LOWREY_BUILD_DEV_TOOLS)
    juce_add_console_app(GuiSnapshot PRODUCT_NAME "GuiSnapshot")
    target_sources(GuiSnapshot PRIVATE tests/GuiSnapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Skin.cpp)
    target_include_directories(GuiSnapshot PRIVATE Source)
    target_compile_definitions(GuiSnapshot PRIVATE JucePlugin_Name="Lowrey Festival" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1 JucePlugin_Build_Standalone=0)
    target_link_libraries(GuiSnapshot PRIVATE LowreyAssets juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
