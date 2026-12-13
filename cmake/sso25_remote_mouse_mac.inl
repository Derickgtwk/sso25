// SSO-25 (included into YUP's yup_WindowingUtilities_sdl.cpp, inside namespace yup, by
// cmake/sso25_remote_mouse.cmake, SSO25_REMOTE_MOUSE): clicks for a plugin shown remotely.
//
// Logic and GarageBand on Apple silicon load Audio Units in Apple's hosting service
// (AUHostingService), a separate process, and show the plugin's view in their own window
// remotely. On macOS 26 the mouse events the hosting service hands to the plugin's panel window
// carry no position (locationInWindow -1, -1), and SDL drops a click outside the window: the
// panel drew and followed the DAW but ignored every click (issue #90, Logic 12; reproduced by
// tests/mac_au_gui_click.mm, out-of-process-logic, on macOS 26 only).
//
// A mouse event whose position is outside the panel while the pointer itself is over the panel
// gets the pointer's position instead (SDL already reads the pointer the same way for moves on
// macOS 26). A drag that really leaves the window keeps its own position.

namespace sso25_remote_mouse
{
static bool isPositionedMouseEvent (NSEventType type)
{
    switch (type)
    {
        case NSEventTypeLeftMouseDown: case NSEventTypeLeftMouseUp: case NSEventTypeLeftMouseDragged:
        case NSEventTypeRightMouseDown: case NSEventTypeRightMouseUp: case NSEventTypeRightMouseDragged:
        case NSEventTypeOtherMouseDown: case NSEventTypeOtherMouseUp: case NSEventTypeOtherMouseDragged:
        case NSEventTypeMouseMoved:
            return true;
        default:
            return false;
    }
}

static bool isButtonEvent (NSEventType type)
{
    switch (type)
    {
        case NSEventTypeLeftMouseDown: case NSEventTypeLeftMouseUp:
        case NSEventTypeRightMouseDown: case NSEventTypeRightMouseUp:
        case NSEventTypeOtherMouseDown: case NSEventTypeOtherMouseUp:
            return true;
        default:
            return false;
    }
}

static NSEvent* withPointerPosition (NSWindow* window, NSEvent* event)
{
    const NSEventType type = [event type];
    if (window == nil || ! isPositionedMouseEvent (type))
        return event;

    const NSRect content = [[window contentView] frame];
    if (NSPointInRect ([event locationInWindow], content))
        return event;

    const NSPoint pointer = [window convertPointFromScreen:[NSEvent mouseLocation]];
    if (! NSPointInRect (pointer, content))
        return event;   // a drag outside the window: its own position is right

    NSEvent* fixed = [NSEvent mouseEventWithType:type
                                        location:pointer
                                   modifierFlags:[event modifierFlags]
                                       timestamp:[event timestamp]
                                    windowNumber:[window windowNumber]
                                         context:nil
                                     eventNumber:0
                                      clickCount:(isButtonEvent (type) ? [event clickCount] : 0)
                                        pressure:(type == NSEventTypeMouseMoved ? 0.0f : [event pressure])];
    return fixed != nil ? fixed : event;
}
} // namespace sso25_remote_mouse
