// The windows a test DAW puts the plugin's window in, and its mouse, the same calls on each system:
// X11 on Linux, Win32 on Windows, Cocoa on the Mac (tests/host_window_mac.mm). Used by the generated
// hosts (Vst3Zoo, ClapZoo) and by the two minimal hosts (Vst3Host, ClapHost).
// Sizes and places are in the system's own window units (points on the Mac), y downwards from the top.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>
#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
using HostWin = HWND;
#elif defined(__APPLE__)
using HostWin = void*;   // the NSView the plugin's own view goes into
#else
 #include <X11/Xlib.h>
using HostWin = Window;
#endif

struct Sz { int w = 0, h = 0, x = 0, y = 0; };   // x, y: where the plugin window sits in the host's
inline bool closeTo (int a, int b) { return std::abs (a - b) <= 2; }

#if defined(__APPLE__)
bool haveScreen();
void pumpWindows();                                      // hands out the events that are waiting
HostWin makeHostWin (uint32_t w, uint32_t h);            // a window with nothing in it, shown
void destroyHostWin (HostWin);
void resizeHostWin (HostWin, uint32_t w, uint32_t h);
Sz hostSize (HostWin);
Sz childSize (HostWin);                                  // the plugin's window (or view) in it, 0 x 0 if none is shown
std::pair<int, int> screenPos (HostWin);                 // where its top left corner is on the screen
Sz screenSize();
void focusHost (HostWin); void focusPlugin (HostWin);    // which of the two has the keyboard
bool mouseCan();                                         // may this program move the mouse?
void mouseTo (int x, int y, bool dragging); void mouseButton (int x, int y, bool down, int button = 1);   // 1 left, 3 right
// a window as a DAW lays it out: at a place on the screen, the plugin's area under a toolbar, moved or taken to another window
HostWin dawTop (int x, int y, int w, int h);
HostWin dawArea (HostWin top, int x, int y, int w, int h);
void dawMoveTop (HostWin top, int x, int y); void dawMoveArea (HostWin area, int x, int y); void dawAreaInto (HostWin area, HostWin top, int x, int y);
double panelSpread (HostWin, const char* picture = nullptr);   // brightness spread of the emptiest quarter of the window on screen; ~0 = blank, -1 = no picture
double memoryMB();
bool enterBundle (const char* binaryInBundle, void* lib, bool enter);   // VST3: bundleEntry / bundleExit
#elif defined(_WIN32)
inline bool haveScreen() { return true; }
inline void pumpWindows() { MSG m; while (PeekMessageA (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageA (&m); } }
inline HostWin makeHostWin (uint32_t w, uint32_t h)
{
    static bool registered = false;
    // a DAW's plugin window may be larger than the screen (Windows otherwise caps it at the screen size)
    WNDCLASSA wc {}; wc.hInstance = GetModuleHandleA (nullptr); wc.lpszClassName = "ClapZooResize";
    wc.lpfnWndProc = [] (HWND x, UINT m, WPARAM wp, LPARAM lp) -> LRESULT
    {
        if (m == WM_GETMINMAXINFO) { auto* mm = (MINMAXINFO*) lp; mm->ptMaxTrackSize = { 30000, 30000 }; mm->ptMaxSize = { 30000, 30000 }; return 0; }
        return DefWindowProcA (x, m, wp, lp);
    };
    if (! registered) { RegisterClassA (&wc); registered = true; }
    RECT r { 0, 0, (LONG) w, (LONG) h }; AdjustWindowRect (&r, WS_OVERLAPPEDWINDOW, FALSE);
    return CreateWindowA ("ClapZooResize", "host", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
}
inline void destroyHostWin (HostWin x) { DestroyWindow (x); }
inline void resizeHostWin (HostWin x, uint32_t w, uint32_t h)
{ RECT r { 0, 0, (LONG) w, (LONG) h }; AdjustWindowRect (&r, WS_OVERLAPPEDWINDOW, FALSE); SetWindowPos (x, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER); }
inline Sz hostSize (HostWin x) { RECT r {}; GetClientRect (x, &r); return { (int) (r.right - r.left), (int) (r.bottom - r.top) }; }
inline Sz childSize (HostWin x)
{
    Sz s;
    for (HWND c = GetWindow (x, GW_CHILD); c; c = GetWindow (c, GW_HWNDNEXT))
        if (IsWindowVisible (c))
        {
            RECT r {}; GetClientRect (c, &r);
            RECT wr {}; GetWindowRect (c, &wr); POINT at { wr.left, wr.top }; ScreenToClient (x, &at);
            s = { (int) (r.right - r.left), (int) (r.bottom - r.top), (int) at.x, (int) at.y };
        }
    return s;
}
#else
 #include <X11/Xutil.h>
inline Display* dpy() { static Display* d = XOpenDisplay (nullptr); return d; }
inline bool haveScreen() { return dpy() != nullptr; }
inline void pumpWindows() { if (dpy()) while (XPending (dpy())) { XEvent e; XNextEvent (dpy(), &e); } }
inline HostWin makeHostWin (uint32_t w, uint32_t h) { Window x = XCreateSimpleWindow (dpy(), DefaultRootWindow (dpy()), 0, 0, std::max (1u, w), std::max (1u, h), 0, 0, 0); XMapWindow (dpy(), x); XSync (dpy(), False); return x; }
inline void destroyHostWin (HostWin x) { XDestroyWindow (dpy(), x); XSync (dpy(), False); }
inline void resizeHostWin (HostWin x, uint32_t w, uint32_t h) { XResizeWindow (dpy(), x, std::max (1u, w), std::max (1u, h)); XSync (dpy(), False); }
inline Sz hostSize (HostWin x) { XWindowAttributes at {}; XGetWindowAttributes (dpy(), x, &at); return { at.width, at.height }; }
inline Sz childSize (HostWin x)
{
    Window root, parent, *kids = nullptr; unsigned n = 0; Sz s;
    XQueryTree (dpy(), x, &root, &parent, &kids, &n);
    for (unsigned i = 0; i < n; ++i) { XWindowAttributes at {}; XGetWindowAttributes (dpy(), kids[i], &at); if (at.map_state == IsViewable) s = { at.width, at.height, at.x, at.y }; }
    if (kids) XFree (kids);
    return s;
}
inline std::pair<int, int> screenPos (HostWin x) { int rx = 0, ry = 0; Window c; XTranslateCoordinates (dpy(), x, DefaultRootWindow (dpy()), 0, 0, &rx, &ry, &c); return { rx, ry }; }
inline Sz screenSize() { return { DisplayWidth (dpy(), DefaultScreen (dpy())), DisplayHeight (dpy(), DefaultScreen (dpy())) }; }
inline void focusHost (HostWin x) { XSetInputFocus (dpy(), x, RevertToPointerRoot, CurrentTime); XSync (dpy(), False); }
inline Window pluginWindow (HostWin x)   // hosts pass the keyboard on to the plugin's own window
{ Window root, parent, *kids = nullptr, p = None; unsigned n = 0; if (XQueryTree (dpy(), x, &root, &parent, &kids, &n) && n > 0) p = kids[n - 1]; if (kids) XFree (kids); return p; }
inline void focusPlugin (HostWin x) { if (Window p = pluginWindow (x); p != None) focusHost (p); }
inline HostWin dawTop (int x, int y, int w, int h)
{
    Window t = XCreateSimpleWindow (dpy(), DefaultRootWindow (dpy()), x, y, (unsigned) w, (unsigned) h, 0, 0, 0x404040);
    XSizeHints hints {}; hints.flags = USPosition | PPosition; hints.x = x; hints.y = y; XSetWMNormalHints (dpy(), t, &hints);
    XStoreName (dpy(), t, "DAW"); XMapWindow (dpy(), t); XSync (dpy(), False); return t;
}
inline HostWin dawArea (HostWin top, int x, int y, int w, int h)
{ Window a = XCreateSimpleWindow (dpy(), top, x, y, (unsigned) w, (unsigned) h, 0, 0, 0xd3d3d3); XMapWindow (dpy(), a); XSync (dpy(), False); return a; }
inline void dawMoveTop (HostWin top, int x, int y) { XMoveWindow (dpy(), top, x, y); XSync (dpy(), False); }
inline void dawMoveArea (HostWin area, int x, int y) { XMoveWindow (dpy(), area, x, y); XSync (dpy(), False); }
inline void dawAreaInto (HostWin area, HostWin top, int x, int y) { XReparentWindow (dpy(), area, top, x, y); XSync (dpy(), False); }
 #ifdef SSO25_TEST_MOUSE   // needs XTest
  #include <X11/extensions/XTest.h>
inline bool mouseCan() { int ev, er, maj, mnr; return XTestQueryExtension (dpy(), &ev, &er, &maj, &mnr); }
inline void mouseTo (int x, int y, bool) { XTestFakeMotionEvent (dpy(), -1, x, y, 0); XSync (dpy(), False); }
inline void mouseButton (int, int, bool down, int button = 1) { XTestFakeButtonEvent (dpy(), (unsigned) button, down ? True : False, 0); XSync (dpy(), False); }
 #endif
#endif

// a host window for as long as this lives
struct Win
{
    HostWin w {};
    Win (int wd, int ht) : w (makeHostWin ((uint32_t) std::max (1, wd), (uint32_t) std::max (1, ht))) {}
    ~Win() { destroyHostWin (w); }
    Win (const Win&) = delete; Win& operator= (const Win&) = delete;
};

// The program file of a plugin: the plugin itself, or the binary inside its bundle (a folder, on the Mac)
inline std::string moduleFile (const std::string& path)
{
    std::error_code ec;
    if (! std::filesystem::is_directory (path, ec)) return path;
    for (auto& f : std::filesystem::directory_iterator (std::filesystem::path (path) / "Contents" / "MacOS", ec)) return f.path().string();
    return path;
}
