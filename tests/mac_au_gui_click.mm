// Clicks on the SSO-25 AU panel the way a user does, in two kinds of AU host window, and checks
// that each click reaches the plugin (the tab under the mouse changes its parameter).
// Report that led to it: Logic 12 shows the panel and it follows the Controls view, but clicks on
// it do nothing (issue #90).
//
//   clang++ -fobjc-arc -std=c++17 tests/mac_au_gui_click.mm -framework Cocoa -framework AudioToolbox \
//       -framework CoreAudioKit -I <folder of clap/clap.h> -o auclick
//   ./auclick <results folder> [SSO-25.clap]        (SSO-25.component installed in ~/Library/Audio/Plug-Ins/Components)
//
// Host windows ("variants"):
//   window  a plain titled window holding the plugin view at its top left
//   logic   like Logic's plugin windows: a floating utility panel, the plugin view under a header
//           bar of host controls, while the host's main window stays the key window
// Clicks ("methods"):
//   cg      real mouse events through the window server (CGEventPost), as a user's mouse
//   ns      events handed to the application's queue (NSApp postEvent), for runners where cg is not
//           allowed (they don't move the real pointer, so they may hit the tab under it instead)
// Then the same windows with the plugin opened through AUAudioUnit, in the host and out of process
// (Apple's hosting service, as Logic and GarageBand on Apple silicon do), with real clicks.
// out-of-process-logic is the case of issue #90: on macOS 26 the clicks reach the panel with no
// position (cmake/sso25_remote_mouse.cmake).
// Prints "RESULT au-click-<variant>-<method> PASS|FAIL <details>" and saves a picture of each.
// With real clicks it also checks that the panel ON SCREEN changes where the tab was clicked
// ("RESULT au-draw-..."): after 0.8.4 a Logic user heard the tabs change while the panel stayed
// the same. The screen around the tab is captured before and after each click and compared, and
// so is each window of Apple's hosting service on its own (what the plugin itself drew).
// And that a right click, and Ctrl with a click, open the tab's menu ("RESULT au-menu-..."): up to 0.8.4 Ctrl did nothing.
// And that the DAW gets the keys the panel does not use, the space bar first ("RESULT au-keys-..."): at first none of them reached it.
// In "logic" the plugin's window sends them on to the program's main window, as Ableton Live does, and that has to stay the DAW's own.
// And that the panel's window has the size of its view when the host gives that size while the window is being made ("RESULT au-size-..."): in
// FL Studio 2026 the panel stood small in the corner of a large black window. A copy of this program called "FL Studio" only checks that
// the panel opens there at its own size, and one called "REAPER" that the space bar reaches a program that takes its keys as REAPER does.
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <CoreAudioKit/CoreAudioKit.h>
#include <clap/clap.h>
#include <dlfcn.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <vector>

static std::string outDir = ".";
static FILE* results = nullptr;

static void say (const char* fmt, ...)
{
    va_list a; va_start (a, fmt); vprintf (fmt, a); va_end (a); printf ("\n"); fflush (stdout);
}

static bool countsAsResult = true;

static void result (const std::string& label, bool ok, const std::string& detail, const char* kind = "au-click-")
{
    std::string line = "RESULT " + std::string (kind) + label + (ok ? " PASS " : (countsAsResult ? " FAIL " : " INFO (not counted on Intel) ")) + detail;
    say ("%s", line.c_str());
    if (results) { fprintf (results, "%s\n", line.c_str()); fflush (results); }
}

// AppKit only delivers events when someone takes them from the queue, as a host's run loop does
static void pump (double seconds)
{
    NSDate* end = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while ([end timeIntervalSinceNow] > 0)
    {
        @autoreleasepool
        {
            NSEvent* e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]
                                               inMode:NSDefaultRunLoopMode dequeue:YES];
            if (e != nil) [NSApp sendEvent:e];
        }
    }
}

static std::map<AudioUnitParameterID, float> readParams (AudioUnit au)
{
    std::map<AudioUnitParameterID, float> values;
    UInt32 size = 0;
    if (AudioUnitGetPropertyInfo (au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &size, nullptr) != noErr) return values;
    std::vector<AudioUnitParameterID> ids (size / sizeof (AudioUnitParameterID));
    AudioUnitGetProperty (au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &size);
    for (auto id : ids)
    {
        AudioUnitParameterValue v = 0;
        AudioUnitGetParameter (au, id, kAudioUnitScope_Global, 0, &v);
        values[id] = v;
    }
    return values;
}

static std::string paramName (AudioUnit au, AudioUnitParameterID id)
{
    AudioUnitParameterInfo info {};
    UInt32 size = sizeof (info);
    if (AudioUnitGetProperty (au, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &size) == noErr && info.cfNameString != nullptr)
    {
        std::string n = [(__bridge NSString*) info.cfNameString UTF8String];
        if (info.flags & kAudioUnitParameterFlag_CFNameRelease) CFRelease (info.cfNameString);
        return n;
    }
    return std::to_string (id);
}

using Params = std::map<AudioUnitParameterID, float>;
using NameOf = std::function<std::string (AudioUnitParameterID)>;

static std::string changes (const NameOf& nameOf, const Params& before, const Params& after)
{
    std::string s;
    for (auto& [id, v] : after)
    {
        auto it = before.find (id);
        if (it != before.end() && it->second != v)
            s += (s.empty() ? "" : ", ") + nameOf (id) + " " + std::to_string (it->second) + "->" + std::to_string (v);
    }
    return s;
}

static void dumpWindows (const char* when)
{
    say ("  windows (%s): key=%ld main=%ld", when, (long) [[NSApp keyWindow] windowNumber], (long) [[NSApp mainWindow] windowNumber]);
    for (NSWindow* w in [NSApp windows])
    {
        if (! [w isVisible]) continue;
        NSRect f = [w frame];
        say ("    #%ld %s frame %.0f,%.0f %.0fx%.0f level %ld parent #%ld key %d canKey %d ignoresMouse %d acceptsMoved %d",
             (long) [w windowNumber], [NSStringFromClass ([w class]) UTF8String], f.origin.x, f.origin.y, f.size.width, f.size.height,
             (long) [w level], (long) [[w parentWindow] windowNumber], (int) [w isKeyWindow], (int) [w canBecomeKeyWindow],
             (int) [w ignoresMouseEvents], (int) [w acceptsMouseMovedEvents]);
    }
    // every process's windows (an out-of-process plugin's windows belong to the hosting service)
    NSArray* list = (__bridge_transfer NSArray*) CGWindowListCopyWindowInfo (kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID);
    for (NSDictionary* w in list)
    {
        NSDictionary* b = w[(id) kCGWindowBounds];
        NSString* owner = w[(id) kCGWindowOwnerName];
        if ([owner isEqualToString:@"Window Server"] || [owner isEqualToString:@"Dock"] || [owner isEqualToString:@"Control Center"]) continue;
        say ("    screen: %s (pid %d) window %d layer %d at %d,%d %dx%d alpha %.2f", [owner UTF8String], [w[(id) kCGWindowOwnerPID] intValue],
             [w[(id) kCGWindowNumber] intValue], [w[(id) kCGWindowLayer] intValue], [b[@"X"] intValue], [b[@"Y"] intValue],
             [b[@"Width"] intValue], [b[@"Height"] intValue], [w[(id) kCGWindowAlpha] doubleValue]);
    }
}

// The point on screen (AppKit coordinates, origin bottom left) of a point of the plugin view
static NSPoint screenPoint (NSView* view, NSPoint inView)
{
    NSPoint p = NSMakePoint (inView.x, [view isFlipped] ? inView.y : NSHeight ([view bounds]) - inView.y);
    return [[view window] convertPointToScreen:[view convertPoint:p toView:nil]];
}

static CGPoint toCG (NSPoint p)
{
    const CGFloat primaryHeight = NSMaxY ([[[NSScreen screens] firstObject] frame]);
    return CGPointMake (p.x, primaryHeight - p.y);
}

// The Ctrl key itself, so that the whole system knows it is down, as when a user presses it. (An event that only says
// "with Ctrl" left the runner's system believing the key was still down, and every later click was a right click.)
static void ctrlKey (bool down)
{
    CGEventRef e = CGEventCreateKeyboardEvent (nullptr, 0x3B, down);   // kVK_Control
    CGEventSetFlags (e, down ? kCGEventFlagMaskControl : (CGEventFlags) 0);
    CGEventPost (kCGHIDEventTap, e); CFRelease (e); pump (0.15);
}

static void clickCG (NSPoint screen, bool right = false, CGEventFlags flags = 0)
{
    const CGPoint p = toCG (screen);
    const CGMouseButton button = right ? kCGMouseButtonRight : kCGMouseButtonLeft;
    CGEventRef move = CGEventCreateMouseEvent (nullptr, kCGEventMouseMoved, CGPointMake (p.x - 20, p.y - 20), kCGMouseButtonLeft);
    CGEventPost (kCGHIDEventTap, move); CFRelease (move); pump (0.1);
    move = CGEventCreateMouseEvent (nullptr, kCGEventMouseMoved, p, kCGMouseButtonLeft);
    CGEventPost (kCGHIDEventTap, move); CFRelease (move); pump (0.15);
    CGEventRef down = CGEventCreateMouseEvent (nullptr, right ? kCGEventRightMouseDown : kCGEventLeftMouseDown, p, button);
    CGEventSetFlags (down, flags);
    CGEventPost (kCGHIDEventTap, down); CFRelease (down); pump (0.1);
    CGEventRef up = CGEventCreateMouseEvent (nullptr, right ? kCGEventRightMouseUp : kCGEventLeftMouseUp, p, button);
    CGEventSetFlags (up, flags);
    CGEventPost (kCGHIDEventTap, up); CFRelease (up);
}

// Presses the left button there, or lets go of it there
static void buttonCG (NSPoint screen, bool down)
{
    CGEventRef e = CGEventCreateMouseEvent (nullptr, down ? kCGEventLeftMouseDown : kCGEventLeftMouseUp, toCG (screen), kCGMouseButtonLeft);
    CGEventPost (kCGHIDEventTap, e); CFRelease (e); pump (0.3);
}

static void clickNS (NSPoint screen)
{
    const NSInteger number = [NSWindow windowNumberAtPoint:screen belowWindowWithWindowNumber:0];
    NSWindow* target = [NSApp windowWithWindowNumber:number];
    if (target == nil) { say ("  ns: no window of ours under the point (window %ld)", (long) number); return; }
    CGWarpMouseCursorPosition (toCG (screen));   // SDL takes the place of the real pointer: wherever it was left, that is what was clicked
    pump (0.1);
    const NSPoint inWindow = [target convertPointFromScreen:screen];
    static NSInteger eventNumber = 1000;
    for (NSEventType t : { NSEventTypeMouseMoved, NSEventTypeLeftMouseDown, NSEventTypeLeftMouseUp })
    {
        NSEvent* e = [NSEvent mouseEventWithType:t location:inWindow modifierFlags:0 timestamp:[[NSProcessInfo processInfo] systemUptime]
                                    windowNumber:number context:nil eventNumber:eventNumber++ clickCount:(t == NSEventTypeMouseMoved ? 0 : 1)
                                        pressure:(t == NSEventTypeLeftMouseDown ? 1.0f : 0.0f)];
        [NSApp postEvent:e atStart:NO];
        pump (0.12);
    }
}

static void snapshot (NSWindow* w, const std::string& label)
{
    NSRect f = [w frame];
    const CGPoint tl = toCG (NSMakePoint (NSMinX (f), NSMaxY (f)));
    NSString* cmd = [NSString stringWithFormat:@"screencapture -x -R%d,%d,%d,%d '%s/%s.png'", (int) tl.x, (int) tl.y,
                     (int) NSWidth (f), (int) NSHeight (f), outDir.c_str(), label.c_str()];
    system ([cmd UTF8String]);
}

// Pixels of a part of the screen (CG coordinates, points), through screencapture as the snapshots
struct PanelShot { int w = 0, h = 0; std::vector<uint8_t> rgba; };

static PanelShot loadPicture (NSString* path)
{
    PanelShot p;
    NSBitmapImageRep* src = [NSBitmapImageRep imageRepWithContentsOfFile:path];
    if (src == nil) return p;
    p.w = (int) [src pixelsWide]; p.h = (int) [src pixelsHigh];
    if (p.w <= 0 || p.h <= 0) return {};
    p.rgba.resize ((size_t) p.w * p.h * 4);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate (p.rgba.data(), p.w, p.h, 8, p.w * 4, cs, kCGImageAlphaPremultipliedLast);
    CGContextDrawImage (ctx, CGRectMake (0, 0, p.w, p.h), [src CGImage]);
    CGContextRelease (ctx); CGColorSpaceRelease (cs);
    return p;
}

static PanelShot grabScreen (CGRect r, const std::string& name)
{
    NSString* path = [NSString stringWithFormat:@"%s/%s.png", outDir.c_str(), name.c_str()];
    system ([[NSString stringWithFormat:@"screencapture -x -R%d,%d,%d,%d '%@'", (int) r.origin.x, (int) r.origin.y,
              (int) r.size.width, (int) r.size.height, path] UTF8String]);
    return loadPicture (path);
}

static PanelShot grabWindow (int windowId, const std::string& name)
{
    NSString* path = [NSString stringWithFormat:@"%s/%s.png", outDir.c_str(), name.c_str()];
    system ([[NSString stringWithFormat:@"screencapture -x -o -l%d '%@'", windowId, path] UTF8String]);
    return loadPicture (path);
}

// share of pixels that changed clearly (any channel by more than 40 of 255), or -1 if not comparable
static double changedShare (const PanelShot& a, const PanelShot& b, CGRect part = CGRectNull)
{
    if (a.w == 0 || a.w != b.w || a.h != b.h) return -1;
    int x0 = 0, y0 = 0, x1 = a.w, y1 = a.h;
    if (! CGRectIsNull (part))
    {
        x0 = std::max (0, (int) part.origin.x); y0 = std::max (0, (int) part.origin.y);
        x1 = std::min (a.w, (int) CGRectGetMaxX (part)); y1 = std::min (a.h, (int) CGRectGetMaxY (part));
    }
    if (x1 <= x0 || y1 <= y0) return -1;
    long changed = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
        {
            const uint8_t* p = &a.rgba[((size_t) y * a.w + x) * 4];
            const uint8_t* q = &b.rgba[((size_t) y * a.w + x) * 4];
            if (std::abs (p[0] - q[0]) > 40 || std::abs (p[1] - q[1]) > 40 || std::abs (p[2] - q[2]) > 40) ++changed;
        }
    return (double) changed / ((double) (x1 - x0) * (y1 - y0));
}

// on-screen windows of Apple's AU hosting service (an out-of-process plugin draws in them)
static std::vector<std::pair<int, CGRect>> serviceWindows()
{
    std::vector<std::pair<int, CGRect>> found;
    NSArray* list = (__bridge_transfer NSArray*) CGWindowListCopyWindowInfo (kCGWindowListOptionAll, kCGNullWindowID);
    for (NSDictionary* w in list)
    {
        NSString* owner = w[(id) kCGWindowOwnerName];
        if (! [owner hasPrefix:@"AUHostingService"]) continue;
        NSDictionary* b = w[(id) kCGWindowBounds];
        const CGRect r = CGRectMake ([b[@"X"] doubleValue], [b[@"Y"] doubleValue], [b[@"Width"] doubleValue], [b[@"Height"] doubleValue]);
        say ("    service window %d (%s) at %.0f,%.0f %.0fx%.0f layer %d onscreen %d alpha %.2f", [w[(id) kCGWindowNumber] intValue],
             [owner UTF8String], r.origin.x, r.origin.y, r.size.width, r.size.height, [w[(id) kCGWindowLayer] intValue],
             [w[(id) kCGWindowIsOnscreen] boolValue], [w[(id) kCGWindowAlpha] doubleValue]);
        if ([w[(id) kCGWindowIsOnscreen] boolValue] && r.size.width > 50 && r.size.height > 50)
            found.push_back ({ [w[(id) kCGWindowNumber] intValue], r });
    }
    return found;
}

// A header bar of host buttons, as Logic draws above every plugin
@interface SSOHeader : NSView
@end
@implementation SSOHeader
- (void)drawRect:(NSRect)r { [[NSColor colorWithCalibratedWhite:0.2 alpha:1] setFill]; NSRectFill (r); }
@end

// The host's own view that holds the plugin's. It counts the keys that reach it, as a DAW that plays on the space bar would,
// or sends them on to the program's main window, as Ableton Live does.
@interface SSOHostView : NSView
{ @public int downs, ups; bool sendsOn; }
@end
@implementation SSOHostView
- (BOOL)acceptsFirstResponder { return ! sendsOn; }
- (void)keyDown:(NSEvent*)e { if (sendsOn) [[NSApp mainWindow] sendEvent:e]; else ++downs; }
- (void)keyUp:(NSEvent*)e { if (sendsOn) [[NSApp mainWindow] sendEvent:e]; else ++ups; }
@end

// REAPER takes the keys in the program, before any window gets them, and only while a window of its own has the keyboard.
@interface SSOReaperApp : NSApplication
{ @public int downs, ups; }
@end
@implementation SSOReaperApp
- (void)sendEvent:(NSEvent*)e
{
    const bool down = [e type] == NSEventTypeKeyDown;
    if ((down || [e type] == NSEventTypeKeyUp) && [[self keyWindow] isMemberOfClass:[NSWindow class]]) { ++(down ? downs : ups); return; }
    [super sendEvent:e];
}
@end

static void tapKey (CGKeyCode key)
{
    for (bool down : { true, false })
    {
        CGEventRef e = CGEventCreateKeyboardEvent (nullptr, key, down);
        CGEventPost (kCGHIDEventTap, e); CFRelease (e); pump (0.15);
    }
}

static NSView* makePluginView (AudioUnit au)
{
    UInt32 size = 0;
    if (AudioUnitGetPropertyInfo (au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &size, nullptr) != noErr) return nil;
    std::vector<char> buffer (size);
    auto* info = reinterpret_cast<AudioUnitCocoaViewInfo*> (buffer.data());
    if (AudioUnitGetProperty (au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, info, &size) != noErr) return nil;
    NSURL* url = (__bridge_transfer NSURL*) info->mCocoaAUViewBundleLocation;
    NSString* className = (__bridge_transfer NSString*) info->mCocoaAUViewClass[0];
    Class factoryClass = [[NSBundle bundleWithURL:url] classNamed:className];
    if (factoryClass == nil) return nil;
    id<AUCocoaUIBase> factory = [[factoryClass alloc] init];
    return [factory uiViewForAudioUnit:au withSize:NSZeroSize];
}

// A right click, or Ctrl and a click, on a tab: its menu opens under it, drawn in the panel (menuRect: where, on the
// screen), and the tab stays as it is. A click on the window's title closes it. Returns what went wrong, or nothing.
static std::string menuClick (NSWindow* window, NSPoint screen, CGRect menuRect, bool right, const std::function<Params()>& read, const NameOf& nameOf, const std::string& shot)
{
    const PanelShot closed = grabScreen (menuRect, shot + "-before");
    const auto before = read();
    if (! right) ctrlKey (true);
    clickCG (screen, right, right ? 0 : kCGEventFlagMaskControl);
    if (! right) ctrlKey (false);
    pump (1.0);
    const double open = changedShare (closed, grabScreen (menuRect, shot));
    snapshot (window, shot + "-window");
    const auto c = changes (nameOf, before, read());
    std::string wrong;
    if (! c.empty()) wrong = "the click moved the tab (" + c + ")";
    else if (open < 0.05) wrong = "no menu opened";
    const NSRect f = [window frame];
    clickCG (NSMakePoint (NSMidX (f), NSMaxY (f) - 8));
    pump (1.0);
    const double after = changedShare (closed, grabScreen (menuRect, shot + "-after"));
    if (wrong.empty() && after > 0.01) wrong = "the menu stayed open";
    say ("  %s: under the tab %.0f%% of pixels changed, %.0f%% after a click on the title%s", right ? "right click" : "Ctrl and click",
         100.0 * open, 100.0 * after, wrong.empty() ? "" : (" -> " + wrong).c_str());
    return wrong;
}

// One host window, one way of clicking: the plugin view comes from makeView, the parameters from read
static void runVariant (const std::function<NSView*()>& makeView, const std::function<Params()>& read, const NameOf& nameOf,
                        const std::string& variant, const std::string& method, const std::string& prefix = "")
{
    const std::string label = prefix + variant + "-" + method;
    say ("== %s", label.c_str());
    NSView* view = makeView();
    if (view == nil) { say ("  no view yet, asking again"); pump (2.0); view = makeView(); }   // the hosting service can be slow to start
    if (view == nil) { result (label, false, "no plugin view"); return; }
    pump (0.5);
    const NSSize vs = [view frame].size;

    NSWindow* mainWindow = nil;
    SSOHostView* arrange = nil;   // what the main window shows
    NSWindow* window = nil;
    const CGFloat header = variant == "logic" ? 64 : 0;
    const NSRect content = NSMakeRect (200, 120, vs.width, vs.height + header);

    if (variant == "logic")
    {
        // the host's main (arrange) window, key and behind the plugin window
        mainWindow = [[NSWindow alloc] initWithContentRect:NSMakeRect (40, 40, 1100, 760)
                                                 styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable
                                                   backing:NSBackingStoreBuffered defer:NO];
        [mainWindow setReleasedWhenClosed:NO];
        [mainWindow setTitle:@"Arrange"];
        arrange = [[SSOHostView alloc] initWithFrame:NSMakeRect (0, 0, 1100, 760)];
        [mainWindow setContentView:arrange];
        [mainWindow makeFirstResponder:arrange];
        [mainWindow makeKeyAndOrderFront:nil];

        NSPanel* panel = [[NSPanel alloc] initWithContentRect:content
                                                    styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskUtilityWindow
                                                      backing:NSBackingStoreBuffered defer:NO];
        [panel setFloatingPanel:YES];
        [panel setBecomesKeyOnlyIfNeeded:YES];
        [panel setHidesOnDeactivate:NO];
        window = panel;
    }
    else
    {
        window = [[NSWindow alloc] initWithContentRect:content
                                             styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                               backing:NSBackingStoreBuffered defer:NO];
    }
    [window setReleasedWhenClosed:NO];
    [window setTitle:@"SSO-25"];

    SSOHostView* root = [[SSOHostView alloc] initWithFrame:NSMakeRect (0, 0, vs.width, vs.height + header)];
    root->sendsOn = arrange != nil;
    [window setContentView:root];
    if (header > 0)
    {
        SSOHeader* bar = [[SSOHeader alloc] initWithFrame:NSMakeRect (0, vs.height, vs.width, header)];
        [root addSubview:bar];
    }
    [view setFrameOrigin:NSMakePoint (0, 0)];
    [root addSubview:view];

    if (variant == "logic") [window orderFront:nil];
    else [window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    pump (3.0);
    dumpWindows ("after open");

    // the first three Swell tabs at 100% (the panel is 1348 points wide there): the Lincolnwood's arrangement has
    // them in its first row, and the plate opens below everything
    const CGFloat s = NSWidth ([view bounds]) / 1348.0;
    const CGFloat tabY = 125 * s;
    const NSPoint tabs[] = { { 55 * s, tabY }, { 103 * s, tabY }, { 151 * s, tabY } };

    // the windows of the hosting service, each captured on its own (out of process only)
    const auto services = prefix == "out-of-process-" ? serviceWindows() : std::vector<std::pair<int, CGRect>> {};

    int hits = 0, drawn = 0;
    std::string detail, drawDetail;
    int i = 0;
    for (auto t : tabs)
    {
        const NSPoint screen = screenPoint (view, t);
        const NSInteger under = [NSWindow windowNumberAtPoint:screen belowWindowWithWindowNumber:0];

        // the tab and a little around it, on screen
        const CGPoint a = toCG (screenPoint (view, NSMakePoint (t.x - 20 * s, t.y - 30 * s)));
        const CGPoint b = toCG (screenPoint (view, NSMakePoint (t.x + 20 * s, t.y + 30 * s)));
        const CGRect tabRect = CGRectMake (std::min (a.x, b.x), std::min (a.y, b.y), std::abs (b.x - a.x), std::abs (b.y - a.y));
        const std::string shot = label + "-tab" + std::to_string (i + 1);
        PanelShot screenBefore, screenAfter;
        std::vector<PanelShot> serviceBefore;
        if (method == "cg")
        {
            screenBefore = grabScreen (tabRect, shot + "-before");
            for (auto& [wid, r] : services) serviceBefore.push_back (grabWindow (wid, shot + "-service" + std::to_string (wid) + "-before"));
        }

        auto before = read();
        if (method == "cg") clickCG (screen); else clickNS (screen);
        pump (0.8);
        auto after = read();
        const auto c = changes (nameOf, before, after);
        say ("  click %d at view %.0f,%.0f (screen %.0f,%.0f, window #%ld under it): %s", ++i, t.x, t.y, screen.x, screen.y,
             (long) under, c.empty() ? "nothing changed" : c.c_str());
        if (! c.empty()) ++hits;
        detail += (detail.empty() ? "" : "; ") + std::string (c.empty() ? "no change" : c);

        if (method == "cg")
        {
            pump (0.4);   // a frame or two more
            screenAfter = grabScreen (tabRect, shot + "-after");
            const double onScreen = changedShare (screenBefore, screenAfter);
            std::string serviceText;
            for (size_t k = 0; k < services.size(); ++k)
            {
                const auto& [wid, r] = services[k];
                const PanelShot afterWindow = grabWindow (wid, shot + "-service" + std::to_string (wid) + "-after");
                // the tab's part of the service window (its pixels may be at 2x)
                const double px = serviceBefore[k].w > 0 ? serviceBefore[k].w / std::max (1.0, (double) r.size.width) : 1.0;
                const CGRect part = CGRectMake ((tabRect.origin.x - r.origin.x) * px, (tabRect.origin.y - r.origin.y) * px,
                                                tabRect.size.width * px, tabRect.size.height * px);
                char buf[160];
                snprintf (buf, sizeof buf, ", service window %d: %.1f%% (whole window %.1f%%)", wid, 100.0 * changedShare (serviceBefore[k], afterWindow, part),
                          100.0 * changedShare (serviceBefore[k], afterWindow));
                serviceText += buf;
            }
            say ("    on screen around the tab: %.1f%% of pixels changed (%dx%d px)%s", 100.0 * onScreen, screenAfter.w, screenAfter.h, serviceText.c_str());
            const bool changedOnScreen = onScreen > 0.03;
            if (changedOnScreen) ++drawn;
            char buf[64];
            snprintf (buf, sizeof buf, "%.1f%%", 100.0 * onScreen);
            drawDetail += (drawDetail.empty() ? "" : "; ") + std::string (buf);
        }
        if (i == 1) dumpWindows ("after first click");
    }
    if (method == "cg")
    {
        const NSPoint tab = screenPoint (view, tabs[1]);
        // the menu opens under the tab and is as large in a small window as in a large one, so its size is not scaled
        const CGPoint a = toCG (screenPoint (view, NSMakePoint (tabs[1].x - 22 * s + 10, tabs[1].y + 61 * s + 6)));
        const CGPoint b = toCG (screenPoint (view, NSMakePoint (tabs[1].x - 22 * s + 245, tabs[1].y + 61 * s + 50)));
        const CGRect menuRect = CGRectMake (std::min (a.x, b.x), std::min (a.y, b.y), std::abs (b.x - a.x), std::abs (b.y - a.y));
        const auto right = menuClick (window, tab, menuRect, true, read, nameOf, label + "-menu-right");
        const auto ctrl = menuClick (window, tab, menuRect, false, read, nameOf, label + "-menu-ctrl");
        result (label, right.empty() && ctrl.empty(), "right click: " + (right.empty() ? "menu" : right) + "; Ctrl and click: " + (ctrl.empty() ? "menu" : ctrl), "au-menu-");
    }
    snapshot (window, label);
    result (label, hits == 3, std::to_string (hits) + "/3 clicks reached the plugin (" + detail + ")");
    if (method == "cg")
        result (label, drawn == 3, std::to_string (drawn) + "/3 clicked tabs changed on screen (pixels changed around the tab: " + drawDetail + ")", "au-draw-");

    // After a click on the panel the space bar (play) still reaches the DAW, press and release; the right arrow is the
    // panel's (next preset) and stays there, and so does the left one, which goes back
    if (method == "cg" && prefix.rfind ("out-of-process", 0) != 0)
    {
        clickCG (screenPoint (view, NSMakePoint (NSMidX ([view bounds]), 353 * s))); pump (0.5);   // the metal between two rows
        SSOHostView* const daw = arrange != nil ? arrange : root;
        const bool dawIsMain = [NSApp mainWindow] == [daw window];
        tapKey (49);
        const int downs = daw->downs, ups = daw->ups;
        const auto before = read();
        tapKey (124); pump (0.6);
        const auto stepped = changes (nameOf, before, read());
        tapKey (123); pump (0.6);
        const bool kept = daw->downs == downs && daw->ups == ups;
        result (label, downs == 1 && ups == 1 && ! stepped.empty() && kept && dawIsMain, "space bar: " + std::to_string (downs) + " down and " + std::to_string (ups) + " up in the DAW; right arrow: "
                + (stepped.empty() ? "no next preset" : "next preset") + (kept ? "" : ", and the arrows went to the DAW too") + (dawIsMain ? "" : "; the DAW's window is not the main one"), "au-keys-");
    }

    [view removeFromSuperview];
    [window close];
    if (mainWindow) [mainWindow close];
    pump (1.0);
}

// The host puts the plugin's view into its window and sizes it in an event of its own that already waits: it is delivered
// while the plugin makes its window. The window over the view must have the view's size, whatever was asked for.
static void runSizeWhileMade (NSView* view, const std::string& label)
{
    NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect (120, 60, 1300, 800) styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
    [window setReleasedWhenClosed:NO];
    [window makeKeyAndOrderFront:nil];
    pump (0.5);
    const NSSize first = [view frame].size;
    dispatch_async (dispatch_get_main_queue(), ^{ [view setFrameSize:NSMakeSize (561, 561)]; });
    [[window contentView] addSubview:view];
    pump (1.5);
    NSWindow* panel = [[window childWindows] firstObject];
    const NSSize now = [view frame].size, got = panel != nil ? [panel frame].size : NSZeroSize;
    grabScreen (CGRectMake (120, 0, 1320, 900), label);
    result (label, panel != nil && now.width < first.width && fabs (got.width - now.width) < 1 && fabs (got.height - now.height) < 1,
            "view " + std::to_string ((int) first.width) + "x" + std::to_string ((int) first.height) + " -> " + std::to_string ((int) now.width) + "x" + std::to_string ((int) now.height)
                + ", the panel's window " + std::to_string ((int) got.width) + "x" + std::to_string ((int) got.height), "au-size-");
    [view removeFromSuperview];
    [window close];
    pump (0.5);
}

// As FL Studio 2026 opens an Audio Unit: its window starts at 561x410 and gives that to the plugin's view in an event that
// already waits, then takes the size it finds the view has, and from there on the view gets the window's. The view must have
// kept the panel's own size. Whether the event is delivered while the plugin makes its window is up to the system: on macOS 26
// it sometimes comes only after that, which is not the case to be tested. So it is opened again until it was, five times at
// most, and the sizes must be right every time.
static void runOpeningSize (NSView* view, const std::string& label)
{
    const NSSize own = [view frame].size;
    NSSize now = NSZeroSize, got = NSZeroSize;
    bool whileMade = false, right = true;
    for (int opened = 0; opened < 5 && right && ! whileMade; ++opened)
    {
        NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect (120, 60, 561, 410) styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
        [window setReleasedWhenClosed:NO];
        [window makeKeyAndOrderFront:nil];
        pump (0.5);
        NSView* place = [window contentView];
        [place setAutoresizesSubviews:NO];
        __block bool given = false;
        dispatch_async (dispatch_get_main_queue(), ^{ [view setFrameSize:[place bounds].size]; given = true; });
        [place addSubview:view];
        whileMade = given;
        [window setContentSize:[view frame].size];
        [view setFrameSize:[place bounds].size];
        pump (1.5);
        NSWindow* panel = [[window childWindows] firstObject];
        now = [view frame].size;
        got = panel != nil ? [panel frame].size : NSZeroSize;
        right = NSEqualSizes (own, now) && fabs (got.width - own.width) < 1 && fabs (got.height - own.height) < 1;
        grabScreen (CGRectMake (120, 0, 1320, 900), label);
        [view removeFromSuperview];
        [window close];
        pump (0.5);
    }
    result (label, whileMade && right,
            "the panel's own size " + std::to_string ((int) own.width) + "x" + std::to_string ((int) own.height) + ", the view opens with " + std::to_string ((int) now.width) + "x" + std::to_string ((int) now.height)
                + ", the panel's window " + std::to_string ((int) got.width) + "x" + std::to_string ((int) got.height) + (whileMade ? "" : "; the host's size did not arrive while the window was made"), "au-size-");
}

// The space bar twice after one click on the panel, to play and to stop, in a program like REAPER; the arrows stay the panel's.
// And once while the mouse holds GLIDE: letting go of the mouse, GLIDE must be off.
static void runReaperKeys (NSView* view, const std::function<Params()>& read, const NameOf& nameOf)
{
    NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect (120, 60, NSWidth ([view bounds]), NSHeight ([view bounds])) styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
    [window setReleasedWhenClosed:NO];
    [[window contentView] addSubview:view];
    [window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    pump (2.0);
    auto* app = (SSOReaperApp*) NSApp;
    clickCG (screenPoint (view, NSMakePoint (NSMidX ([view bounds]), 353 * NSWidth ([view bounds]) / 1348.0))); pump (0.5);   // the metal between two rows
    tapKey (49); tapKey (49);
    const int downs = app->downs, ups = app->ups;
    const auto before = read();
    tapKey (124); pump (0.6);
    const auto stepped = changes (nameOf, before, read());
    const bool kept = app->downs == downs && app->ups == ups;
    result ("reaper", downs == 2 && ups == 2 && ! stepped.empty() && kept, "space bar twice: " + std::to_string (downs) + " down and " + std::to_string (ups) + " up in the DAW; right arrow: "
            + (stepped.empty() ? "no next preset" : "next preset") + (kept ? "" : ", and it went to the DAW too"), "au-keys-");

    const NSPoint glide = screenPoint (view, NSMakePoint (0.8850 * NSWidth ([view bounds]), 0.4140 * NSWidth ([view bounds])));
    const auto free = read();
    buttonCG (glide, true);
    const auto held = changes (nameOf, free, read());
    tapKey (49);
    buttonCG (glide, false);
    const auto left = changes (nameOf, free, read());
    result ("reaper-held", held.find ("Glide") != std::string::npos && left.empty() && app->downs == downs + 1,
            "the mouse holds GLIDE: " + (held.empty() ? "nothing" : held) + "; after the space bar and the mouse's release: " + (left.empty() ? "as before" : left), "au-keys-");
    [view removeFromSuperview];
    [window close];
    pump (0.5);
}

// Two copies of SSO-25.clap in one host (with the AU: three), each with its window open. Every copy
// brings SDL's Objective-C classes under the same names, and names are global in a Mac process, so a
// click or a picture could go to the wrong copy. Same clicks as above, on each copy with the other open.
struct ClapCopy
{
    const clap_plugin_entry* entry = nullptr;
    const clap_plugin* p = nullptr;
    const clap_plugin_params* params = nullptr;
    const clap_plugin_gui* gui = nullptr;
    bool callback = false;
    clap_host host {};

    bool open (NSString* bundle)
    {
        void* lib = dlopen ([[[NSBundle bundleWithPath:bundle] executablePath] UTF8String], RTLD_NOW | RTLD_LOCAL);
        entry = lib != nullptr ? (const clap_plugin_entry*) dlsym (lib, "clap_entry") : nullptr;
        if (entry == nullptr || ! entry->init ([bundle UTF8String])) { say ("  %s: %s", [bundle UTF8String], lib != nullptr ? "no entry" : dlerror()); return false; }
        host = { CLAP_VERSION, this, "two-copies", "test", "", "1", [] (const clap_host*, const char*) -> const void* { return nullptr; },
                 [] (const clap_host*) {}, [] (const clap_host*) {}, [] (const clap_host* h) { ((ClapCopy*) h->host_data)->callback = true; } };
        auto* factory = (const clap_plugin_factory*) entry->get_factory (CLAP_PLUGIN_FACTORY_ID);
        p = factory->create_plugin (factory, &host, factory->get_plugin_descriptor (factory, 0)->id);
        if (p == nullptr || ! p->init (p)) return false;
        params = (const clap_plugin_params*) p->get_extension (p, CLAP_EXT_PARAMS);
        gui = (const clap_plugin_gui*) p->get_extension (p, CLAP_EXT_GUI);
        return params != nullptr && gui != nullptr && gui->is_api_supported (p, CLAP_WINDOW_API_COCOA, false);
    }

    Params read()
    {
        static const clap_input_events none { nullptr, [] (const clap_input_events*) -> uint32_t { return 0; }, [] (const clap_input_events*, uint32_t) -> const clap_event_header* { return nullptr; } };
        static const clap_output_events ignore { nullptr, [] (const clap_output_events*, const clap_event_header*) { return true; } };
        params->flush (p, &none, &ignore);
        if (callback) { callback = false; p->on_main_thread (p); }
        Params values;
        for (uint32_t i = 0; i < params->count (p); ++i)
        {
            clap_param_info info {}; double v = 0;
            if (params->get_info (p, i, &info) && params->get_value (p, info.id, &v)) values[info.id] = (float) v;
        }
        return values;
    }

    std::string nameOf (clap_id id)
    {
        for (uint32_t i = 0; i < params->count (p); ++i) { clap_param_info info {}; if (params->get_info (p, i, &info) && info.id == id) return info.name; }
        return std::to_string (id);
    }

    void close() { p->destroy (p); entry->deinit(); }
};

// The host's view for a CLAP: the plugin's window opens when the view enters a window, and closes when it leaves
@interface SSOClapView : NSView
{ @public ClapCopy* copy; bool attached; }
@end
@implementation SSOClapView
- (void)viewDidMoveToWindow
{
    [super viewDidMoveToWindow];
    if ([self window] != nil && ! attached)
    {
        clap_window w { CLAP_WINDOW_API_COCOA, {} }; w.cocoa = (__bridge void*) self;
        attached = copy->gui->set_parent (copy->p, &w);
        copy->gui->show (copy->p);
    }
}
- (void)viewWillMoveToWindow:(NSWindow*)w
{
    [super viewWillMoveToWindow:w];
    if (w == nil && attached) { attached = false; copy->gui->hide (copy->p); copy->gui->destroy (copy->p); }
}
@end

static NSView* clapView (ClapCopy& c)
{
    uint32_t w = 0, h = 0;
    if (! c.gui->create (c.p, CLAP_WINDOW_API_COCOA, false) || ! c.gui->get_size (c.p, &w, &h)) return nil;
    SSOClapView* v = [[SSOClapView alloc] initWithFrame:NSMakeRect (0, 0, w, h)];
    v->copy = &c;
    return v;
}

static void runTwoCopies (NSString* bundle)
{
    NSString* second = [NSTemporaryDirectory() stringByAppendingPathComponent:@"SSO-25 second copy.clap"];
    NSError* error = nil;
    [[NSFileManager defaultManager] removeItemAtPath:second error:nil];   // from an earlier run of this test
    if (! [[NSFileManager defaultManager] copyItemAtPath:bundle toPath:second error:&error]) { result ("two-copies-open", false, [[error description] UTF8String]); return; }
    ClapCopy a, b;
    if (! a.open (bundle) || ! b.open (second)) { result ("two-copies-open", false, "a copy did not open"); return; }
    for (int first = 0; first < 2; ++first)
    {
        ClapCopy& clicked = first == 0 ? a : b;
        ClapCopy& other = first == 0 ? b : a;
        // the other copy's window stays open under the one clicked
        NSView* otherView = clapView (other);
        NSWindow* otherWindow = [[NSWindow alloc] initWithContentRect:NSMakeRect (230, 90, NSWidth ([otherView frame]), NSHeight ([otherView frame]))
                                                            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
        [otherWindow setReleasedWhenClosed:NO];
        [[otherWindow contentView] addSubview:otherView];
        [otherWindow makeKeyAndOrderFront:nil];
        pump (1.5);
        const auto before = other.read();
        const std::string prefix = first == 0 ? "clap-first-copy-" : "clap-second-copy-";
        runVariant ([&] { return clapView (clicked); }, [&] { return clicked.read(); }, [&] (AudioUnitParameterID id) { return clicked.nameOf (id); }, "window", "cg", prefix);
        const auto moved = changes ([&] (AudioUnitParameterID id) { return other.nameOf (id); }, before, other.read());
        result (prefix + "other-untouched", moved.empty(), moved.empty() ? "the other copy kept its registration" : moved);
        [otherView removeFromSuperview];
        [otherWindow close];
        pump (0.5);
    }
    a.close(); b.close();
}

int main (int argc, char** argv)
{
    @autoreleasepool
    {
        if (argc > 1) outDir = argv[1];
        results = fopen ((outDir + "/results.txt").c_str(), "a");
        const bool asReaper = [[[NSProcessInfo processInfo] processName] isEqualToString:@"REAPER"];
        if (asReaper) [SSOReaperApp sharedApplication]; else [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp finishLaunching];

        AudioComponentDescription d { kAudioUnitType_MusicDevice, 'Lfst', 'Lwry', 0, 0 };
        AudioComponent c = AudioComponentFindNext (nullptr, &d);
        AudioUnit au = nullptr;
        if (c == nullptr || AudioComponentInstanceNew (c, &au) != noErr || AudioUnitInitialize (au) != noErr)
        {
            result ("open", false, "SSO-25 AU not found or would not open");
            return 1;
        }
        const bool asFLStudio = [[[NSProcessInfo processInfo] processName] isEqualToString:@"FL Studio"];
        if (asFLStudio || asReaper)
        {
            NSView* view = makePluginView (au);
            if (view == nil) result (asReaper ? "reaper" : "opening-fl-studio", false, "no plugin view", asReaper ? "au-keys-" : "au-size-");
            else if (asReaper) runReaperKeys (view, [au] { return readParams (au); }, [au] (AudioUnitParameterID id) { return paramName (au, id); });
            else runOpeningSize (view, "opening-fl-studio");
            AudioUnitUninitialize (au);
            AudioComponentInstanceDispose (au);
            return 0;
        }
        say ("accessibility trust (needed by cg clicks): %d", (int) AXIsProcessTrusted());

        for (const char* variant : { "window", "logic" })
            for (const char* method : { "cg", "ns" })
                runVariant ([au] { return makePluginView (au); }, [au] { return readParams (au); },
                            [au] (AudioUnitParameterID id) { return paramName (au, id); }, variant, method);

        if (NSView* view = makePluginView (au)) runSizeWhileMade (view, "while-made");

        AudioUnitUninitialize (au);
        AudioComponentInstanceDispose (au);

        // The way Logic loads Audio Units on Apple silicon: through AUAudioUnit, in the system's
        // hosting service (out of process), with the plugin's view shown remotely in the host window
        // Hosts load plugins out of process only on Apple silicon; on Intel Macs the hosting service
        // gives SSO-25 a 1 x 1 view (with and without the #90 fix), so there that case is shown but does not count
#if defined (__x86_64__)
        const bool outOfProcessCounts = false;
#else
        const bool outOfProcessCounts = true;
#endif
        // out of process several times: before the fix the panel reached the screen in some runs and not others
        const char* repeatsText = getenv ("SSO25_OUT_OF_PROCESS_REPEATS");
        const int outOfProcessRepeats = repeatsText != nullptr ? std::max (1, atoi (repeatsText)) : 1;
        for (bool outOfProcess : { false, true })
        for (const char* variant : { "logic", "window" })
        for (int repeat = 0; repeat < (outOfProcess ? outOfProcessRepeats : 1); ++repeat)
        {
            countsAsResult = ! outOfProcess || outOfProcessCounts;
            // a new instance for each window, as a host opening a plugin
            const std::string prefix = std::string (outOfProcess ? "out-of-process-" : "auaudiounit-")
                                     + (repeat != 0 ? "again" + std::to_string (repeat) + "-" : "");
            __block AUAudioUnit* unit = nil;
            __block NSError* error = nil;
            __block bool done = false;
            [AUAudioUnit instantiateWithComponentDescription:d
                                                     options:(outOfProcess ? kAudioComponentInstantiation_LoadOutOfProcess : 0)
                                           completionHandler:^(AUAudioUnit* u, NSError* e) { unit = u; error = e; done = true; }];
            for (int i = 0; i < 200 && ! done; ++i) pump (0.05);
            if (unit == nil) { result (prefix + variant + "-open", false, error != nil ? [[error description] UTF8String] : "timed out"); continue; }
            AUAudioUnit* opened = unit;
            NSError* allocError = nil;
            [opened allocateRenderResourcesAndReturnError:&allocError];

            auto read = [opened]
            {
                Params values;
                for (AUParameter* prm in [[opened parameterTree] allParameters]) values[(AudioUnitParameterID) [prm address]] = [prm value];
                return values;
            };
            auto nameOf = [opened] (AudioUnitParameterID id) -> std::string
            {
                AUParameter* prm = [[opened parameterTree] parameterWithAddress:id];
                return prm != nil ? [[prm displayName] UTF8String] : std::to_string (id);
            };
            NSViewController* vc = nil;
            auto makeView = [opened, &vc]() -> NSView*
            {
                __block NSViewController* got = nil;
                __block bool ready = false;
                [opened requestViewControllerWithCompletionHandler:^(NSViewController* c) { got = c; ready = true; }];
                for (int i = 0; i < 200 && ! ready; ++i) pump (0.05);
                vc = got;
                if (got == nil) return (NSView*) nil;
                NSView* v = [got view];
                NSSize pref = [got preferredContentSize];
                say ("  view %s %.0fx%.0f, preferred %.0fx%.0f", [NSStringFromClass ([v class]) UTF8String],
                     NSWidth ([v frame]), NSHeight ([v frame]), pref.width, pref.height);
                if (NSWidth ([v frame]) < 10 && pref.width > 10) [v setFrameSize:pref];
                return v;
            };
            runVariant (makeView, read, nameOf, variant, "cg", prefix);
            vc = nil;
            pump (0.5);
            [opened deallocateRenderResources];
            opened = nil;
            unit = nil;
            pump (1.0);
        }

        if (argc > 2) runTwoCopies ([NSString stringWithUTF8String:argv[2]]);

        if (results) fclose (results);
    }
    return 0;
}
