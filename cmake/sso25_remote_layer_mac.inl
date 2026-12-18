// SSO-25 (included into YUP's yup_WindowingUtilities_sdl.cpp, inside namespace yup, by
// cmake/sso25_remote_layer.cmake, SSO25_REMOTE_LAYER): the panel's picture when the DAW shows the
// plugin remotely.
//
// Logic and GarageBand on Apple silicon load Audio Units in Apple's hosting service, a separate
// process, and show the plugin's view in their own window remotely. YUP draws the panel in its own
// window (with a Metal layer), glued over an empty placeholder view in the host view. Out of process
// on macOS 26 that window showed its first picture and then never changed on screen, although the
// panel kept drawing: clicks changed the sound but not the tabs (report after 0.8.4; reproduced by
// tests/mac_au_gui_click.mm, au-draw-out-of-process-*, on macOS 26, and now and then on macOS 15).
//
// In the hosting service the Metal layer goes into the placeholder view instead, which is part of
// the view the DAW shows remotely, and every frame reaches the screen. The panel window stays over
// it, see-through, for the mouse and keyboard.

namespace sso25_remote_layer
{
static bool isHostedRemotely (NSWindow* hostWindow)
{
    if (hostWindow == nil)
        return false;

    if ([NSStringFromClass ([hostWindow class]) hasPrefix:@"NSServiceViewController"])
        return true;

    return [[[NSProcessInfo processInfo] processName] hasPrefix:@"AUHostingService"];
}

static void moveLayerIntoHostView (NSView* placeholder, NSWindow* panelWindow, NSWindow* hostWindow)
{
    if (placeholder == nil || panelWindow == nil || ! isHostedRemotely (hostWindow))
        return;

    if ([[placeholder layer] isKindOfClass:[CAMetalLayer class]])
        return; // already there

    NSView* content = [panelWindow contentView];
    CALayer* metalLayer = [content layer];

    if (! [metalLayer isKindOfClass:[CAMetalLayer class]])
        return; // not drawing yet (or not with Metal): the next glue tries again

    [content setLayer:[CALayer layer]];

    [placeholder setWantsLayer:YES];
    [placeholder setLayer:metalLayer];

    [panelWindow setOpaque:NO];
    [panelWindow setBackgroundColor:[NSColor clearColor]];
    [panelWindow setIgnoresMouseEvents:NO]; // see-through, but still the window that takes the clicks
}
} // namespace sso25_remote_layer

