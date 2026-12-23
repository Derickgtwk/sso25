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

set (sso25_sdlw "${sso25_yup_src}/modules/yup_gui/native/yup_Windowing_sdl.cpp")

sso25_patch ("${sso25_sdlw}" "SSO25_NO_GRAPHICS"
    # helpers: the message, and the X error scope
    "SDLComponentNative::SDLComponentNative (Component& component,"
    "// SSO25_NO_GRAPHICS\nnamespace\n{\n// Tells once why the window cannot draw; the Standalone app then quits (it showed nothing and kept running)\nvoid sso25ReportNoGraphics (const char* what)\n{\n    const String details = String (what) + \" (\" + String (SDL_GetError()) + \")\";\n    std::fprintf (stderr, \"SSO-25: %s\\n\", details.toRawUTF8());\n\n    static std::atomic_bool told { false };\n    if (told.exchange (true))\n        return;\n\n#if YUP_LINUX\n    const String advice = \"SSO-25 needs OpenGL 4.2 or newer.\\nInstall or update the graphics driver (Mesa, or your GPU maker's driver).\\nOn a remote desktop, use one that offers OpenGL (GLX).\";\n#elif YUP_WINDOWS\n    const String advice = SystemStats::getOperatingSystemType() < SystemStats::Windows8_0\n                            ? \"On Windows 7, install Service Pack 1 and two free updates from Microsoft: KB4019990 (shader compiler) and KB2670838 (platform update).\"\n                            : \"Install or update the graphics driver.\";\n#else\n    const String advice = \"Install or update the graphics driver.\";\n#endif\n    const String message = \"SSO-25 cannot draw its window on this computer:\\n\" + details + \".\\n\\n\" + advice;\n    SDL_ShowSimpleMessageBox (SDL_MESSAGEBOX_ERROR, \"SSO-25\", message.toRawUTF8(), nullptr);\n\n    if (YUPApplicationBase::isStandaloneApp())\n        YUPApplicationBase::quit();\n}\n\n#if YUP_LINUX\nint sso25IgnoreXError (::Display*, XErrorEvent*) { return 0; }\n#endif\n\n// While the window and its GL context are made, an X error (a GL context the X server refuses) must\n// not reach Xlib's default handler, which ends the process\nstruct Sso25XErrorScope\n{\n#if YUP_LINUX\n    XErrorHandler previous = XSetErrorHandler (sso25IgnoreXError);\n    bool active = true;\n\n    void release (SDL_Window* window)\n    {\n        if (! active)\n            return;\n        active = false;\n        if (window != nullptr)\n            if (auto* display = (::Display*) SDL_GetPointerProperty (SDL_GetWindowProperties (window), SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr))\n                XSync (display, False); // errors still on their way arrive now, while ignored\n        XSetErrorHandler (previous);\n    }\n\n    ~Sso25XErrorScope() { release (nullptr); }\n#else\n    void release (SDL_Window*) {}\n#endif\n};\n\n// The OpenGL minor version that worked last (4.x), so later windows (menus) ask for it first\nstd::atomic_int sso25GlMinor { 5 };\n} // namespace\n\nSDLComponentNative::SDLComponentNative (Component& component,"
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
sso25_patch ("${sso25_yup_src}/modules/yup_gui/native/yup_Initialisation_sdl.cpp" "SSO25_NO_DISPLAY"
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
