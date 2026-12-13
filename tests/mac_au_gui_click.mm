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
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <CoreAudioKit/CoreAudioKit.h>
#include <cstdio>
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

static void result (const std::string& label, bool ok, const std::string& detail)
{
    std::string line = "RESULT au-click-" + label + (ok ? " PASS " : (countsAsResult ? " FAIL " : " INFO (not counted on Intel) ")) + detail;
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

    int hits = 0;
    std::string detail;
    int i = 0;
    for (auto t : tabs)
    {
        const NSPoint screen = screenPoint (view, t);
        const NSInteger under = [NSWindow windowNumberAtPoint:screen belowWindowWithWindowNumber:0];
        auto before = read();
        if (method == "cg") clickCG (screen); else clickNS (screen);
        pump (0.8);
        auto after = read();
        const auto c = changes (nameOf, before, after);
        say ("  click %d at view %.0f,%.0f (screen %.0f,%.0f, window #%ld under it): %s", ++i, t.x, t.y, screen.x, screen.y,
             (long) under, c.empty() ? "nothing changed" : c.c_str());
        if (! c.empty()) ++hits;
        detail += (detail.empty() ? "" : "; ") + std::string (c.empty() ? "no change" : c);
        if (i == 1) dumpWindows ("after first click");
    }
    snapshot (window, label);
    result (label, hits == 3, std::to_string (hits) + "/3 clicks reached the plugin (" + detail + ")");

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
        for (bool outOfProcess : { false, true })
        for (const char* variant : { "window", "logic" })
        {
            countsAsResult = ! outOfProcess || outOfProcessCounts;
            // a new instance for each window, as a host opening a plugin
            const std::string prefix = outOfProcess ? "out-of-process-" : "auaudiounit-";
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
