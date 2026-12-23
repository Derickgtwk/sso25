// SSO-25: what YUP's window code (yup_Windowing_sdl.cpp) is given to work inside DAWs and on computers that
// cannot draw it; included ahead of SDLComponentNative by cmake/sso25_host_fixes.cmake, which has the story of
// the X errors. cmake/sso25_linux_graphics.cmake has the one of the graphics.
namespace
{
#if YUP_LINUX
// Xlib knows one error handler for the whole process, the DAW included, and its own ends the process.

::Display* sso25DisplayOf (SDL_Window* window)
{
    return window != nullptr ? (::Display*) SDL_GetPointerProperty (SDL_GetWindowProperties (window), SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr) : nullptr;
}

std::atomic<::Display*> sso25PluginDisplay { nullptr };
XErrorHandler sso25HostErrorHandler = nullptr;

int sso25X11ErrorFilter (::Display* display, XErrorEvent* error)
{
    // the plugin's own connection: a window of ours whose parent the host destroyed
    if (display == sso25PluginDisplay.load())
        return 0;
    return sso25HostErrorHandler != nullptr ? sso25HostErrorHandler (display, error) : 0;
}

// Once a plugin window is in a DAW's window: from then on, errors on the plugin's connection are let go
void sso25FilterPluginX11Errors (SDL_Window* window)
{
    auto* display = sso25DisplayOf (window);
    if (display == nullptr || sso25PluginDisplay.exchange (display) == display)
        return;
    auto previous = XSetErrorHandler (sso25X11ErrorFilter);
    if (previous != sso25X11ErrorFilter)
        sso25HostErrorHandler = previous;
}

int sso25IgnoreXError (::Display*, XErrorEvent*) { return 0; }
#endif

// Tells once why the window cannot draw; the Standalone app then quits (it showed nothing and kept running)
void sso25ReportNoGraphics (const char* what)
{
    const String details = String (what) + " (" + String (SDL_GetError()) + ")";
    std::fprintf (stderr, "SSO-25: %s\n", details.toRawUTF8());

    static std::atomic_bool told { false };
    if (told.exchange (true))
        return;

#if YUP_LINUX
    const String advice = "SSO-25 needs OpenGL 4.2 or newer.\nInstall or update the graphics driver (Mesa, or your GPU maker's driver).\nOn a remote desktop, use one that offers OpenGL (GLX).";
#elif YUP_WINDOWS
    const String advice = SystemStats::getOperatingSystemType() < SystemStats::Windows8_0
                            ? "On Windows 7, install Service Pack 1 and two free updates from Microsoft: KB4019990 (shader compiler) and KB2670838 (platform update)."
                            : "Install or update the graphics driver.";
#else
    const String advice = "Install or update the graphics driver.";
#endif
    const String message = "SSO-25 cannot draw its window on this computer:\n" + details + ".\n\n" + advice;
    SDL_ShowSimpleMessageBox (SDL_MESSAGEBOX_ERROR, "SSO-25", message.toRawUTF8(), nullptr);

    if (YUPApplicationBase::isStandaloneApp())
        YUPApplicationBase::quit();
}

// While the window and its GL context are made, an X error (a GL context the X server refuses) must
// not reach Xlib's default handler, which ends the process
struct Sso25XErrorScope
{
#if YUP_LINUX
    XErrorHandler previous = XSetErrorHandler (sso25IgnoreXError);
    bool active = true;

    void release (SDL_Window* window)
    {
        if (! active)
            return;
        active = false;
        if (auto* display = sso25DisplayOf (window))
            XSync (display, False); // errors still on their way arrive now, while ignored
        XSetErrorHandler (previous);
    }

    ~Sso25XErrorScope() { release (nullptr); }
#else
    void release (SDL_Window*) {}
#endif
};

// The OpenGL minor version that worked last (4.x), so later windows (menus) ask for it first
std::atomic_int sso25GlMinor { 5 };
} // namespace
