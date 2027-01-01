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

# The window got smaller at every opening and closing of the on-screen keyboard (from 960 to 731 points wide after ten),
# and, on a slow computer, of the Symphonizer plate, which presets move too: after 15 minutes of changing presets on
# a Mac it was 288 points wide (found by the long Mac test, 2026-12-24). The system was told to keep the proportions
# that the window has at 100 %, top bar and keyboard included, but those two keep their heights at every size: below
# 100 % a window of the right size was always "too tall", and lost what was over. The proportions are now those
# of the size asked for, and the room for the panel is counted with the bars at their real heights.
# On Windows and the Mac the new proportions also changed the window at once, before its new size was asked for, and the
# panel had already shrunk with it when it was (found by the Windows test, 2026-12-24): the size now goes first.
# (tests/standalone_window_size.sh)
sso25_patch ("${sso25_standalone_content}" "SSO25_WINDOW_RATIO"
    "        const auto editorSize = editor->getPreferredAspectRatioSize();\n        const auto height = editorSize.getHeight() + (toolbarVisible ? toolbarHeight : 0) + (isKeyboardVisible() ? keyboardHeight : 0);\n\n        if (editorSize.getWidth() <= 0 || height <= 0)\n            return std::nullopt;\n\n        return static_cast<float> (editorSize.getWidth()) / static_cast<float> (height);\n    }\n"
    "        const auto size = getPreferredSize(); // SSO25_WINDOW_RATIO\n\n        if (size.getWidth() <= 0 || size.getHeight() <= 0)\n            return std::nullopt;\n\n        return static_cast<float> (size.getWidth()) / static_cast<float> (size.getHeight());\n    }\n\n    /** The largest size inside another one in which the editor keeps its aspect ratio: the toolbar and the\n        keyboard keep their heights at every scale. */\n    Size<float> getFittedSize (Size<float> available) const // SSO25_WINDOW_RATIO\n    {\n        if (editor == nullptr || ! editor->shouldPreserveAspectRatio())\n            return available;\n\n        const auto editorSize = editor->getPreferredAspectRatioSize().to<float>();\n        const auto bars = static_cast<float> ((toolbarVisible ? toolbarHeight : 0) + (isKeyboardVisible() ? keyboardHeight : 0));\n\n        if (editorSize.getWidth() <= 0.0f || editorSize.getHeight() <= 0.0f || available.getHeight() <= bars)\n            return available;\n\n        const auto scale = jmin (available.getWidth() / editorSize.getWidth(), (available.getHeight() - bars) / editorSize.getHeight());\n        const Size<float> fitted (editorSize.getWidth() * scale, editorSize.getHeight() * scale + bars);\n\n        // A window kept at the ratio is still rounded to whole units, so it is left as is.\n        if (available.getWidth() - fitted.getWidth() < 1.0f && available.getHeight() - fitted.getHeight() < 1.0f)\n            return available;\n\n        return fitted;\n    }\n"
    "        const auto ratio = getPreferredAspectRatio();\n\n        if (! ratio.has_value() || bounds.isEmpty())\n            return bounds;\n\n        const auto width = jmin (bounds.getWidth(), bounds.getHeight() * *ratio);\n        const auto height = jmin (bounds.getHeight(), bounds.getWidth() / *ratio);\n\n        // A window kept at the ratio is still rounded to whole units, so it is left as is.\n        if (bounds.getWidth() - width < 1.0f && bounds.getHeight() - height < 1.0f)\n            return bounds;\n\n        return bounds.withSizeKeepingCenter (width, height).roundToInt().to<float>();\n"
    "        const auto fitted = getFittedSize (bounds.getSize()); // SSO25_WINDOW_RATIO\n\n        if (fitted == bounds.getSize())\n            return bounds;\n\n        return bounds.withSizeKeepingCenter (fitted.getWidth(), fitted.getHeight()).roundToInt().to<float>();\n")
sso25_patch ("${sso25_standalone}" "SSO25_WINDOW_RATIO"
    "            window->setSize (state.windowBounds->getSize().to<float>());\n"
    "            const auto size = content->getFittedSize (state.windowBounds->getSize().to<float>()).roundToInt().to<float>(); // SSO25_WINDOW_RATIO\n            if (content->getPreferredAspectRatio().has_value())\n                window->setWindowAspectRatio (size.getWidth() / jmax (1.0f, size.getHeight()));\n            window->setSize (size);\n"
    "        setWindowAspectRatio (content->getPreferredAspectRatio());\n        setSize (content->getPreferredSize().to<float>());\n"
    "        // SSO25_WINDOW_RATIO: new proportions alone already change the window's size, at once on Windows and the Mac, and\n        // the panel's with it: the size it asked for comes first\n        const auto size = content->getPreferredSize().to<float>();\n        const bool keepsRatio = content->getPreferredAspectRatio().has_value();\n        setWindowAspectRatio (std::nullopt);\n        setSize (size);\n        if (keepsRatio)\n            setWindowAspectRatio (size.getWidth() / jmax (1.0f, size.getHeight()));\n")

# The computer keyboard plays the organ in the app (A W S E D F T G Y H U J K, and the arrows step through the
# presets), but only the panel answers it, and it had it only after a click on the panel, until the next click on the
# top bar or the on-screen keyboard. The panel now has it from the start and keeps it; only the Settings take
# it while they are open. (The on-screen keyboard has letters of its own, an octave away: one set is enough.)
# (tests/standalone_keys_sound.sh)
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

# On Linux the app closed as it opened on a screen large enough for the panel at 125 % (found 2026-12-31): the window is
# born 1 x 1, and had its proportions before its size. Above 2 to 1 the height of a window 1 wide rounds to 0, which the
# X server refuses, and that ends the program. The size goes first here too.
# (the Linux job of .github/workflows/build.yml opens it on two large screens)
sso25_patch ("${sso25_standalone}" "SSO25_SIZE_BEFORE_RATIO"
    "        window->setWindowAspectRatio (content->getPreferredAspectRatio());\n\n        if (isVisibleOnAnyScreen"
    "\n        // SSO25_SIZE_BEFORE_RATIO: the window is still 1 x 1 here\n        if (isVisibleOnAnyScreen"
    "            if (content->getPreferredAspectRatio().has_value())\n                window->setWindowAspectRatio (size.getWidth() / jmax (1.0f, size.getHeight()));\n            window->setSize (size);\n"
    "            window->setSize (size);\n            if (content->getPreferredAspectRatio().has_value())\n                window->setWindowAspectRatio (size.getWidth() / jmax (1.0f, size.getHeight()));\n"
    "        else\n            window->centreWithSize (content->getPreferredSize());\n"
    "        else\n        {\n            window->centreWithSize (content->getPreferredSize());\n            window->setWindowAspectRatio (content->getPreferredAspectRatio());\n        }\n")
