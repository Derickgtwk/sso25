// Clicks on the SSO-25 AU panel the way a user does, in two kinds of AU host window, and checks
// that each click reaches the plugin (the tab under the mouse changes its parameter).
// Report that led to it: Logic 12 shows the panel and it follows the Controls view, but clicks on
// it do nothing (issue #90).
//
//   clang++ -fobjc-arc -std=c++17 tests/mac_au_gui_click.mm -framework Cocoa -framework AudioToolbox \
//       -framework CoreAudioKit -o auclick
//   ./auclick <results folder>        (SSO-25.component installed in ~/Library/Audio/Plug-Ins/Components)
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
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <CoreAudioKit/CoreAudioKit.h>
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

static void clickCG (NSPoint screen)
{
    const CGPoint p = toCG (screen);
    CGEventRef move = CGEventCreateMouseEvent (nullptr, kCGEventMouseMoved, CGPointMake (p.x - 20, p.y - 20), kCGMouseButtonLeft);
    CGEventPost (kCGHIDEventTap, move); CFRelease (move); pump (0.1);
    move = CGEventCreateMouseEvent (nullptr, kCGEventMouseMoved, p, kCGMouseButtonLeft);
    CGEventPost (kCGHIDEventTap, move); CFRelease (move); pump (0.15);
    CGEventRef down = CGEventCreateMouseEvent (nullptr, kCGEventLeftMouseDown, p, kCGMouseButtonLeft);
    CGEventPost (kCGHIDEventTap, down); CFRelease (down); pump (0.1);
    CGEventRef up = CGEventCreateMouseEvent (nullptr, kCGEventLeftMouseUp, p, kCGMouseButtonLeft);
    CGEventPost (kCGHIDEventTap, up); CFRelease (up);
}

static void clickNS (NSPoint screen)
{
    const NSInteger number = [NSWindow windowNumberAtPoint:screen belowWindowWithWindowNumber:0];
    NSWindow* target = [NSApp windowWithWindowNumber:number];
    if (target == nil) { say ("  ns: no window of ours under the point (window %ld)", (long) number); return; }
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

    NSView* root = [[NSView alloc] initWithFrame:NSMakeRect (0, 0, vs.width, vs.height + header)];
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

    // centres of the first three Swell tabs at 100%: 671 points is the panel's design height
    const CGFloat s = NSHeight ([view bounds]) / 671.0;
    const NSPoint tabs[] = { { 55 * s, 134 * s }, { 104 * s, 134 * s }, { 153 * s, 134 * s } };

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
    snapshot (window, label);
    result (label, hits == 3, std::to_string (hits) + "/3 clicks reached the plugin (" + detail + ")");
    if (method == "cg")
        result (label, drawn == 3, std::to_string (drawn) + "/3 clicked tabs changed on screen (pixels changed around the tab: " + drawDetail + ")", "au-draw-");

    [view removeFromSuperview];
    [window close];
    if (mainWindow) [mainWindow close];
    pump (1.0);
}

int main (int argc, char** argv)
{
    @autoreleasepool
    {
        if (argc > 1) outDir = argv[1];
        results = fopen ((outDir + "/results.txt").c_str(), "a");
        [NSApplication sharedApplication];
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
        say ("accessibility trust (needed by cg clicks): %d", (int) AXIsProcessTrusted());

        for (const char* variant : { "window", "logic" })
            for (const char* method : { "cg", "ns" })
                runVariant ([au] { return makePluginView (au); }, [au] { return readParams (au); },
                            [au] (AudioUnitParameterID id) { return paramName (au, id); }, variant, method);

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
        // Diagnostics builds (-DSSO25_MAC_RENDER_DIAG=ON) read how to hand frames to the screen from
        // this file when a panel opens; the Logic-like out-of-process window is tried with each way
        auto setPresentMode = [] (int mode)
        {
            if (FILE* f = fopen ("/tmp/sso25_present_mode", "w")) { fprintf (f, "%d\n", mode); fclose (f); }
        };
        setPresentMode (0);
        // each way several times: whether the panel reaches the screen out of process varies from run to run
        const char* repeatsText = getenv ("SSO25_PRESENT_REPEATS");
        const int presentRepeats = repeatsText != nullptr ? std::max (1, atoi (repeatsText)) : 1;
        for (bool outOfProcess : { false, true })
        for (const char* variant : { "logic", "window" })
        for (int presentMode : { 0, 4, 6 })
        for (int repeat = 0; repeat < (outOfProcess ? presentRepeats : 1); ++repeat)
        {
            if (presentMode != 0 && ! (outOfProcess && std::string (variant) == "logic")) continue;
            setPresentMode (presentMode);
            countsAsResult = (! outOfProcess || outOfProcessCounts) && presentMode == 0 && repeat == 0;
            // a new instance for each window, as a host opening a plugin
            const std::string prefix = std::string (outOfProcess ? "out-of-process-" : "auaudiounit-")
                                     + (presentMode != 0 ? "present" + std::to_string (presentMode) + "-" : "")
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

        if (results) fclose (results);
    }
    return 0;
}
