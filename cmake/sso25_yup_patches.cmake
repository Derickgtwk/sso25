# SSO-25: every change made to the downloaded YUP code, in one place (included by CMakeLists.txt;
# sso25_yup_src is the YUP checkout). Each patch looks for the exact YUP code it changes and stops
# the configure when that code is not there any more; a file already patched (its marker present)
# is left alone, so configuring again changes nothing.

# sso25_patch (file marker old1 new1 [old2 new2 ...]): replaces each old text with its new one
function (sso25_patch file marker)
    file (READ "${file}" src)
    if (src MATCHES "${marker}")
        return()
    endif()
    math (EXPR last "${ARGC} - 1")
    foreach (i RANGE 2 ${last} 2)
        math (EXPR j "${i} + 1")
        set (old "${ARGV${i}}")
        set (new "${ARGV${j}}")
        string (FIND "${src}" "${old}" at)
        if (at EQUAL -1)
            message (FATAL_ERROR "SSO-25: YUP changed, the ${marker} patch of ${file} could not be applied:\n${old}")
        endif()
        string (REPLACE "${old}" "${new}" src "${src}")
    endforeach()
    file (WRITE "${file}" "${src}")
endfunction()

# Windows: rive compiles its Direct3D shaders again for every window, which made opening the
# plugin window slow. cmake/rive_d3d_shader_cache.inl keeps them in memory and on disk; this also
# stops rive from closing the host when the shader compiler only prints a warning.
if (WIN32)
    sso25_patch ("${sso25_yup_src}/thirdparty/rive/source/renderer/d3d/pipeline_manager.cpp" "SSO25_SHADER_CACHE"
        "#include <sstream>"
        "#include <sstream>\n#include <chrono>\n#include <cstdlib>\n#include <cstring>\n#include <filesystem>\n#include <fstream>\n#include <functional>\n#include <mutex>\n#include <unordered_map> // SSO25_SHADER_CACHE"
        "ComPtr<ID3DBlob> compile_shader_to_blob("
        "ComPtr<ID3DBlob> compile_shader_to_blob_uncached("
        "reinterpret_cast<char*>(errors->GetBufferPointer()));\n    abort();"
        "reinterpret_cast<char*>(errors->GetBufferPointer()));"
        "}; // namespace rive::gpu::d3d_utils"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/rive_d3d_shader_cache.inl\"\n}; // namespace rive::gpu::d3d_utils")
endif()

# Windows: inside a DAW the plugin window is a child of the DAW's window. SDL learns its screen
# position only when the child window itself moves, never when the DAW window is dragged, so after
# that YUP put the window where it no longer was and its menus hit-tested the wrong spot (the preset
# menu missed the item clicked, or closed). The position now comes from Windows each time.
if (WIN32)
    sso25_patch ("${sso25_yup_src}/modules/yup_gui/native/yup_Windowing_sdl.cpp" "SSO25_CHILD_SCREEN_POS"
        "        SDL_GetWindowPosition (window, &x, &y);\n\n    scale = windowUnitsPerPoint;"
        "        SDL_GetWindowPosition (window, &x, &y);\n\n    if (window != nullptr && parentWindow != nullptr) // SSO25_CHILD_SCREEN_POS\n    {\n        const auto contentPosition = getWindowContentPosition (window);\n        x = roundToInt (contentPosition.getX());\n        y = roundToInt (contentPosition.getY());\n    }\n\n    scale = windowUnitsPerPoint;")
endif()

include (${CMAKE_CURRENT_LIST_DIR}/sso25_file_chooser.cmake) # the save window opens where SSO-25 asks, in front
include (${CMAKE_CURRENT_LIST_DIR}/sso25_host_fixes.cmake)  # CLAP window size, hosts that give outputs without buffers
include (${CMAKE_CURRENT_LIST_DIR}/sso25_linux_graphics.cmake)  # old/missing OpenGL, broken drivers, no display: say so, don't crash
if (WIN32)
    include (${CMAKE_CURRENT_LIST_DIR}/sso25_windows_graphics.cmake)  # Direct3D device fallback + log (Ableton, Windows 10)
endif()

# (sso25_vst3w: the VST3 wrapper, set by sso25_host_fixes.cmake)

# VST3: the class IDs of SSO-25 1.0.0 (JUCE: manufacturer Lwry, plugin Lfst), so that a DAW opens
# projects saved with it using this build. YUP derives them from the plugin ID otherwise.
sso25_patch ("${sso25_vst3w}" "SSO25_JUCE_CLASS_IDS"
    "static const auto YupPlugin_Processor_UID = toFUID (YupPlugin_Id);"
    "static const FUID YupPlugin_Processor_UID (0xABCDEF01, 0x9182FAEB, 0x4C777279, 0x4C667374); // SSO25_JUCE_CLASS_IDS"
    "static const auto YupPlugin_Controller_UID = toFUID (YupPlugin_Id \".controller\");"
    "static const FUID YupPlugin_Controller_UID (0xABCDEF01, 0x1234ABCD, 0x4C777279, 0x4C667374);")

# VST3: MIDI controllers (CC 11 expression, CC 64 glide, MIDI learn, all notes off). VST3 hosts send
# them only to the parameters a plugin names in IMidiMapping, and YUP names none, so they never
# arrived. cmake/sso25_vst3_midi_cc.inl gives each controller a hidden parameter, as JUCE did in
# 1.0.0, and turns its changes back into MIDI messages. In order: the include; IMidiMapping; the
# hidden parameters after the Bypass parameter (the last of setupParameters(); SSO-25 does not own
# its bypass); the controllers become MIDI before the note events are read, so the buffer is
# cleared first.
sso25_patch ("${sso25_vst3w}" "SSO25_MIDI_CC"
    "class AudioPluginControllerVST3\n    : public Vst::EditController"
    "#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_vst3_midi_cc.inl\" // SSO25_MIDI_CC\n\nclass AudioPluginControllerVST3\n    : public Vst::EditController"
    "                                                    Vst::ParamID& id) override\n    {\n"
    "                                                    Vst::ParamID& id) override\n    {\n        if (sso25_midi_cc::paramFor (busIndex, channel, midiControllerNumber, id))\n            return kResultTrue;\n"
    "            Vst::kRootUnitId,\n            nullptr);\n    }\n\n    // Exposes the processor presets"
    "            Vst::kRootUnitId,\n            nullptr);\n\n        sso25_midi_cc::addParameters (parameters);\n    }\n\n    // Exposes the processor presets"
    "        midiBuffer.clear();\n        noteExpressions.clear();\n"
    "        noteExpressions.clear();\n"
    "        // --- Process Parameters ---\n"
    "        midiBuffer.clear();\n\n        // --- Process Parameters ---\n"
    "                    const auto parameter = processor->getParameterByHostID (static_cast<uint32> (tag));\n"
    "                    if (sso25_midi_cc::isCcParam (tag))\n                    {\n                        sso25_midi_cc::addToMidi (*queue, tag, lastSampleOffset, midiBuffer);\n                        continue;\n                    }\n\n                    const auto parameter = processor->getParameterByHostID (static_cast<uint32> (tag));\n")
