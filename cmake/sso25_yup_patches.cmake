# SSO-25: every change made to the downloaded YUP code, in one place (included by CMakeLists.txt;
# sso25_yup_src is the YUP checkout). Each patch looks for the exact YUP code it changes and stops
# the configure when that code is not there any more; a file already patched (its marker present)
# is left alone, so configuring again changes nothing.

# The YUP folders and files that several patches change (sso25_*.cmake use these names)
set (sso25_gui "${sso25_yup_src}/modules/yup_gui")
set (sso25_sdlw "${sso25_gui}/native/yup_Windowing_sdl.cpp")                       # the windows
set (sso25_sdlutil "${sso25_gui}/native/yup_WindowingUtilities_sdl.cpp")           # inside a DAW's window
set (sso25_wrappers "${sso25_yup_src}/modules/yup_audio_plugin_client")
set (sso25_clapw "${sso25_wrappers}/clap/yup_audio_plugin_client_CLAP.cpp")
set (sso25_vst3w "${sso25_wrappers}/vst3/yup_audio_plugin_client_VST3.cpp")
set (sso25_auw "${sso25_wrappers}/au/yup_audio_plugin_client_AU.mm")
set (sso25_standalone "${sso25_wrappers}/standalone/yup_audio_plugin_client_Standalone.cpp")
set (sso25_standalone_content "${sso25_wrappers}/standalone/yup_StandaloneContent.h")   # its window: top bar, Settings, keyboard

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
        "#include <sstream>\n#include <atomic>\n#include <chrono>\n#include <cstdlib>\n#include <cstring>\n#include <filesystem>\n#include <fstream>\n#include <functional>\n#include <mutex>\n#include <unordered_map>\n#include <vector> // SSO25_SHADER_CACHE"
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
# Linux has the same problem (below, SSO25_X11_EMBEDDED_SCREEN_POS), so it gets this too.
if (WIN32 OR (UNIX AND NOT APPLE))
    sso25_patch ("${sso25_sdlw}" "SSO25_CHILD_SCREEN_POS"
        "        SDL_GetWindowPosition (window, &x, &y);\n\n    scale = windowUnitsPerPoint;"
        "        SDL_GetWindowPosition (window, &x, &y);\n\n    if (window != nullptr && parentWindow != nullptr) // SSO25_CHILD_SCREEN_POS\n    {\n        const auto contentPosition = getWindowContentPosition (window);\n        x = roundToInt (contentPosition.getX());\n        y = roundToInt (contentPosition.getY());\n    }\n\n    scale = windowUnitsPerPoint;")
endif()

# Linux: after the DAW window was moved (or placed by the window manager after the plugin opened),
# the plugin's resize corner, faders and drags no longer followed the mouse, and a release could be
# taken for one outside the window. YUP works out where the mouse is from the screen position of the
# plugin window, and on Linux took it from SDL, which only learns it when the plugin window itself
# moves: a window inside the DAW's window never does when the DAW's window moves (ClapZoo
# gui-daw-window). macOS and Windows already ask the system each time; an embedded X11 window now
# does too (XTranslateCoordinates to the root window).
if (UNIX AND NOT APPLE)
    sso25_patch ("${sso25_gui}/native/yup_Windowing_linux.cpp" "SSO25_X11_EMBEDDED_SCREEN_POS"
        "    int (*XFlush) (Display*) = nullptr;\n"
        "    int (*XFlush) (Display*) = nullptr;\n    Bool (*XTranslateCoordinates) (Display*, Window, Window, int, int, int*, int*, Window*) = nullptr; // SSO25_X11_EMBEDDED_SCREEN_POS (optional)\n"
        "        xfixesHandle = dlopen (\"libXfixes.so.3\", RTLD_GLOBAL | RTLD_LAZY);\n"
        "        this->XTranslateCoordinates = reinterpret_cast<decltype (this->XTranslateCoordinates)> (dlsym (libraryHandle, \"XTranslateCoordinates\"));\n\n        xfixesHandle = dlopen (\"libXfixes.so.3\", RTLD_GLOBAL | RTLD_LAZY);\n")
    # YUP opened "libX11.so", the name that only the developer package (libx11-dev, libX11-devel) installs.
    # Without it the plugin window was never put inside the DAW's: the DAW showed an empty window and the
    # organ opened in another one (Debian, Ubuntu, Mint, Fedora, openSUSE as installed). The library's real
    # name is libX11.so.6. CI removes the developer name before it tests the windows.
    sso25_patch ("${sso25_gui}/native/yup_Windowing_linux.cpp" "SSO25_X11_SONAME"
        "        libraryHandle = dlopen (\"libX11.so\", RTLD_GLOBAL | RTLD_LAZY);\n"
        "        libraryHandle = dlopen (\"libX11.so.6\", RTLD_GLOBAL | RTLD_LAZY); // SSO25_X11_SONAME\n        if (libraryHandle == nullptr)\n            libraryHandle = dlopen (\"libX11.so\", RTLD_GLOBAL | RTLD_LAZY);\n")
    sso25_patch ("${sso25_sdlutil}" "SSO25_X11_EMBEDDED_SCREEN_POS"
        "            return { static_cast<float> (clientOrigin.x), static_cast<float> (clientOrigin.y) };\n    }\n#endif\n\n    int x = 0, y = 0;\n    SDL_GetWindowPosition (window, &x, &y);"
        "            return { static_cast<float> (clientOrigin.x), static_cast<float> (clientOrigin.y) };\n    }\n#elif YUP_LINUX\n    // SSO25_X11_EMBEDDED_SCREEN_POS: a window inside a host window (marked by YUP) gets no move when the host's window moves\n    if (window != nullptr && SDL_GetBooleanProperty (SDL_GetWindowProperties (window), \"sso25.embedded\", false))\n    {\n        auto* x11 = X11Functions::getInstance();\n        const auto props = SDL_GetWindowProperties (window);\n        auto* display = static_cast<::Display*> (SDL_GetPointerProperty (props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));\n        const auto xwindow = static_cast<::Window> (SDL_GetNumberProperty (props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));\n\n        if (x11->isX11Available() && x11->XTranslateCoordinates != nullptr && display != nullptr && xwindow != 0)\n        {\n            int rootX = 0, rootY = 0;\n            ::Window child = 0;\n            if (x11->XTranslateCoordinates (display, xwindow, DefaultRootWindow (display), 0, 0, &rootX, &rootY, &child))\n                return { static_cast<float> (rootX), static_cast<float> (rootY) };\n        }\n    }\n#endif\n\n    int x = 0, y = 0;\n    SDL_GetWindowPosition (window, &x, &y);")
endif()

include (${CMAKE_CURRENT_LIST_DIR}/sso25_file_chooser.cmake) # the save window opens where SSO-25 asks, in front
include (${CMAKE_CURRENT_LIST_DIR}/sso25_host_fixes.cmake)  # CLAP window size, hosts that give outputs without buffers
include (${CMAKE_CURRENT_LIST_DIR}/sso25_au_outputs.cmake)  # Audio Unit: the organ's four outputs (Logic, MainStage)
include (${CMAKE_CURRENT_LIST_DIR}/sso25_remote_mouse.cmake)  # Mac: clicks when Logic shows the AU remotely (macOS 26)
include (${CMAKE_CURRENT_LIST_DIR}/sso25_remote_layer.cmake)  # Mac: the panel redraws when Logic shows the AU remotely
include (${CMAKE_CURRENT_LIST_DIR}/sso25_standalone_window.cmake)  # Standalone window kept its size between starts
include (${CMAKE_CURRENT_LIST_DIR}/sso25_standalone_routing.cmake)  # Standalone: each organ output to the sound card outputs picked
include (${CMAKE_CURRENT_LIST_DIR}/sso25_standalone_sound.cmake)  # Standalone: a sound device unplugged, plugged in later, or not chosen
include (${CMAKE_CURRENT_LIST_DIR}/sso25_standalone_midi.cmake)  # Standalone: MIDI button on the top bar, every controller at first, choice kept
include (${CMAKE_CURRENT_LIST_DIR}/sso25_linux_graphics.cmake)  # old/missing OpenGL, broken drivers, no display: say so, don't crash
include (${CMAKE_CURRENT_LIST_DIR}/sso25_mac_render_diag.cmake)  # Mac: panel drawing diagnostics (off unless asked for)
include (${CMAKE_CURRENT_LIST_DIR}/sso25_mac_show_again.cmake)  # Mac: the last picture handed over again, macOS drops some
if (CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    include (${CMAKE_CURRENT_LIST_DIR}/sso25_old_macs.cmake)  # Intel Macs with macOS 10.14 and 10.15
endif()
if (WIN32)
    include (${CMAKE_CURRENT_LIST_DIR}/sso25_windows_graphics.cmake)  # Direct3D device fallback + log (Ableton, Windows 10)
endif()

# VST3: the class IDs of SSO-25 1.0.0 (JUCE: manufacturer Lwry, plugin Lfst), so that a DAW opens
# projects saved with it using this build. YUP derives them from the plugin ID otherwise.
sso25_patch ("${sso25_vst3w}" "SSO25_JUCE_CLASS_IDS"
    "static const auto YupPlugin_Processor_UID = toFUID (YupPlugin_Id);"
    "static const FUID YupPlugin_Processor_UID (0xABCDEF01, 0x9182FAEB, 0x4C777279, 0x4C667374); // SSO25_JUCE_CLASS_IDS"
    "static const auto YupPlugin_Controller_UID = toFUID (YupPlugin_Id \".controller\");"
    "static const FUID YupPlugin_Controller_UID (0xABCDEF01, 0x1234ABCD, 0x4C777279, 0x4C667374);")

# The numbers a DAW keeps for the Bypass and (VST3) Program controls. YUP takes the first free one after
# the plugin's parameters, so every version that added a parameter moved them (71 and 72 up to 0.8.4, 107
# and 108 in 0.8.4.9) and a project's automation of Bypass lost its target. They stay where 0.8.4.9 had
# them; a VST3 host that asks what an unknown control became (IRemapParamID) is told of the older ones.
# Vst3Host midi and ClapHost check them.
sso25_patch ("${sso25_wrappers}/common/yup_AudioPluginUtilities.h" "SSO25_FIXED_IDS"
    "    return findFirstUnusedHostParameterID (processor, static_cast<uint32> (processor.getParameters().size()));"
    "    return findFirstUnusedHostParameterID (processor, 107); // SSO25_FIXED_IDS: not the number of parameters, which grows")
sso25_patch ("${sso25_vst3w}" "SSO25_FIXED_IDS"
    "            newParamID = oldParamID;\n            return kResultOk;\n        }\n\n        return kResultFalse;\n"
    "            newParamID = oldParamID;\n            return kResultOk;\n        }\n\n        if (oldParamID == 71 || (oldParamID == 72 && hasProgramList())) // SSO25_FIXED_IDS: Bypass and Program up to 0.8.4\n        {\n            newParamID = oldParamID == 71 ? static_cast<Vst::ParamID> (bypass.getHostParameterID()) : programParameterID;\n            return kResultOk;\n        }\n\n        return kResultFalse;\n")

# VST3: MIDI controllers (CC 11 expression, CC 64 glide, MIDI learn, all notes off). VST3 hosts send
# them only to the parameters a plugin names in IMidiMapping, and YUP names none, so they never
# arrived. cmake/sso25_vst3_midi_cc.inl gives each controller a hidden parameter, as JUCE did in
# 1.0.0, and turns its changes back into MIDI messages. In order: the include; IMidiMapping; the
# controllers become MIDI before the note events are read, so the buffer is cleared first. The
# hidden parameters themselves join the list in SSO25_FIXED_PLACES, below.
sso25_patch ("${sso25_vst3w}" "SSO25_MIDI_CC"
    "class AudioPluginControllerVST3\n    : public Vst::EditController"
    "#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_vst3_midi_cc.inl\" // SSO25_MIDI_CC\n\nclass AudioPluginControllerVST3\n    : public Vst::EditController"
    "                                                    Vst::ParamID& id) override\n    {\n"
    "                                                    Vst::ParamID& id) override\n    {\n        if (sso25_midi_cc::paramFor (busIndex, channel, midiControllerNumber, id))\n            return kResultTrue;\n"
    "        midiBuffer.clear();\n        noteExpressions.clear();\n"
    "        noteExpressions.clear();\n"
    "        // --- Process Parameters ---\n"
    "        midiBuffer.clear();\n\n        // --- Process Parameters ---\n"
    "                    const auto parameter = processor->getParameterByHostID (static_cast<uint32> (tag));\n"
    "                    if (sso25_midi_cc::isCcParam (tag))\n                    {\n                        sso25_midi_cc::addToMidi (*queue, tag, lastSampleOffset, midiBuffer);\n                        continue;\n                    }\n\n                    const auto parameter = processor->getParameterByHostID (static_cast<uint32> (tag));\n")

# VST3: Program and Bypass keep their places in the list too. Ardour writes a control's place in the list,
# not its number, into a project: at the end of the list, where YUP puts them, every new parameter of the
# organ took the place Bypass had, and automation of Bypass in a project of 0.8.4.9 moved the new control
# instead. They stay after the 107 parameters of 0.8.4.9; later ones come after them, and the MIDI
# controllers' hidden ones (above) at the very end. Vst3Host midi checks it.
sso25_patch ("${sso25_vst3w}" "SSO25_FIXED_PLACES"
    "            const auto parameter = processor->getParameters()[parameterIndex];\n            auto flags = "
    "            if (parameterIndex == 107) // SSO25_FIXED_PLACES\n                addProgramAndBypass();\n\n            const auto parameter = processor->getParameters()[parameterIndex];\n            auto flags = "
    "        addProgramParameter();\n\n        if (bypass.isProcessorOwned())\n            return;\n\n        // VST3 bypass parameter (always the last parameter)\n"
    "        sso25_midi_cc::addParameters (parameters);\n    }\n\n    void addProgramAndBypass()\n    {\n        addProgramParameter();\n\n        if (bypass.isProcessorOwned())\n            return;\n\n")

# After SSO25_MIDI_CC, which moves the line where the MIDI of a block is cleared.
# VST3 calls without samples: a DAW whose audio stands still sends parameter changes that way, MIDI controllers are
# parameters there, and some send notes too. The wrapper made MIDI of them for a block that was never played, and the
# next call threw it away: a pedal moved then stayed where it was, a key let go went on sounding (Vst3Zoo
# calls-without-audio). They now wait for the next call with samples, unless processing is stopped before it.
sso25_patch ("${sso25_vst3w}" "SSO25_EVENTS_WITHOUT_AUDIO"
    "        midiBuffer.clear();\n\n        // --- Process Parameters ---\n"
    "        // SSO25_EVENTS_WITHOUT_AUDIO: the MIDI of calls without samples waits for one with samples\n        if (! midiWaits.exchange (false))\n            midiBuffer.clear();\n\n        // --- Process Parameters ---\n"
    "        const auto* noteExpressionBuffer = noteExpressions.apply (midiBuffer);\n\n        // --- Process Audio ---\n"
    "        if (data.numSamples <= 0)\n        {\n            midiWaits = midiBuffer.getNumEvents() < 1024;\n            return kResultOk;\n        }\n\n        const auto* noteExpressionBuffer = noteExpressions.apply (midiBuffer);\n\n        // --- Process Audio ---\n"
    "        if (! state)\n            processor->flush();\n\n        return kResultOk;\n"
    "        if (! state)\n        {\n            midiWaits = false;\n            processor->flush();\n        }\n\n        return kResultOk;\n"
    "    MidiBuffer midiBuffer;\n    ParameterChangeBuffer paramChangeBuffer;\n    std::vector<float*> outputChannelsFloat;\n"
    "    MidiBuffer midiBuffer;\n    std::atomic<bool> midiWaits { false };\n    ParameterChangeBuffer paramChangeBuffer;\n    std::vector<float*> outputChannelsFloat;\n")
