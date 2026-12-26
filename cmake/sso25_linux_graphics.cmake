# SSO-25: a window that cannot draw, on computers whose graphics are missing, old or broken
# (found by testing the Linux Standalone across distributions and graphics setups, 2026-12-12).
# Included by sso25_yup_patches.cmake after sso25_host_fixes.cmake (it patches the same file).
#
# Before, on Linux:
#  - OpenGL older than 4.5 (Intel Ivy Bridge, VirtualBox/VMware/QEMU virtual GPUs, older drivers):
#    YUP asked for an OpenGL 4.5 context only, did not get one, and the window stayed black. rive
#    draws with 4.2 (it refuses anything older), so 4.4, 4.3 and 4.2 are now tried in turn.
#  - No usable OpenGL at all (no libGL, an X server without GLX such as many VNC/remote desktops, a
#    graphics driver too old for 4.2): the window never appeared and the app kept running unseen.
#  - A broken driver install (Mesa without its DRI driver, ssh -X): the X server refused the GL
#    context SDL tried while loading OpenGL, and Xlib's default error handler ended the process
#    (inside a DAW: the DAW). X errors are now ignored while the window and its GL context are made.
#  - No graphical session at all (DISPLAY unset, Wayland without Xwayland, libXext missing): YUP
#    went on without a theme and the app crashed on its first button.
# Now SSO-25 says once why it cannot draw (on the terminal and in a message box) and the Standalone
# quits; inside a DAW the plugin window stays empty and the DAW keeps running.


sso25_patch ("${sso25_sdlw}" "SSO25_NO_GRAPHICS"
    # (the message and the X error scope: cmake/sso25_window_helpers.inl)
    "    // Create the window, renderer and parent it\n"
    "    // Create the window, renderer and parent it\n    Sso25XErrorScope sso25XErrors; // SSO25_NO_GRAPHICS\n"
    "            YUP_MODULE_DBG (GUI_WINDOWING, \"SDL: unable to create heavyweight window: \" << SDL_GetError());\n"
    "            YUP_MODULE_DBG (GUI_WINDOWING, \"SDL: unable to create heavyweight window: \" << SDL_GetError());\n            sso25XErrors.release (nullptr);\n            sso25ReportNoGraphics (\"no window could be made\");\n"
    # rive draws with OpenGL 4.2 or newer; YUP asked for 4.5 only
    "        windowContext = SDL_GL_CreateContext (window);\n        if (windowContext == nullptr)\n        {\n            YUP_MODULE_DBG (GUI_WINDOWING, \"SDL: unable to create GL context: \" << SDL_GetError());\n"
    "        if (currentGraphicsApi == GpuPlatform::OpenGL && sso25GlMinor.load() < YUP_RIVE_OPENGL_MINOR)\n            SDL_GL_SetAttribute (SDL_GL_CONTEXT_MINOR_VERSION, sso25GlMinor.load());\n\n        windowContext = SDL_GL_CreateContext (window);\n\n        // SSO25_NO_GRAPHICS: older drivers and virtual GPUs offer 4.2 to 4.4\n        if (windowContext == nullptr && currentGraphicsApi == GpuPlatform::OpenGL && YUP_RIVE_OPENGL_MAJOR == 4)\n        {\n            for (int minor = jmin (sso25GlMinor.load(), YUP_RIVE_OPENGL_MINOR) - 1; minor >= 2 && windowContext == nullptr; --minor)\n            {\n                SDL_GL_SetAttribute (SDL_GL_CONTEXT_MAJOR_VERSION, 4);\n                SDL_GL_SetAttribute (SDL_GL_CONTEXT_MINOR_VERSION, minor);\n                if ((windowContext = SDL_GL_CreateContext (window)) != nullptr)\n                {\n                    sso25GlMinor = minor;\n                    std::fprintf (stderr, \"SSO-25: OpenGL 4.%d\\n\", minor);\n                }\n            }\n        }\n\n        if (windowContext == nullptr)\n        {\n            YUP_MODULE_DBG (GUI_WINDOWING, \"SDL: unable to create GL context: \" << SDL_GetError());\n            sso25XErrors.release (window);\n            sso25ReportNoGraphics (\"no OpenGL 4.2 context\");\n"
    "    // Create the rendering context\n    GraphicsContext::Options graphicsOptions;"
    "    sso25XErrors.release (window); // SSO25_NO_GRAPHICS\n\n    // Create the rendering context\n    GraphicsContext::Options graphicsOptions;"
    "        YUP_MODULE_DBG (GUI_WINDOWING, \"SDL: unable to create YUP GraphicsContext\");\n"
    "        YUP_MODULE_DBG (GUI_WINDOWING, \"SDL: unable to create YUP GraphicsContext\");\n        sso25ReportNoGraphics (\"the renderer could not start\");\n")

# No graphical session (DISPLAY unset, no Xwayland, libXext missing): SDL could not start its video,
# YUP set no theme and went on, and the Standalone crashed on its first button (a null theme).
sso25_patch ("${sso25_gui}/native/yup_Initialisation_sdl.cpp" "SSO25_NO_DISPLAY"
    "            YUP_MODULE_DBG (GUI_WINDOWING, \"SDL: error initialising SDL: \" << SDL_GetError());\n\n            jassertfalse;\n            YUPApplicationBase::quit();\n"
    "            YUP_MODULE_DBG (GUI_WINDOWING, \"SDL: error initialising SDL: \" << SDL_GetError());\n\n            // SSO25_NO_DISPLAY: say why, and keep a theme so that components made anyway do not crash\n            std::fprintf (stderr, \"SSO-25: no window can be opened (%s). Is a graphical session running (DISPLAY / WAYLAND_DISPLAY)?\\n\", SDL_GetError());\n            ApplicationTheme::setGlobalTheme (createDefaultApplicationTheme());\n            YUPApplicationBase::quit();\n")

# SDL's own X11 message box (the one above) called libXrandr unchecked and crashed where libXrandr is
# not installed (SDL's windows do check). Called from CMakeLists.txt once SDL is fetched.
function (sso25_patch_sdl_graphics)
    if (NOT UNIX OR APPLE)
        return()
    endif()
    sso25_patch ("${CMAKE_BINARY_DIR}/externals/SDL3/src/video/x11/SDL_x11toolkit.c" "SSO25_TOOLKIT_XRANDR"
        "    window->xrandr = X11_XRRQueryExtension(window->display, &xrandr_event_base, &xrandr_error_base);"
        "    window->xrandr = SDL_X11_HAVE_XRANDR && X11_XRRQueryExtension(window->display, &xrandr_event_base, &xrandr_error_base); // SSO25_TOOLKIT_XRANDR")
endfunction()

# The window stayed blank in a DAW until something on the panel changed (the JUCE host test, 2026-12-26;
# before the console lost its display, the display's blinking cursor redrew it and hid this). With Mesa
# the first picture after the drawing surface is made or resized can be lost: it is in rive's own
# texture, but its copy to the window leaves the window empty, with no OpenGL error. The copy is made
# again by one more frame, which repaints a single point.
sso25_patch ("${sso25_gui}/native/yup_Windowing_sdl.h" "SSO25_FIRST_PICTURE"
    "    bool firstDisplay = true;\n"
    "    bool firstDisplay = true;\n    bool sso25ShowAgain = false; // SSO25_FIRST_PICTURE: the surface is new, its first picture may be lost\n")
sso25_patch ("${sso25_sdlw}" "SSO25_FIRST_PICTURE"
    "            currentContentWidth = contentWidth;\n            currentContentHeight = contentHeight;\n"
    "            currentContentWidth = contentWidth;\n            currentContentHeight = contentHeight;\n            sso25ShowAgain = true; // SSO25_FIRST_PICTURE\n"
    "                SDL_GL_SwapWindow (window);\n"
    "                SDL_GL_SwapWindow (window);\n\n                if (std::exchange (sso25ShowAgain, false))\n                    repaint (Rectangle<float> (0.0f, 0.0f, 1.0f, 1.0f));\n")
