# SSO-25 in the browser (WebAssembly, built with Emscripten): the Standalone app on a web page, so
# people can play the organ without installing anything (owner, 2026-12-13). YUP builds only the
# Standalone format there; it plays through the browser's AudioWorklet and reads MIDI keyboards
# through Web MIDI (Chrome, Edge, Opera, Firefox; not Safari). The page is published by .github/workflows/web.yml.
#
#   emcmake cmake -G Ninja -B build-web -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-web --target sso25_standalone_plugin     -> build-web/SSO-25.{html,js,wasm}
#
# Included by CMakeLists.txt only when building with Emscripten.


# On a web page most visitors have no MIDI keyboard: the on-screen keyboard is open from the start.
sso25_patch ("${sso25_standalone_content}" "SSO25_WEB_KEYBOARD"
    "        addChildComponent (keyboard);\n"
    "        addChildComponent (keyboard);\n#if YUP_EMSCRIPTEN // SSO25_WEB_KEYBOARD: the on-screen keyboard is open from the start\n        keyboard.setVisible (playsNotes);\n#endif\n")

# Phones, tablets and small windows (owner, 2026-12-21): on a touch screen or a small window the
# on-screen keyboard grows taller and shows fewer, wider keys (about 44 px a white key, for
# fingers), with octave buttons wide enough to tap. A mouse on a large window keeps YUP's 80 px
# keyboard of seven octaves.
sso25_patch ("${sso25_standalone_content}" "SSO25_WEB_TOUCH_KEYBOARD"
    "        if (isKeyboardVisible())\n            keyboard.setBounds (bounds.removeFromBottom (static_cast<float> (keyboardHeight)));\n"
    "        if (isKeyboardVisible())\n        {\n#if YUP_EMSCRIPTEN // SSO25_WEB_TOUCH_KEYBOARD\n            const bool small = bounds.getHeight() < 600.0f || bounds.getWidth() < 700.0f || EM_ASM_INT ({ return window.matchMedia && matchMedia (\"(pointer: coarse)\").matches ? 1 : 0; }) != 0;\n            const float height = small ? jlimit (80.0f, 170.0f, std::round (bounds.getHeight() * 0.32f)) : static_cast<float> (keyboardHeight);\n            keyboard.setBounds (bounds.removeFromBottom (height));\n            sso25FitKeys (small);\n#else\n            keyboard.setBounds (bounds.removeFromBottom (static_cast<float> (keyboardHeight)));\n#endif\n        }\n"
    "    Rectangle<float> getLetterboxedBounds() const\n"
    "#if YUP_EMSCRIPTEN // SSO25_WEB_TOUCH_KEYBOARD\n    // Small: as many keys as fit at about 44 px a white key, from where the keyboard was scrolled to\n    // (C3 at first); large: the seven octaves the keyboard starts with.\n    void sso25FitKeys (bool small)\n    {\n        keyboard.setScrollButtonWidth (small ? 34.0f : 16.0f);\n        if (! small)\n        {\n            if (sso25SmallKeys)\n                keyboard.setVisibleRange (12, 96);\n            sso25SmallKeys = false;\n            return;\n        }\n        const int whites = jlimit (8, 52, static_cast<int> ((keyboard.getWidth() - 68.0f) / 44.0f));\n        int lowest = sso25SmallKeys ? keyboard.getLowestVisibleKey() : 48;\n        while (MidiMessage::isMidiNoteBlack (lowest) && lowest > 0)\n            --lowest;\n        int highest = lowest, count = 1;\n        while (count < whites && highest < 127)\n            if (! MidiMessage::isMidiNoteBlack (++highest))\n                ++count;\n        if (highest > 120)\n            lowest = jmax (0, lowest - (highest - 120)), highest = 120;\n        keyboard.setVisibleRange (lowest, highest);\n        sso25SmallKeys = true;\n    }\n    bool sso25SmallKeys = false;\n#endif\n\n    Rectangle<float> getLetterboxedBounds() const\n")

# A phone has no mouse: YUP turns the sound on with the first click on the page, but a finger lifting
# off the screen is a touch, not a click (the windowing code takes over the touches), so on a phone
# the organ stayed silent. The end of a touch turns it on as well. (A plain page listener could
# resume the browser's audio, but the device must also prepare the organ, as the click does.)
# The sound is ready some time after the organ shows (seconds in Firefox on a slow computer): a click in
# between was lost, and the organ stayed silent until the next one. Now it turns the sound on when ready.
set (sso25_worklet "${sso25_yup_src}/modules/yup_audio_devices/native/yup_AudioWorklet_emscripten.cpp")
sso25_patch ("${sso25_worklet}" "SSO25_WEB_TOUCH_AUDIO"
    "class AudioWorkletAudioIODevice final : public AudioIODevice\n{"
    "static std::atomic<void*> sso25TouchAudioDevice { nullptr }; // SSO25_WEB_TOUCH_AUDIO: the open device a touch turns on\n\nclass AudioWorkletAudioIODevice final : public AudioIODevice\n{"
    "            emscripten_set_click_callback (\"canvas\", nullptr, 0, nullptr);\n"
    "            emscripten_set_click_callback (\"canvas\", nullptr, 0, nullptr);\n            void* self = this;\n            sso25TouchAudioDevice.compare_exchange_strong (self, nullptr);\n"
    "        emscripten_set_click_callback (\"canvas\", reinterpret_cast<void*> (this), 0, canvasClickCallback);\n    }\n"
    "        emscripten_set_click_callback (\"canvas\", reinterpret_cast<void*> (this), 0, canvasClickCallback);\n\n        sso25TouchAudioDevice = this;\n        EM_ASM ({\n            var canvas = document.querySelector (\"canvas\");\n            if (! canvas || canvas.sso25TouchAudio)\n                return;\n            canvas.sso25TouchAudio = true;\n            canvas.addEventListener (\"touchend\", function () { Module._sso25WebTouchAudio(); }, true);\n        });\n\n        // A click made while the sound was still getting ready counts too\n        if (EM_ASM_INT ({ return navigator.userActivation && navigator.userActivation.hasBeenActive ? 1 : 0; }) != 0)\n            canvasClick();\n    }\n\npublic:\n    void sso25TouchAudio() { canvasClick(); }\n\nprivate:\n"
    "} // namespace yup"
    "extern \"C\" void EMSCRIPTEN_KEEPALIVE sso25WebTouchAudio()\n{\n    if (auto* device = static_cast<AudioWorkletAudioIODevice*> (sso25TouchAudioDevice.load()))\n        device->sso25TouchAudio();\n}\n\n} // namespace yup")

# A MIDI keyboard plays as soon as the browser shows it (after the visitor allows MIDI), without a
# trip to Settings: the Standalone's own MIDI choice (cmake/sso25_standalone_midi.inl) starts with
# every controller playing, and in the browser looks for new ones twice a second.

# That search asked the visitor for MIDI again each time when MIDI was refused or the question was closed, twice
# a second for as long as the page was open. Now it asks once; if MIDI is allowed later in the browser's settings
# for the page, the keyboards appear without a reload.
sso25_patch ("${sso25_yup_src}/modules/yup_audio_devices/native/yup_Midi_wasm.cpp" "SSO25_WEB_MIDI_ASK_ONCE"
    "        Module.yupMidiRequestPending = false;\n        Module._yupWebMidiAccessRejected();\n        return;\n"
    "        Module.yupMidiRequestPending = false; // SSO25_WEB_MIDI_ASK_ONCE\n        return;\n"
    "        console.error ('Web MIDI access denied or unavailable:', error);\n        Module._yupWebMidiAccessRejected();\n"
    "        console.warn ('Web MIDI access denied or unavailable:', error);\n        if (navigator.permissions && navigator.permissions.query)\n            navigator.permissions.query ({ name: 'midi', sysex: true }).then (function (status)\n            {\n                Module.sso25MidiPermission = status;\n                status.onchange = function ()\n                {\n                    if (status.state === 'granted')\n                        Module._yupWebMidiAccessRejected(); // the next search asks, and is given access\n                };\n            }).catch (function () {});\n")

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
    "<div class=\"brand\">\n        <a class=\"caps\" href=\"https://github.com/Derickgtwk/sso25\" target=\"_blank\" rel=\"noopener\">SSO-25</a>\n        <span class=\"chip\">Lowrey organ, in the browser</span>\n      "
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
sso25_web_replace ("Click the canvas to enable audio" "Click or tap the organ to turn on the sound")
sso25_web_replace ("      .rail--bottom {\n"
    "      .brand a { color: #fff; text-decoration: none; }\n      .note { margin-right: auto; font: 400 11px/1.4 var(--sans); opacity: 0.6; }\n      .note a { color: var(--pale); }\n      .seg { white-space: nowrap; }\n      @media (max-width: 780px) { .note { display: none; } }\n\n      .rail--bottom {\n")
sso25_web_replace ("    <footer class=\"rail rail--bottom\">\n"
    "    <footer class=\"rail rail--bottom\">\n      <p class=\"note\">MIDI keyboards work in Chrome, Edge, Opera and Firefox, not in Safari (allow MIDI when asked). The browser adds some delay to the sound: for playing, get the <a href=\"https://github.com/Derickgtwk/sso25/releases/latest\" target=\"_blank\" rel=\"noopener\">VST3, CLAP, AU or Standalone app</a>.</p>\n")
# Phones and tablets: see the CSS and script below
sso25_web_replace ("\n      @media (prefers-reduced-motion: reduce) {\n" "\n      /* Phones and tablets (owner, 2026-12-21): the organ takes the whole screen, the fingers go to\n         the organ (no page scrolling or zooming under them), and two hints: turn the phone sideways,\n         and how to zoom into the console. */\n      .eject { top: 9px; right: auto; left: 14px; opacity: 0.6; }\n      html, body { height: 100dvh; overscroll-behavior: none; }\n      canvas#canvas { touch-action: none; }\n      body.touch .eject { display: none; }\n      .fs {\n        position: fixed; top: 3px; left: 6px; z-index: 3; display: none;\n        padding: 3px 10px; border: 1px solid #6e5a39; border-radius: 3px;\n        background: rgb(27 22 18 / 0.85); color: #e8dcc0;\n        font: 500 11px/1.3 var(--sans); letter-spacing: 0.08em;\n      }\n      body.touch.can-fullscreen .fs { display: block; }\n      @media (orientation: portrait) and (max-width: 700px) { body.touch .fs { display: none !important; } }\n      .turn, .gesture-hint {\n        position: fixed; z-index: 5; display: none; color: #f3ecdc;\n        font: 400 15px/1.5 var(--sans); text-align: center;\n      }\n      .turn {\n        inset: 0; place-content: center; justify-items: center; gap: 18px; padding: 32px;\n        background: rgb(18 13 8 / 0.94);\n      }\n      .turn b { font-size: 19px; color: #fff; }\n      .turn button {\n        padding: 10px 18px; border: 1px solid #6e5a39; border-radius: 4px; color: #e8dcc0;\n        font: 500 13px/1.2 var(--sans);\n      }\n      @media (orientation: portrait) and (max-width: 700px) {\n        body.touch:not(.turn-dismissed) .turn { display: grid; }\n      }\n      .gesture-hint {\n        left: 50%; top: 34px; transform: translateX(-50%); max-width: 92vw; padding: 8px 14px;\n        border: 1px solid #6e5a39; border-radius: 4px; background: rgb(27 22 18 / 0.9);\n        font-size: 12px; pointer-events: none; transition: opacity 0.6s ease; z-index: 4;\n      }\n      body.touch.is-running.show-gesture-hint .gesture-hint { display: block; }\n      body.touch.is-running.hide-gesture-hint .gesture-hint { opacity: 0; }\n\n      @media (prefers-reduced-motion: reduce) {\n")
sso25_web_replace ("    <button class=\"eject\" type=\"button\" id=\"eject\">exit full window</button>\n" "    <button class=\"eject\" type=\"button\" id=\"eject\">exit full window</button>\n    <button class=\"fs\" type=\"button\" id=\"sso25-fullscreen\">Full screen</button>\n    <div class=\"turn\" role=\"dialog\" aria-label=\"Turn the phone sideways\">\n      <b>Turn your phone sideways</b>\n      <p>The organ is wide: it is played with the phone held sideways (landscape).</p>\n      <button type=\"button\" id=\"sso25-portrait\">Play upright anyway</button>\n    </div>\n    <div class=\"gesture-hint\" role=\"status\">Pinch to zoom into the organ. Double-tap the wood to zoom in or out. Hold a tab for its menu.</div>\n")
sso25_web_replace ("      pollMidiState();\n      pollAudioState();\n" "      // ---------------------------------------------------------- phones and tablets\n      // A touch screen: full window from the start (the page around the organ would leave it tiny),\n      // a Full screen button where the browser has one (Android; not the iPhone), the sound of\n      // an iPhone even with its silent switch on, and the hints of the CSS above.\n      var sso25Touch = (window.matchMedia && matchMedia('(pointer: coarse)').matches) || navigator.maxTouchPoints > 0 && !matchMedia('(pointer: fine)').matches;\n\n      if (sso25Touch) {\n        document.body.classList.add('touch');\n        layoutMode = 'window';\n        applyMode('window');\n        var root = document.documentElement;\n        if ((document.fullscreenEnabled || document.webkitFullscreenEnabled) && (root.requestFullscreen || root.webkitRequestFullscreen))\n          document.body.classList.add('can-fullscreen');\n        try { if (navigator.audioSession) navigator.audioSession.type = 'playback'; } catch (e) {}\n      }\n\n      document.getElementById('sso25-fullscreen').addEventListener('click', function () {\n        setMode(isFullscreen() ? 'window' : 'fullscreen');\n        if (screen.orientation && screen.orientation.lock)\n          screen.orientation.lock('landscape').catch(function () {});\n      });\n      document.getElementById('sso25-portrait').addEventListener('click', function () {\n        document.body.classList.add('turn-dismissed');\n      });\n      document.addEventListener('fullscreenchange', function () {\n        document.getElementById('sso25-fullscreen').textContent = isFullscreen() ? 'Exit full screen' : 'Full screen';\n      });\n\n      // A laptop's browser window is shorter than the organ with its keyboard, which was cut off at the\n      // bottom: there it takes the full window from the start, and when the browser's window is made\n      // smaller, unless the person asked for the page (Embedded, or Exit full window).\n      var sso25PageAsked = false;\n      function sso25FitPage() {\n        var stage = document.querySelector('.stage');\n        if (layoutMode === 'embedded' && !sso25PageAsked && !isFullscreen() && (stage.scrollHeight > stage.clientHeight || stage.scrollWidth > stage.clientWidth))\n          setMode('window');\n      }\n      [document.querySelector('.seg[data-mode=\"embedded\"]'), ejectElement].forEach(function (button) {\n        if (button) button.addEventListener('click', function () { sso25PageAsked = true; });\n      });\n      window.addEventListener('resize', function () { if (runtimeReady && !sso25Touch) sso25FitPage(); });\n\n      function sso25AfterStart() {\n        fitWindowToMode();\n        if (!sso25Touch) {\n          sso25FitPage();\n          return;\n        }\n        document.body.classList.add('show-gesture-hint');\n        var hide = function () {\n          document.body.classList.add('hide-gesture-hint');\n          window.setTimeout(function () { document.body.classList.remove('show-gesture-hint'); }, 700);\n        };\n        window.setTimeout(hide, 9000);\n      }\n\n      pollMidiState();\n      pollAudioState();\n")
# Phones and tablets draw with WebGL2: with WebGPU, the page's first choice, the organ played on the
# owner's Android phone (Chrome) but the screen stayed black (2026-12-23). Computers keep WebGPU.
# ?gpu=webgl or ?gpu=webgpu at the end of the address picks one, to find out what a device can do.
sso25_web_replace ("            if (typeof navigator === 'undefined' || !navigator.gpu) {\n"
    "            // SSO-25: WebGL2 on touch screens; ?gpu=webgl or ?gpu=webgpu picks one\n            var sso25Gpu = new URLSearchParams(location.search).get('gpu');\n            if ((sso25Gpu === 'webgl' || (sso25Touch && sso25Gpu !== 'webgpu')) && document.createElement('canvas').getContext('webgl2')) {\n              startWithoutWebGPU('not used here');\n              return;\n            }\n\n            if (typeof navigator === 'undefined' || !navigator.gpu) {\n")
sso25_web_replace ("          function () { runtimeReady = true; }" "          function () { runtimeReady = true; sso25AfterStart(); }")
# A browser that can't run the organ says so in plain words, with browsers that can, instead of a technical line
# or a page that loads forever: Tor, Mullvad Browser and LibreWolf turn WebGL2 off, and Tor, Mullvad and
# the young engines (Servo, Ladybird) can't give the page the isolation its threads need.
sso25_web_replace ("      function haltStartup(reason) {\n"
    "      var sso25OtherBrowser = ' Please open this page in Firefox, Chrome, Edge or Safari.';\n      function haltStartup(reason) {\n")
sso25_web_replace ("haltStartup('This browser supports neither WebGPU nor WebGL2. Check that hardware acceleration is enabled.');"
    "haltStartup('This browser has no WebGL2, which draws the organ. Some browsers turn it off for privacy (Tor, Mullvad, LibreWolf).' + sso25OtherBrowser);")
sso25_web_replace ("      body.has-error #status { color: var(--danger); }\n"
    "      body.has-error #status { box-sizing: border-box; max-width: min(620px, 100vw); padding: 0 20px; color: var(--danger); text-align: center; text-transform: none; letter-spacing: 0.02em; font-size: 14px; line-height: 1.6; }\n")
sso25_web_replace ("      Module.setStatus('Downloading module');\n"
    "      Module.setStatus('Downloading module');\n\n      // SSO-25: no threads for the page. Without service workers it is known at once; with them, the page\n      // is isolated after mini-coi.js reloads it, within a moment of the first visit.\n      window.setTimeout(function () {\n        if (!runtimeReady && !self.crossOriginIsolated)\n          haltStartup('This browser does not let a page run the threads that make the sound (Tor and Mullvad block them for privacy).' + sso25OtherBrowser);\n      }, typeof Atomics !== 'undefined' && 'serviceWorker' in navigator ? 10000 : 0);\n")
# A browser can take the graphics away from a page (short of memory, or a phone's tab left in the background):
# a notice with a Reload button over the organ, instead of the browser's alert box, which also stopped the page.
sso25_web_replace ("alert('WebGL context lost. You will need to reload the page.'); e.preventDefault();"
    "e.preventDefault(); document.body.classList.add('graphics-lost');")
sso25_web_replace ("      .gesture-hint {\n        left: 50%;"
    "      .lost {\n        position: fixed; z-index: 6; inset: 0; display: none; place-content: center; justify-items: center; gap: 18px; padding: 32px;\n        background: rgb(18 13 8 / 0.94); color: #f3ecdc; font: 400 15px/1.5 var(--sans); text-align: center;\n      }\n      .lost b { font-size: 19px; color: #fff; }\n      .lost button { padding: 10px 18px; border: 1px solid #6e5a39; border-radius: 4px; color: #e8dcc0; font: 500 13px/1.2 var(--sans); }\n      body.graphics-lost .lost { display: grid; }\n      .gesture-hint {\n        left: 50%;")
sso25_web_replace ("    <div class=\"gesture-hint\" role=\"status\">"
    "    <div class=\"lost\" role=\"alertdialog\" aria-label=\"The organ is no longer drawn\">\n      <b>The browser stopped drawing the organ</b>\n      <p>It took the graphics memory away from this page. Reload the page to go on playing.</p>\n      <button type=\"button\" onclick=\"location.reload()\">Reload</button>\n    </div>\n    <div class=\"gesture-hint\" role=\"status\">")
set (sso25_web_shell "${CMAKE_BINARY_DIR}/sso25_web_shell.html")
file (WRITE "${sso25_web_shell}" "${sso25_shell}")
