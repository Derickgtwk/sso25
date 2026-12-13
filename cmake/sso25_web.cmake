# SSO-25 in the browser (WebAssembly, built with Emscripten): the Standalone app on a web page, so
# people can play the organ without installing anything (owner, 2026-12-13). YUP builds only the
# Standalone format there; it plays through the browser's AudioWorklet and reads MIDI keyboards
# through Web MIDI (Chrome, Edge, Opera, Firefox; not Safari). The page is published by .github/workflows/web.yml.
#
#   emcmake cmake -G Ninja -B build-web -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-web --target sso25_standalone_plugin     -> build-web/SSO-25.{html,js,wasm}
#
# Included by CMakeLists.txt only when building with Emscripten.

set (sso25_standalone_dir "${sso25_yup_src}/modules/yup_audio_plugin_client/standalone")

# On a web page most visitors have no MIDI keyboard: the on-screen keyboard is open from the start.
sso25_patch ("${sso25_standalone_dir}/yup_StandaloneContent.h" "SSO25_WEB_KEYBOARD"
    "        addChildComponent (keyboard);\n"
    "        addChildComponent (keyboard);\n#if YUP_EMSCRIPTEN // SSO25_WEB_KEYBOARD: the on-screen keyboard is open from the start\n        keyboard.setVisible (playsNotes);\n#endif\n")

# A MIDI keyboard plays as soon as the browser shows it (after the visitor allows MIDI), without a
# trip to Settings > Active MIDI inputs. Each input is turned on once, when it first appears, so one
# turned off in Settings stays off until the page is opened again.
sso25_patch ("${sso25_standalone_dir}/yup_audio_plugin_client_Standalone.cpp" "SSO25_WEB_MIDI_INPUTS"
    "        deviceManager.addMidiInputDeviceCallback ({}, &player.getMidiMessageCollector());\n"
    "        deviceManager.addMidiInputDeviceCallback ({}, &player.getMidiMessageCollector());\n\n#if YUP_EMSCRIPTEN // SSO25_WEB_MIDI_INPUTS: each MIDI input is turned on when it first appears\n        sso25MidiInputs.onTimer = [this]\n        {\n            for (const auto& input : MidiInput::getAvailableDevices())\n            {\n                if (sso25SeenMidiInputs.contains (input.identifier))\n                    continue;\n\n                sso25SeenMidiInputs.add (input.identifier);\n                deviceManager.setMidiInputDeviceEnabled (input.identifier, true);\n            }\n        };\n        sso25MidiInputs.startTimer (500);\n#endif\n"
    "    bool settingsRequested = false;\n};"
    "    bool settingsRequested = false;\n\n#if YUP_EMSCRIPTEN // SSO25_WEB_MIDI_INPUTS\n    TimedCallback sso25MidiInputs;\n    StringArray sso25SeenMidiInputs;\n#endif\n};")

# The page around the organ: YUP's page for Emscripten apps, with the SSO-25 name, a link back to
# the repository and a line on what the browser version can do.
file (READ "${sso25_yup_src}/cmake/platforms/emscripten/shell.html" sso25_shell)
string (FIND "${sso25_shell}" "<div class=\"brand\">" sso25_brand_begin)
string (FIND "${sso25_shell}" "<b class=\"caps\">yup!</b>" sso25_brand_end)
if (sso25_brand_begin EQUAL -1 OR sso25_brand_end EQUAL -1)
    message (FATAL_ERROR "SSO-25: YUP's web page changed, cmake/sso25_web.cmake could not make the SSO-25 page")
endif()
string (SUBSTRING "${sso25_shell}" ${sso25_brand_begin} -1 sso25_shell_tail)
string (FIND "${sso25_shell_tail}" "</div>" sso25_brand_len)
string (SUBSTRING "${sso25_shell}" ${sso25_brand_begin} ${sso25_brand_len} sso25_brand)
string (REPLACE "${sso25_brand}"
    "<div class=\"brand\">\n        <a class=\"caps\" href=\"https://github.com/Derickgtwk/sso25\">SSO-25</a>\n        <span class=\"chip\">Lowrey organ, in the browser</span>\n      "
    sso25_shell "${sso25_shell}")
# (a function per replacement: the CSS has semicolons, which a CMake list would split)
function (sso25_web_replace old new)
    string (FIND "${sso25_shell}" "${old}" at)
    if (at EQUAL -1)
        message (FATAL_ERROR "SSO-25: YUP's web page changed, cmake/sso25_web.cmake could not find:\n${old}")
    endif()
    string (REPLACE "${old}" "${new}" sso25_shell "${sso25_shell}")
    set (sso25_shell "${sso25_shell}" PARENT_SCOPE)
endfunction()
sso25_web_replace ("<title>YUP! On Emscripten</title>" "<title>SSO-25 - play the organ in your browser</title>")
sso25_web_replace ("Click the canvas to enable audio" "Click the organ to turn on the sound")
sso25_web_replace ("      .rail--bottom {\n"
    "      .brand a { color: #fff; text-decoration: none; }\n      .note { margin-right: auto; font: 400 11px/1.4 var(--sans); opacity: 0.6; }\n      .note a { color: var(--pale); }\n      .seg { white-space: nowrap; }\n      @media (max-width: 780px) { .note { display: none; } }\n\n      .rail--bottom {\n")
sso25_web_replace ("    <footer class=\"rail rail--bottom\">\n"
    "    <footer class=\"rail rail--bottom\">\n      <p class=\"note\">MIDI keyboards work in Chrome, Edge, Opera and Firefox, not in Safari (allow MIDI when asked). The browser adds some delay to the sound: for playing, get the <a href=\"https://github.com/Derickgtwk/sso25/releases/latest\">VST3, CLAP, AU or Standalone app</a>.</p>\n")
set (sso25_web_shell "${CMAKE_BINARY_DIR}/sso25_web_shell.html")
file (WRITE "${sso25_web_shell}" "${sso25_shell}")
