# SSO-25: the Standalone window got smaller each time it was opened again (Windows; found by the
# Windows environment test, 2026-12-12: 760x537, 721x511, 682x485, ... until its minimum).
# YUP saves the window's place as its content area (getScreenBounds) but put it back with
# setBounds, which takes the outer frame (title bar and borders included) and takes the borders
# off again. It is now put back as what was saved: the content area's size and top left corner.
sso25_patch ("${sso25_standalone}" "SSO25_STANDALONE_BOUNDS"
    "        if (isVisibleOnAnyScreen (state.windowBounds))\n            window->setBounds (state.windowBounds->to<float>());\n"
    "        if (isVisibleOnAnyScreen (state.windowBounds))\n        {\n            // SSO25_STANDALONE_BOUNDS: the saved bounds are the content area, setBounds would take them as the outer frame\n            window->setSize (state.windowBounds->getSize().to<float>());\n            window->setTopLeft (state.windowBounds->getTopLeft().to<float>());\n        }\n")

# The first window on a small screen (a 1366 x 768 laptop, or 1920 x 1080 at 150%; found by the Windows
# environment test, 2026-12-23): it opened with its title bar above the top of the screen, where the mouse
# cannot take it. Three causes:
# SDL gives the frame's borders as top, left, bottom, right; YUP read them as left, top, right, bottom, so
# the title bar's height went to the side;
sso25_patch ("${sso25_sdlw}" "SSO25_FRAME_BORDERS"
    "SDL_GetWindowBordersSize (window, &leftMargin, &topMargin, &rightMargin, &bottomMargin);"
    "SDL_GetWindowBordersSize (window, &topMargin, &leftMargin, &bottomMargin, &rightMargin); // SSO25_FRAME_BORDERS")
# a window taller than the screen's free area was centred with both ends outside it: it is now made to fit;
sso25_patch ("${sso25_gui}/windowing/yup_DocumentWindow.cpp" "SSO25_FIT_SCREEN"
    "        auto bounds = screen->workArea.centeredRectangleWithSize (size);\n"
    "        // SSO25_FIT_SCREEN: a window larger than the free area of the screen is made smaller, in proportion\n        auto fitted = size;\n#if ! YUP_EMSCRIPTEN\n        const auto area = screen->workArea.getSize().to<float>();\n        const float fit = jmin (1.0f, area.getWidth() / jmax (1.0f, (float) size.getWidth()), area.getHeight() / jmax (1.0f, (float) size.getHeight()));\n        if (fit > 0.0f && fit < 1.0f)\n            fitted = { roundToInt (size.getWidth() * fit), roundToInt (size.getHeight() * fit) };\n#endif\n        auto bounds = screen->workArea.centeredRectangleWithSize (fitted);\n")
# and that place was saved: one whose title bar cannot be reached (the content starts less than 20 points below
# the free area's top; a maximized window's starts at 23) is not used again, the window opens as the first time.
# Windows only: elsewhere the system keeps title bars on the screen, and some have none.
sso25_patch ("${sso25_standalone}" "SSO25_TITLE_BAR_REACHABLE"
    "            if (screen != nullptr && screen->workArea.intersects (*bounds))\n                return true;\n"
    "            // SSO25_TITLE_BAR_REACHABLE: seen, and on Windows with its title bar on this screen\n#if YUP_WINDOWS\n            if (screen != nullptr && bounds->getY() < screen->workArea.getY() + 20)\n                continue;\n#endif\n            if (screen != nullptr && screen->workArea.intersects (*bounds))\n                return true;\n")

# The computer keyboard plays the organ in the app (A W S E D F T G Y H U J K, and the arrows step through the
# presets), but only the panel answers it, and it had it only after a click on the panel, until the next click on the
# top bar or the on-screen keyboard. The panel now has it from the start and keeps it; only the Settings take
# it while they are open. (The on-screen keyboard has letters of its own, an octave away: one set is enough.)
# (tests/standalone_keys.sh)
sso25_patch ("${sso25_standalone_content}" "SSO25_COMPUTER_KEYS"
    "        addChildComponent (keyboard);\n"
    "        addChildComponent (keyboard);\n\n        // SSO25_COMPUTER_KEYS: the panel keeps the computer keyboard\n        settingsButton.setWantsKeyboardFocus (false);\n        keyboardButton.setWantsKeyboardFocus (false);\n        keyboard.setWantsKeyboardFocus (false);\n"
    "        overlay.reset();\n\n        if (onSettingsClosed)\n"
    "        overlay.reset();\n\n        if (editor != nullptr)\n            editor->takeKeyboardFocus(); // SSO25_COMPUTER_KEYS\n\n        if (onSettingsClosed)\n")
sso25_patch ("${sso25_standalone}" "SSO25_COMPUTER_KEYS"
    "            mainWindow->toFront (true);\n"
    "            mainWindow->toFront (true);\n\n            if (content != nullptr && content->getEditor() != nullptr)\n                content->getEditor()->takeKeyboardFocus(); // SSO25_COMPUTER_KEYS\n")
# The + of a keyboard that has it on a key of its own (a German one) was no key at all to YUP: Ctrl and + did nothing.
sso25_patch ("${sso25_sdlutil}" "SSO25_PLUS_KEY"
    "    case SDLK_EQUALS:           return { KeyPress::equalKey, modifiers, sc };\n"
    "    case SDLK_EQUALS:           return { KeyPress::equalKey, modifiers, sc };\n    case SDLK_PLUS:             return { KeyPress::equalKey, modifiers, sc }; // SSO25_PLUS_KEY\n")
