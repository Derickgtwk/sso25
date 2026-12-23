// What the two zoos of generated hosts (Vst3Zoo, ClapZoo) share: how a host is listed, timed, told to fail
// and run in a process of its own, and the Linux windows they put the plugin's window in.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <csignal>
 #include <sys/wait.h>
 #include <unistd.h>
 #include <X11/Xlib.h>
#endif
#include "host_clock.h"

struct HostDef { const char* name; const char* what; std::function<bool()> fn; };

inline double gSecs = 3.0;   // how long each host goes on
inline std::atomic<int> gFailures { 0 };
inline void fail (const char* host, const std::string& why) { ++gFailures; printf ("  FAIL in %s: %s\n", host, why.c_str()); fflush (stdout); }
inline bool timed (std::function<void()> step) { auto t0 = Clock::now(); while (ms (t0, Clock::now()) < gSecs * 1000.0) step(); return true; }

// Every host, each in a process of its own: a crash names its host, and the others still run
inline int runAll (const std::vector<HostDef>& hosts, const char* self0, const char* module)
{
    int failed = 0;
    for (auto& h : hosts)
    {
        const std::string cmd = "\"" + std::string (self0) + "\" \"" + module + "\" " + h.name + " " + std::to_string (gSecs);
        fflush (stdout);
#ifdef _WIN32
        // cmd.exe: the program by its full path, and the whole line in one more pair of quotes
        char self[MAX_PATH] {}; GetModuleFileNameA (nullptr, self, MAX_PATH);
        const std::string line = "\"\"" + std::string (self) + cmd.substr (cmd.find ('"', 1)) + "\"";
        const int st = std::system (line.c_str());
#else
        const int st = std::system (cmd.c_str());
#endif
#ifndef _WIN32
        if (WIFSIGNALED (st) || (WIFEXITED (st) && WEXITSTATUS (st) > 128)) { printf ("FAIL %s: crashed\n", h.name); ++failed; }
        else if (! WIFEXITED (st) || WEXITSTATUS (st) != 0) { if (WEXITSTATUS (st) != 1) printf ("FAIL %s: exit code %d\n", h.name, WEXITSTATUS (st)); ++failed; }
#else
        if (st != 0) { if (st != 1) printf ("FAIL %s: exit code %d (crashed)\n", h.name, st); ++failed; }
#endif
    }
    printf ("zoo: %d hosts, %d failed\n", (int) hosts.size(), failed);
    return failed == 0 ? 0 : 2;
}

#ifndef _WIN32
// ---------------------------------------------------------------------------------- Linux windows

inline Display* dpy() { static Display* d = XOpenDisplay (nullptr); return d; }

struct Win
{
    Window w = 0;
    Win (int wd, int ht) { w = XCreateSimpleWindow (dpy(), DefaultRootWindow (dpy()), 0, 0, (unsigned) std::max (1, wd), (unsigned) std::max (1, ht), 0, 0, 0); XMapWindow (dpy(), w); XSync (dpy(), False); }
    ~Win() { XDestroyWindow (dpy(), w); XSync (dpy(), False); }
};

// A host window that takes over the showing of the windows inside it, as GTK's socket does (Ardour):
// X asks the host to show the plugin's window, and the host answers only when it is back in its own
// event loop. A plugin that waits for its window to be shown, inside the call that opens it, then
// freezes the host for good.
struct SocketWin : public Win
{
    using Win::Win;
    void redirect() { XSelectInput (dpy(), w, SubstructureRedirectMask | SubstructureNotifyMask); XSync (dpy(), False); }
    int asked = 0;
    void answer()
    {
        while (XPending (dpy()))
        {
            XEvent e; XNextEvent (dpy(), &e);
            if (e.type == MapRequest) { ++asked; XMapWindow (dpy(), e.xmaprequest.window); }
            else if (e.type == ConfigureRequest)
            {
                const auto& c = e.xconfigurerequest;
                XWindowChanges ch { c.x, c.y, c.width, c.height, c.border_width, c.above, c.detail };
                XConfigureWindow (dpy(), c.window, (unsigned) c.value_mask, &ch);
            }
        }
        XSync (dpy(), False);
    }
    // the plugin's window inside this one: shown, in the corner, and of the size asked for
    bool childIsRight (unsigned wd, unsigned ht)
    {
        Window root, parent, *kids = nullptr; unsigned n = 0;
        if (! XQueryTree (dpy(), w, &root, &parent, &kids, &n) || n == 0) { printf ("  no window of the plugin inside the host's\n"); return false; }
        XWindowAttributes a {}; XGetWindowAttributes (dpy(), kids[n - 1], &a); XFree (kids);
        printf ("  the plugin's window: %s, at %d,%d, %dx%d (asked %ux%u); the host was asked to show it %d time(s)\n",
                a.map_state == IsViewable ? "shown" : "NOT shown", a.x, a.y, a.width, a.height, wd, ht, asked);
        return a.map_state == IsViewable && a.x == 0 && a.y == 0 && a.width == (int) wd && a.height == (int) ht;
    }
};
// a host that hangs says nothing: end the program instead
struct HangGuard
{
    explicit HangGuard (unsigned seconds) { signal (SIGALRM, [] (int) { const char m[] = "  FAIL the plugin never came back: the host is frozen\n"; (void) ! write (1, m, sizeof (m) - 1); _exit (1); }); alarm (seconds); }
    ~HangGuard() { alarm (0); }
};
#endif
