// Sends WM_DELETE_WINDOW to a window, as its close button does (tests/standalone_stress.sh).
//   sendclose <window id>
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main (int c, char** v) { Display* d = XOpenDisplay (NULL); Window w = strtoul (v[1], 0, 0);
 Atom proto = XInternAtom (d, "WM_PROTOCOLS", False), del = XInternAtom (d, "WM_DELETE_WINDOW", False);
 Atom* p; int n = 0; if (XGetWMProtocols (d, w, &p, &n)) for (int i = 0; i < n; ++i) printf ("proto %s\n", XGetAtomName (d, p[i]));
 XEvent e; memset (&e, 0, sizeof e); e.xclient.type = ClientMessage; e.xclient.window = w; e.xclient.message_type = proto; e.xclient.format = 32; e.xclient.data.l[0] = del; e.xclient.data.l[1] = CurrentTime;
 XSendEvent (d, w, False, NoEventMask, &e); XFlush (d); XCloseDisplay (d); return 0; }
