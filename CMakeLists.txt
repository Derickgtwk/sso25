cmake_minimum_required (VERSION 3.31)

# SSO-25 (Lowrey Festival organ), built on YUP (https://github.com/kunitoki/yup).
#
#   cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release [-DYUP_DIR=/path/to/yup]
#   cmake --build build --target sso25_vst3_plugin sso25_clap_plugin sso25_standalone_plugin
#
# YUP_DIR: a local YUP checkout. Left empty, CMake clones the commit this port was made with.

set (target_name sso25)
set (target_version "0.8.4")
project (${target_name} VERSION ${target_version})
if (APPLE)
    enable_language (OBJC OBJCXX)   # YUP's Apple sources are Objective-C++
endif()

# Windows: the C++ runtime goes inside the plugin (no Visual C++ Redistributable needed on the user's machine)
set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set (SMTG_USE_STATIC_CRT ON CACHE BOOL "" FORCE)   # the VST3 SDK sets its own runtime flag

set (YUP_DIR "" CACHE PATH "Path to a YUP checkout (leave empty to download)")
set (YUP_GIT_COMMIT 825dbebe31adee7edb45b6364842a30e1fef6ba6)

# Only what the plugin needs: no YUP examples, tests or plugin validators.
set (YUP_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set (YUP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set (YUP_BUILD_PLUGINS OFF CACHE BOOL "" FORCE)
set (YUP_ENABLE_VST3_VALIDATOR OFF CACHE BOOL "" FORCE)
set (YUP_ENABLE_CLAP_VALIDATOR OFF CACHE BOOL "" FORCE)
set (YUP_ENABLE_AUVAL_VALIDATOR OFF CACHE BOOL "" FORCE)
set (YUP_ENABLE_PLUGINVAL OFF CACHE BOOL "" FORCE)

# YUP registers every module and downloads the third-party sources of each one, even of the
# modules this plugin never links (audio file codecs, sqlite). An empty marker stands in for those,
# so that a build machine without access to their download hosts still configures.
foreach (unused flac_library libogg libvorbis opus_library sqlite3_library)
    file (WRITE "${CMAKE_BINARY_DIR}/externals/${unused}/NOT_USED_BY_SSO25" "")
endforeach()

if (YUP_DIR)
    add_subdirectory (${YUP_DIR} yup)
else()
    include (FetchContent)
    FetchContent_Declare (yup
        GIT_REPOSITORY https://github.com/kunitoki/yup.git
        GIT_TAG ${YUP_GIT_COMMIT})
    FetchContent_MakeAvailable (yup)
endif()

# Windows: rive compiles its Direct3D shaders again for every window, which made opening the
# plugin window slow. cmake/rive_d3d_shader_cache.inl keeps them in memory and on disk; this also
# stops rive from closing the host when the shader compiler only prints a warning.
if (WIN32)
    if (YUP_DIR)
        set (sso25_yup_src "${YUP_DIR}")
    else()
        set (sso25_yup_src "${yup_SOURCE_DIR}")
    endif()
    set (sso25_pm "${sso25_yup_src}/thirdparty/rive/source/renderer/d3d/pipeline_manager.cpp")
    file (READ "${sso25_pm}" sso25_pm_src)
    if (NOT sso25_pm_src MATCHES "SSO25_SHADER_CACHE")
        string (REPLACE "#include <sstream>" "#include <sstream>\n#include <chrono>\n#include <cstdlib>\n#include <cstring>\n#include <filesystem>\n#include <fstream>\n#include <functional>\n#include <mutex>\n#include <unordered_map> // SSO25_SHADER_CACHE" sso25_pm_src "${sso25_pm_src}")
        string (REPLACE "ComPtr<ID3DBlob> compile_shader_to_blob(" "ComPtr<ID3DBlob> compile_shader_to_blob_uncached(" sso25_pm_src "${sso25_pm_src}")
        string (REPLACE "reinterpret_cast<char*>(errors->GetBufferPointer()));\n    abort();" "reinterpret_cast<char*>(errors->GetBufferPointer()));" sso25_pm_src "${sso25_pm_src}")
        string (REPLACE "}; // namespace rive::gpu::d3d_utils" "#include \"${CMAKE_CURRENT_LIST_DIR}/cmake/rive_d3d_shader_cache.inl\"\n}; // namespace rive::gpu::d3d_utils" sso25_pm_src "${sso25_pm_src}")
        file (WRITE "${sso25_pm}" "${sso25_pm_src}")
    endif()
endif()

# Windows: inside a DAW the plugin window is a child of the DAW's window. SDL learns its screen
# position only when the child window itself moves, never when the DAW window is dragged, so after
# that YUP put the window where it no longer was and its menus hit-tested the wrong spot (the preset
# menu missed the item clicked, or closed). The position now comes from Windows each time.
if (WIN32)
    set (sso25_win "${sso25_yup_src}/modules/yup_gui/native/yup_Windowing_sdl.cpp")
    file (READ "${sso25_win}" sso25_win_src)
    if (NOT sso25_win_src MATCHES "SSO25_CHILD_SCREEN_POS")
        set (sso25_old "        SDL_GetWindowPosition (window, &x, &y);\n\n    scale = windowUnitsPerPoint;")
        string (FIND "${sso25_win_src}" "${sso25_old}" sso25_at)
        if (sso25_at EQUAL -1)
            message (FATAL_ERROR "SSO-25: YUP's SDLComponentNative::getPosition changed, the screen position patch could not be applied")
        endif()
        string (REPLACE "${sso25_old}"
            "        SDL_GetWindowPosition (window, &x, &y);\n\n    if (window != nullptr && parentWindow != nullptr) // SSO25_CHILD_SCREEN_POS\n    {\n        const auto contentPosition = getWindowContentPosition (window);\n        x = roundToInt (contentPosition.getX());\n        y = roundToInt (contentPosition.getY());\n    }\n\n    scale = windowUnitsPerPoint;"
            sso25_win_src "${sso25_win_src}")
        file (WRITE "${sso25_win}" "${sso25_win_src}")
    endif()
endif()

# VST3: the class IDs of SSO-25 1.0.0 (JUCE: manufacturer Lwry, plugin Lfst), so that a DAW opens
# projects saved with it using this build. YUP derives them from the plugin ID otherwise.
if (YUP_DIR)
    set (sso25_yup_src "${YUP_DIR}")
else()
    set (sso25_yup_src "${yup_SOURCE_DIR}")
endif()
include (cmake/sso25_file_chooser.cmake) # the save window opens where SSO-25 asks, in front
include (cmake/sso25_host_fixes.cmake)  # CLAP window size, hosts that give outputs without buffers
if (WIN32)
    include (cmake/sso25_windows_graphics.cmake)  # Direct3D device fallback + log (Ableton, Windows 10)
endif()

set (sso25_vst3w "${sso25_yup_src}/modules/yup_audio_plugin_client/vst3/yup_audio_plugin_client_VST3.cpp")
file (READ "${sso25_vst3w}" sso25_vst3w_src)
if (NOT sso25_vst3w_src MATCHES "SSO25_JUCE_CLASS_IDS")
    string (FIND "${sso25_vst3w_src}" "static const auto YupPlugin_Processor_UID = toFUID (YupPlugin_Id);" sso25_at)
    if (sso25_at EQUAL -1)
        message (FATAL_ERROR "SSO-25: the YUP VST3 wrapper changed, the class IDs could not be set")
    endif()
    string (REPLACE "static const auto YupPlugin_Processor_UID = toFUID (YupPlugin_Id);"
        "static const FUID YupPlugin_Processor_UID (0xABCDEF01, 0x9182FAEB, 0x4C777279, 0x4C667374); // SSO25_JUCE_CLASS_IDS"
        sso25_vst3w_src "${sso25_vst3w_src}")
    string (REPLACE "static const auto YupPlugin_Controller_UID = toFUID (YupPlugin_Id \".controller\");"
        "static const FUID YupPlugin_Controller_UID (0xABCDEF01, 0x1234ABCD, 0x4C777279, 0x4C667374);"
        sso25_vst3w_src "${sso25_vst3w_src}")
    file (WRITE "${sso25_vst3w}" "${sso25_vst3w_src}")
endif()

# VST3: MIDI controllers (CC 11 expression, CC 64 glide, MIDI learn, all notes off). VST3 hosts send
# them only to the parameters a plugin names in IMidiMapping, and YUP names none, so they never
# arrived. cmake/sso25_vst3_midi_cc.inl gives each controller a hidden parameter, as JUCE did in
# 1.0.0, and turns its changes back into MIDI messages.
if (NOT sso25_vst3w_src MATCHES "SSO25_MIDI_CC")
    set (sso25_cc_anchors
        "class AudioPluginControllerVST3\n    : public Vst::EditController"
        "                                                    Vst::ParamID& id) override\n    {\n"
        "            Vst::kRootUnitId,\n            nullptr);\n    }\n\n    // Exposes the processor presets"
        "        // --- Process Parameters ---\n"
        "                    const auto parameter = processor->getParameterByHostID (static_cast<uint32> (tag));\n"
        "        midiBuffer.clear();\n        noteExpressions.clear();\n")
    foreach (sso25_anchor IN LISTS sso25_cc_anchors)
        string (FIND "${sso25_vst3w_src}" "${sso25_anchor}" sso25_at)
        if (sso25_at EQUAL -1)
            message (FATAL_ERROR "SSO-25: the YUP VST3 wrapper changed, the MIDI controller patch could not be applied (${sso25_anchor})")
        endif()
    endforeach()
    string (REPLACE "class AudioPluginControllerVST3\n    : public Vst::EditController"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/cmake/sso25_vst3_midi_cc.inl\" // SSO25_MIDI_CC\n\nclass AudioPluginControllerVST3\n    : public Vst::EditController"
        sso25_vst3w_src "${sso25_vst3w_src}")
    string (REPLACE "                                                    Vst::ParamID& id) override\n    {\n"
        "                                                    Vst::ParamID& id) override\n    {\n        if (sso25_midi_cc::paramFor (busIndex, channel, midiControllerNumber, id))\n            return kResultTrue;\n"
        sso25_vst3w_src "${sso25_vst3w_src}")
    # after the Bypass parameter (the last of setupParameters(); SSO-25 does not own its bypass)
    string (REPLACE "            Vst::kRootUnitId,\n            nullptr);\n    }\n\n    // Exposes the processor presets"
        "            Vst::kRootUnitId,\n            nullptr);\n\n        sso25_midi_cc::addParameters (parameters);\n    }\n\n    // Exposes the processor presets"
        sso25_vst3w_src "${sso25_vst3w_src}")
    # the controllers become MIDI before the note events are read, so the buffer is cleared first
    string (REPLACE "        midiBuffer.clear();\n        noteExpressions.clear();\n"
        "        noteExpressions.clear();\n"
        sso25_vst3w_src "${sso25_vst3w_src}")
    string (REPLACE "        // --- Process Parameters ---\n"
        "        midiBuffer.clear();\n\n        // --- Process Parameters ---\n"
        sso25_vst3w_src "${sso25_vst3w_src}")
    string (REPLACE "                    const auto parameter = processor->getParameterByHostID (static_cast<uint32> (tag));\n"
        "                    if (sso25_midi_cc::isCcParam (tag))\n                    {\n                        sso25_midi_cc::addToMidi (*queue, tag, lastSampleOffset, midiBuffer);\n                        continue;\n                    }\n\n                    const auto parameter = processor->getParameterByHostID (static_cast<uint32> (tag));\n"
        sso25_vst3w_src "${sso25_vst3w_src}")
    file (WRITE "${sso25_vst3w}" "${sso25_vst3w_src}")
endif()

# The panel lettering (Liberation, SIL Open Font License: Resources/fonts/OFL.txt)
yup_add_embedded_binary_resources (sso25_assets
    OUT_DIR assets
    HEADER BinaryData.h
    NAMESPACE BinaryData
    RESOURCE_NAMES LiberationSansBold LiberationSansRegular LiberationMonoRegular
    RESOURCES
        ${CMAKE_CURRENT_LIST_DIR}/Resources/fonts/LiberationSans-Bold.ttf
        ${CMAKE_CURRENT_LIST_DIR}/Resources/fonts/LiberationSans-Regular.ttf
        ${CMAKE_CURRENT_LIST_DIR}/Resources/fonts/LiberationMono-Regular.ttf)

yup_audio_plugin (
    TARGET_NAME ${target_name}
    TARGET_VERSION ${target_version}
    TARGET_APP_ID "com.derickgtwk.sso25"
    TARGET_APP_NAMESPACE "derickgtwk"
    TARGET_CXX_STANDARD 20
    TARGET_IDE_GROUP "SSO-25"
    # the CLAP id and the name of SSO-25 1.0.0 (JUCE), so that projects saved with it open; DAWs find
    # a plugin by its IDs, the vendor is only shown (1.0.0 said "Lowrey Project")
    PLUGIN_ID "com.derickgtwk.sso25"
    PLUGIN_NAME "SSO-25"
    PLUGIN_VENDOR "derickgtwk"
    PLUGIN_EMAIL ""
    PLUGIN_VERSION "${target_version}"
    PLUGIN_DESCRIPTION "Lowrey Lincolnwood spinet organ"
    PLUGIN_URL "https://github.com/Derickgtwk/sso25"
    PLUGIN_IS_SYNTH ON
    PLUGIN_IS_MONO OFF
    PLUGIN_CLAP_FEATURES instrument synthesizer stereo
    PLUGIN_VST3_CATEGORIES Instrument Synth
    PLUGIN_CREATE_CLAP ON
    PLUGIN_CREATE_VST3 ON
    PLUGIN_CREATE_AU ON
    PLUGIN_CREATE_LV2 ON
    PLUGIN_CREATE_STANDALONE ON
    PLUGIN_AU_MANUFACTURER "Lwry"
    PLUGIN_AU_SUBTYPE "Lfst"
    PLUGIN_COPY_AFTER_BUILD OFF
    MODULES
        yup::yup_gui
        yup::yup_gui_dialogs
        yup::yup_gui_theme
        yup::yup_audio_processors)
sso25_patch_sdl()   # SDL exists from here on (cmake/sso25_host_fixes.cmake)

target_sources (${target_name}_shared PRIVATE
    Source/PluginProcessor.cpp
    Source/FactoryPresets.cpp
    Source/PluginEditor.cpp
    Source/Skin.cpp
    Source/DiagLog.cpp)
target_include_directories (${target_name}_shared PRIVATE Source)
target_include_directories (${target_name}_shared PRIVATE ${CMAKE_BINARY_DIR}/assets)
add_dependencies (${target_name}_shared sso25_assets)

# The font objects go into every plugin binary (an OBJECT library linked straight to each target).
foreach (binary standalone_plugin vst3_plugin clap_plugin lv2_plugin lv2_ttl_generator au_plugin)
    if (TARGET ${target_name}_${binary})
        target_link_libraries (${target_name}_${binary} PRIVATE sso25_assets)
    endif()
endforeach()

# Linker maps for the CPU check in CI (tests/cpu_baseline_check.py): a Windows binary carries no
# function names, and the map tells which function each AVX/FMA instruction belongs to. The maps
# stay in the build folder (never in a bundle).
if (MSVC)
    file (MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/maps")
    foreach (binary standalone_plugin vst3_plugin clap_plugin)
        if (TARGET ${target_name}_${binary})
            target_link_options (${target_name}_${binary} PRIVATE "/MAP:${CMAKE_BINARY_DIR}/maps/${binary}.map")
        endif()
    endforeach()
endif()

# Offline engine test (no framework): renders demo WAVs and checks tuning, locking and foldback.
add_executable (EngineTest tests/EngineTest.cpp)
target_include_directories (EngineTest PRIVATE Source)
target_compile_features (EngineTest PRIVATE cxx_std_17)
find_package (Threads REQUIRED)   # the editor note queue test runs a producer thread
target_link_libraries (EngineTest PRIVATE Threads::Threads)

# A minimal VST3 host that loads the built plugin and plays it (tests the binary as a DAW would load it).
include (FetchContent)
FetchContent_GetProperties (vst3sdk SOURCE_DIR sso25_vst3sdk_dir)
if (sso25_vst3sdk_dir AND NOT APPLE)   # tested on Windows and Linux
    add_executable (Vst3Host tests/Vst3Host.cpp ${sso25_vst3sdk_dir}/pluginterfaces/base/funknown.cpp)
    target_include_directories (Vst3Host PRIVATE ${sso25_vst3sdk_dir})
    target_compile_features (Vst3Host PRIVATE cxx_std_17)
    if (WIN32)
        target_link_libraries (Vst3Host PRIVATE psapi)
    elseif (UNIX)
        target_link_libraries (Vst3Host PRIVATE ${CMAKE_DL_LIBS})
    endif()
    # A zoo of generated hosts (threads, many instances, the editor, DAW habits) built on Vst3Host
    add_executable (Vst3Zoo tests/Vst3Zoo.cpp ${sso25_vst3sdk_dir}/pluginterfaces/base/funknown.cpp)
    target_include_directories (Vst3Zoo PRIVATE ${sso25_vst3sdk_dir} tests)
    target_compile_features (Vst3Zoo PRIVATE cxx_std_17)
    if (WIN32)
        target_link_libraries (Vst3Zoo PRIVATE psapi)
    elseif (UNIX)
        find_package (X11 REQUIRED)
        find_package (Threads REQUIRED)
        target_link_libraries (Vst3Zoo PRIVATE ${CMAKE_DL_LIBS} X11::X11 Threads::Threads)
    endif()
endif()

# A minimal CLAP host: the same MIDI checks as Vst3Host's "midi" mode, through CLAP.
if (EXISTS "${CMAKE_BINARY_DIR}/externals/clap/include/clap/clap.h" AND NOT APPLE)
    add_executable (ClapHost tests/ClapHost.cpp)
    target_include_directories (ClapHost PRIVATE "${CMAKE_BINARY_DIR}/externals/clap/include")
    target_compile_features (ClapHost PRIVATE cxx_std_17)
    if (UNIX)
        find_package (X11 REQUIRED)   # the "gui" mode opens the plugin window in an X11 window
        target_link_libraries (ClapHost PRIVATE ${CMAKE_DL_LIBS} X11::X11)
    endif()
    # A zoo of generated CLAP hosts (threads, many instances, the window, CLAP thread rules)
    add_executable (ClapZoo tests/ClapZoo.cpp)
    target_include_directories (ClapZoo PRIVATE "${CMAKE_BINARY_DIR}/externals/clap/include")
    target_compile_features (ClapZoo PRIVATE cxx_std_17)
    if (UNIX)
        find_package (Threads REQUIRED)
        target_link_libraries (ClapZoo PRIVATE ${CMAKE_DL_LIBS} X11::X11 X11::Xtst Threads::Threads)   # XTest drags the resize corner
    endif()
endif()
