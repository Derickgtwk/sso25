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

// The DAW's own keys (the space bar plays) with the pointer over the panel: X11 gives a key to the window under the
// pointer, the panel, although the DAW has the keyboard. One that nothing in the panel uses goes on to the window of the
// DAW that X11 would have given it to without the panel (ClapZoo gui-daw-keys).
constexpr int sso25KeyDown = 2, sso25KeyUp = 3;   // X11's KeyPress and KeyRelease: YUP takes those names away

void sso25KeyToTheDaw (const XKeyEvent& key)
{
    if (key.display == nullptr || key.send_event)   // sent by a program, the DAW: it has seen this one, giving it back could go on for ever
        return;

    const long mask = key.type == sso25KeyDown ? KeyPressMask : KeyReleaseMask;
    ::Window keyboard = 0;
    int revertTo = 0;
    XGetInputFocus (key.display, &keyboard, &revertTo);

    for (auto at = key.window;;)
    {
        ::Window root = 0, parent = 0, *children = nullptr;
        unsigned int count = 0;
        if (XQueryTree (key.display, at, &root, &parent, &children, &count) == 0)
            return;
        if (children != nullptr)
            XFree (children);
        if (parent == 0 || parent == root)
            return;

        at = parent;
        XWindowAttributes window {};
        if (XGetWindowAttributes (key.display, at, &window) != 0 && (window.all_event_masks & mask) != 0)
        {
            XEvent on {};
            on.xkey = key;
            on.xkey.window = at;
            XTranslateCoordinates (key.display, key.window, at, key.x, key.y, &on.xkey.x, &on.xkey.y, &on.xkey.subwindow);
            XSendEvent (key.display, at, False, mask, &on);
            XFlush (key.display);
            return;
        }
        if (at == keyboard)   // X11 goes no further up either
            return;
    }
}

XKeyEvent sso25Keys[2][256] {};                      // the last release and the last press of each key, until the panel has had it
bool sso25KeyPressed[256] {}, sso25KeyKept[256] {};   // pressed while the panel had the keyboard; and used there

// SDL shows each event here before it reads it
bool sso25SeeX11Event (void*, XEvent* event)
{
    if (event->type == sso25KeyDown || event->type == sso25KeyUp)
    {
        const bool down = event->type == sso25KeyDown, ours = SDL_GetKeyboardFocus() != nullptr;
        const auto code = event->xkey.keycode & 255;
        if (ours && (down || sso25KeyPressed[code]))
            sso25Keys[down ? 1 : 0][code] = event->xkey;
        else
            sso25KeyToTheDaw (event->xkey);   // the DAW has the keyboard and YUP lets such a key fall; or it was pressed there
        sso25KeyPressed[code] = down && ours;
    }
    return true;
}

// The panel had the keyboard and has had this key
void sso25KeyDone (const SDL_KeyboardEvent& event, bool used)
{
    const auto code = event.raw & 255;
    const auto key = std::exchange (sso25Keys[event.down ? 1 : 0][code], XKeyEvent {});
    if (event.down)
        sso25KeyKept[code] = used;
    if (! sso25KeyKept[code])
        sso25KeyToTheDaw (key);
}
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
                            ? "On Windows 7, install Service Pack 1, the free platform update from Microsoft (KB2670838) and the graphics driver."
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
