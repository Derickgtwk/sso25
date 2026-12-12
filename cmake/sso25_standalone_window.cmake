# SSO-25: the Standalone window got smaller each time it was opened again (Windows; found by the
# Windows environment test, 2026-12-12: 760x537, 721x511, 682x485, ... until its minimum).
# YUP saves the window's place as its content area (getScreenBounds) but put it back with
# setBounds, which takes the outer frame (title bar and borders included) and takes the borders
# off again. It is now put back as what was saved: the content area's size and top left corner.
sso25_patch ("${sso25_yup_src}/modules/yup_audio_plugin_client/standalone/yup_audio_plugin_client_Standalone.cpp" "SSO25_STANDALONE_BOUNDS"
    "        if (isVisibleOnAnyScreen (state.windowBounds))\n            window->setBounds (state.windowBounds->to<float>());\n"
    "        if (isVisibleOnAnyScreen (state.windowBounds))\n        {\n            // SSO25_STANDALONE_BOUNDS: the saved bounds are the content area, setBounds would take them as the outer frame\n            window->setSize (state.windowBounds->getSize().to<float>());\n            window->setTopLeft (state.windowBounds->getTopLeft().to<float>());\n        }\n")

# SSO-25: on the Mac the Standalone did not quit from Cmd-Q, the Dock's Quit, a quit Apple event or
# log out / shut down (found by the macOS environment test, 2026-12-12: the quit event was answered
# "User canceled" and the app kept running). SDL turns those into SDL_EVENT_QUIT, which YUP only
# logged; the Standalone now quits as when its window is closed (state saved).
sso25_patch ("${sso25_yup_src}/modules/yup_gui/native/yup_Initialisation_sdl.cpp" "SSO25_MAC_QUIT"
    "    auto desktop = static_cast<Desktop*> (userdata);\n"
    "    auto desktop = static_cast<Desktop*> (userdata);\n\n#if YUP_MAC\n    // SSO25_MAC_QUIT: Cmd-Q, the Dock's Quit and log out reach SDL as SDL_EVENT_QUIT\n    if (event->type == SDL_EVENT_QUIT && YUPApplicationBase::isStandaloneApp())\n    {\n        if (auto* app = YUPApplicationBase::getInstance())\n            app->systemRequestedQuit();\n\n        return true;\n    }\n#endif\n")
