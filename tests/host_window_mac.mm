// tests/host_window.h on the Mac: the test DAW's windows are Cocoa windows, its mouse is the window
// server's (CGEventPost, as a user's mouse), its pictures come from screencapture.
#import <Cocoa/Cocoa.h>
#include <mach/mach.h>
#include <dlfcn.h>
#include <cmath>
#include <map>
#include <vector>
#include "host_window.h"

// y counts from the top, as in the other systems' windows
@interface SsoTestTopView : NSView
@end
@implementation SsoTestTopView
- (BOOL) isFlipped { return YES; }
@end

// a DAW's plugin window may be larger than the screen (macOS otherwise pushes a titled window back onto it)
@interface SsoTestWindow : NSWindow
@end
@implementation SsoTestWindow
- (NSRect) constrainFrameRect: (NSRect) r toScreen: (NSScreen*) s { return r; }
- (BOOL) canBecomeKeyWindow { return YES; }
- (BOOL) canBecomeMainWindow { return YES; }
@end

static NSView* view (HostWin x) { return (__bridge NSView*) x; }
static std::map<void*, NSWindow*>& windows() { static std::map<void*, NSWindow*> w; return w; }
static double screenHeight() { return NSMaxY ([[[NSScreen screens] firstObject] frame]); }

static void startApp()
{
    static bool started = false;
    if (started) return;
    started = true;
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy: NSApplicationActivationPolicyRegular];
    [NSApp finishLaunching];
    [NSApp activateIgnoringOtherApps: YES];
    // the screen of a test machine can be too small to move a DAW's window around: the largest it can show,
    // for as long as this program runs
    const CGDirectDisplayID d = CGMainDisplayID();
    if (CGDisplayPixelsWide (d) < 1600)
        if (NSArray* modes = CFBridgingRelease (CGDisplayCopyAllDisplayModes (d, nullptr)))
        {
            CGDisplayModeRef best = nullptr;
            for (id m in modes)
            {
                auto* mode = (__bridge CGDisplayModeRef) m;
                if (CGDisplayModeIsUsableForDesktopGUI (mode) && CGDisplayModeGetWidth (mode) <= 2600
                    && (best == nullptr || CGDisplayModeGetWidth (mode) > CGDisplayModeGetWidth (best))) best = mode;
            }
            if (best != nullptr && CGDisplayModeGetWidth (best) > CGDisplayPixelsWide (d)) CGDisplaySetDisplayMode (d, best, nullptr);
        }
}

bool haveScreen() { return [[NSScreen screens] count] > 0; }

void pumpWindows()
{
    startApp();
    for (int i = 0; i < 200; ++i)
    {
        @autoreleasepool
        {
            NSEvent* e = [NSApp nextEventMatchingMask: NSEventMaskAny untilDate: [NSDate distantPast] inMode: NSDefaultRunLoopMode dequeue: YES];
            if (e == nil) break;
            [NSApp sendEvent: e];
        }
    }
    @autoreleasepool { while (CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.0, true) == kCFRunLoopRunHandledSource) {} }
}

static NSWindow* makeWindow (int x, int y, int w, int h, NSView* content)
{
    startApp();
    NSWindow* win = [[SsoTestWindow alloc] initWithContentRect: NSMakeRect (x, screenHeight() - y - h, w, h)
                                                     styleMask: NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable
                                                       backing: NSBackingStoreBuffered defer: NO];
    [win setReleasedWhenClosed: NO];
    [win setAnimationBehavior: NSWindowAnimationBehaviorNone];
    [content setFrame: NSMakeRect (0, 0, w, h)];
    [win setContentView: content];
    [win makeKeyAndOrderFront: nil];
    windows()[(__bridge void*) content] = win;
    pumpWindows();
    return win;
}

HostWin makeHostWin (uint32_t w, uint32_t h)
{
    @autoreleasepool
    {
        // ZOO_FLIPPED=1: a host whose views count y from the top (as some do) instead of Cocoa's own way
        NSView* v = getenv ("ZOO_FLIPPED") ? [[SsoTestTopView alloc] init] : [[NSView alloc] init];
        makeWindow (40, 60, (int) std::max (1u, w), (int) std::max (1u, h), v);
        return (__bridge void*) v;
    }
}

HostWin dawTop (int x, int y, int w, int h)
{
    @autoreleasepool { NSView* v = [[SsoTestTopView alloc] init]; makeWindow (x, y, w, h, v); return (__bridge void*) v; }
}

void destroyHostWin (HostWin x)
{
    @autoreleasepool
    {
        auto it = windows().find (x);
        if (it == windows().end()) { [view (x) removeFromSuperview]; return; }
        NSWindow* w = it->second; windows().erase (it);
        [w setContentView: [[NSView alloc] init]];
        [w close];
    }
    pumpWindows();
}

HostWin dawArea (HostWin top, int x, int y, int w, int h)
{
    @autoreleasepool
    {
        NSView* a = [[NSView alloc] initWithFrame: NSMakeRect (x, y, w, h)];
        [view (top) addSubview: a];
        pumpWindows();
        return (__bridge void*) a;
    }
}

void resizeHostWin (HostWin x, uint32_t w, uint32_t h)
{
    @autoreleasepool
    {
        auto it = windows().find (x);
        if (it == windows().end()) { [view (x) setFrameSize: NSMakeSize (w, h)]; return; }   // an area inside a DAW's window
        NSWindow* win = it->second;
        const NSRect was = [win contentRectForFrameRect: [win frame]];
        [win setFrame: [win frameRectForContentRect: NSMakeRect (was.origin.x, NSMaxY (was) - h, w, h)] display: YES];
    }
}

void dawMoveTop (HostWin top, int x, int y)
{
    NSWindow* win = windows()[top]; const NSRect was = [win contentRectForFrameRect: [win frame]];
    [win setFrame: [win frameRectForContentRect: NSMakeRect (x, screenHeight() - y - was.size.height, was.size.width, was.size.height)] display: YES];
    pumpWindows();
}
void dawMoveArea (HostWin area, int x, int y) { [view (area) setFrameOrigin: NSMakePoint (x, y)]; pumpWindows(); }
void dawAreaInto (HostWin area, HostWin top, int x, int y)
{
    NSView* a = view (area);
    [a removeFromSuperview]; [a setFrameOrigin: NSMakePoint (x, y)]; [view (top) addSubview: a];
    pumpWindows();
}

Sz hostSize (HostWin x) { const NSRect b = [view (x) bounds]; return { (int) std::lround (b.size.width), (int) std::lround (b.size.height) }; }

Sz childSize (HostWin x)
{
    NSView* v = view (x); Sz s;
    for (NSView* c in [v subviews])
        if (! [c isHidden] && [c frame].size.width > 0)
        {
            const NSRect f = [c frame];
            s = { (int) std::lround (f.size.width), (int) std::lround (f.size.height), (int) std::lround (f.origin.x),
                  (int) std::lround ([v isFlipped] ? f.origin.y : [v bounds].size.height - NSMaxY (f)) };
        }
    return s;
}

std::pair<int, int> screenPos (HostWin x)
{
    NSView* v = view (x);
    const NSRect r = [[v window] convertRectToScreen: [v convertRect: [v bounds] toView: nil]];
    return { (int) std::lround (r.origin.x), (int) std::lround (screenHeight() - NSMaxY (r)) };
}

Sz screenSize()
{
    const NSRect f = [[[NSScreen screens] firstObject] frame], v = [[[NSScreen screens] firstObject] visibleFrame];
    return { (int) f.size.width, (int) (f.size.height - (v.origin.y - f.origin.y)) };   // the Dock covers the bottom
}

void focusHost (HostWin x) { NSWindow* w = [view (x) window]; [w makeKeyWindow]; [w makeFirstResponder: nil]; pumpWindows(); }
void focusPlugin (HostWin x) { NSView* v = view (x); if ([[v subviews] count] > 0) [[v window] makeFirstResponder: [[v subviews] lastObject]]; pumpWindows(); }

bool mouseCan() { return CGPreflightPostEventAccess(); }
static void post (CGEventType type, int x, int y, CGMouseButton button = kCGMouseButtonLeft)
{
    CGEventRef e = CGEventCreateMouseEvent (nullptr, type, CGPointMake (x, y), button);
    if (type != kCGEventMouseMoved) CGEventSetIntegerValueField (e, kCGMouseEventClickState, 1);
    CGEventPost (kCGHIDEventTap, e); CFRelease (e);
}
void mouseTo (int x, int y, bool dragging) { post (dragging ? kCGEventLeftMouseDragged : kCGEventMouseMoved, x, y); }
void mouseButton (int x, int y, bool down, int button)
{
    if (button == 3) post (down ? kCGEventRightMouseDown : kCGEventRightMouseUp, x, y, kCGMouseButtonRight);
    else post (down ? kCGEventLeftMouseDown : kCGEventLeftMouseUp, x, y);
}

double panelSpread (HostWin x, const char* picture)
{
    @autoreleasepool
    {
        NSWindow* w = [view (x) window]; if (w == nil) return -1.0;
        NSString* file = picture ? [NSString stringWithUTF8String: picture]
                                 : [NSTemporaryDirectory() stringByAppendingPathComponent: [NSString stringWithFormat: @"sso25-%d.png", getpid()]];
        if (system ([[NSString stringWithFormat: @"/usr/sbin/screencapture -x -o -l%ld '%@' 2>/dev/null", (long) [w windowNumber], file] UTF8String]) != 0) return -1.0;
        NSBitmapImageRep* rep = [NSBitmapImageRep imageRepWithData: [NSData dataWithContentsOfFile: file]];
        if (! picture) [[NSFileManager defaultManager] removeItemAtPath: file error: nil];
        if (rep == nil) return -1.0;
        // the picture has the title bar on top; only the plugin's part counts
        const double scale = (double) [rep pixelsWide] / [w frame].size.width;
        const Sz area = hostSize (x); const auto at = screenPos (x);
        const int left = (int) ((at.first - [w frame].origin.x) * scale), top = (int) ((at.second - (screenHeight() - NSMaxY ([w frame]))) * scale);
        const int wide = (int) (area.w * scale), high = (int) (area.h * scale);
        double least = 1e9;
        for (int q = 0; q < 4; ++q)   // each quarter on its own: a panel drawn into one corner leaves the others flat
        {
            double sum = 0, sq = 0; int n = 0;
            for (int j = 2; j < high / 2 - 2; j += 7)
                for (int i = 2; i < wide / 2 - 2; i += 7)
                {
                    const int px = left + i + (q % 2) * wide / 2, py = top + j + (q / 2) * high / 2;
                    if (px < 0 || py < 0 || px >= [rep pixelsWide] || py >= [rep pixelsHigh]) continue;
                    NSColor* c = [[rep colorAtX: px y: py] colorUsingColorSpace: [NSColorSpace genericRGBColorSpace]];
                    const double l = 100.0 * (0.299 * [c redComponent] + 0.587 * [c greenComponent] + 0.114 * [c blueComponent]);
                    sum += l; sq += l * l; ++n;
                }
            if (n > 0) least = std::min (least, std::sqrt (std::max (0.0, sq / n - sum / n * (sum / n))));
        }
        return least > 1e8 ? -1.0 : least;
    }
}

double memoryMB()   // what Activity Monitor calls "Memory"
{
    task_vm_info_data_t i {}; mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
    return task_info (mach_task_self(), TASK_VM_INFO, (task_info_t) &i, &n) == KERN_SUCCESS ? i.phys_footprint / 1048576.0 : 0.0;
}

bool enterBundle (const char* binaryInBundle, void* lib, bool enter)
{
    @autoreleasepool
    {
        if (! enter) { auto out = (bool (*)()) dlsym (lib, "bundleExit"); return out == nullptr || out(); }
        NSString* bundle = [[[[NSString stringWithUTF8String: binaryInBundle] stringByDeletingLastPathComponent] stringByDeletingLastPathComponent] stringByDeletingLastPathComponent];
        static CFBundleRef ref = nullptr;   // stays for as long as the plugin is loaded
        if (ref == nullptr) ref = CFBundleCreate (nullptr, (__bridge CFURLRef) [NSURL fileURLWithPath: bundle]);
        auto in = (bool (*)(CFBundleRef)) dlsym (lib, "bundleEntry");
        return in != nullptr && ref != nullptr && in (ref);
    }
}
