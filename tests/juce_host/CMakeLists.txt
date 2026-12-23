# A VST3 host built on JUCE, the framework Gig Performer and many other hosts are made with: it scans
# the plugin, plays it and opens its window as a JUCE host does, then checks the plugin window sits
# inside the host window (Gig Performer report: two separate windows, one blank, then a crash).
# Its own project, so the plugin build never downloads JUCE:
#   cmake -S tests/juce_host -B build-juce-host -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-juce-host --config Release
#   JuceHost <path to SSO-25.vst3 bundle> [results folder]
cmake_minimum_required (VERSION 3.22)
project (SSO25JuceHost VERSION 1.0.0 LANGUAGES C CXX)

if (APPLE)
    enable_language (OBJC OBJCXX)
endif()

include (FetchContent)
FetchContent_Declare (juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 70ab2dbca5af5768dea1c1c2de71cff9f74e7c85   # develop, Dec 11 2026 (JUCE 9.0.7)
    GIT_SHALLOW FALSE)
FetchContent_MakeAvailable (juce)

juce_add_console_app (JuceHost PRODUCT_NAME "JuceHost")
target_sources (JuceHost PRIVATE JuceHost.cpp)
target_compile_definitions (JuceHost PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries (JuceHost PRIVATE
    juce::juce_audio_processors
    juce::juce_gui_basics
    juce::juce_recommended_config_flags)
if (APPLE)
    target_link_libraries (JuceHost PRIVATE "-framework CoreGraphics")
endif()
if (UNIX AND NOT APPLE)
    target_link_libraries (JuceHost PRIVATE X11)
endif()
