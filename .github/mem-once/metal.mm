// The same kind of window without the plugin: is it the graphics driver that keeps the memory?
#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <mach/mach.h>
static double mb() { task_vm_info_data_t i; mach_msg_type_number_t c = TASK_VM_INFO_COUNT; task_info (mach_task_self(), TASK_VM_INFO, (task_info_t) &i, &c); return i.phys_footprint / 1048576.0; }
static void pump (double s) { NSDate* end = [NSDate dateWithTimeIntervalSinceNow: s]; while ([end timeIntervalSinceNow] > 0) @autoreleasepool { [[NSRunLoop currentRunLoop] runMode: NSDefaultRunLoopMode beforeDate: [NSDate dateWithTimeIntervalSinceNow: 0.01]]; } }
int main (int argc, char** argv)
{
    const bool oneQueue = argc > 1; [NSApplication sharedApplication]; [NSApp setActivationPolicy: NSApplicationActivationPolicyAccessory];
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice(); id<MTLCommandQueue> kept = [dev newCommandQueue];
    printf ("%s, %s\n", dev.name.UTF8String, oneQueue ? "one queue for all windows" : "a queue for each window");
    NSWindow* host = [[NSWindow alloc] initWithContentRect: NSMakeRect (50, 50, 1200, 750) styleMask: NSWindowStyleMaskTitled backing: NSBackingStoreBuffered defer: NO];
    host.releasedWhenClosed = NO; [host orderFront: nil];
    for (int n = 1; n <= 42; ++n)
    {
        @autoreleasepool
        {
            NSWindow* w = [[NSWindow alloc] initWithContentRect: NSMakeRect (50, 50, 1200, 750) styleMask: NSWindowStyleMaskBorderless backing: NSBackingStoreBuffered defer: NO];
            w.releasedWhenClosed = NO; CAMetalLayer* l = [CAMetalLayer layer]; l.device = dev; l.pixelFormat = MTLPixelFormatBGRA8Unorm; l.drawableSize = CGSizeMake (1200, 750);
            w.contentView.wantsLayer = YES; w.contentView.layer = l; [host addChildWindow: w ordered: NSWindowAbove];
            id<MTLCommandQueue> q = oneQueue ? kept : [dev newCommandQueue];
            for (int f = 0; f < 12; ++f) @autoreleasepool
            {
                id<CAMetalDrawable> d = [l nextDrawable]; if (d == nil) { pump (0.05); continue; }
                MTLRenderPassDescriptor* p = [MTLRenderPassDescriptor renderPassDescriptor]; p.colorAttachments[0].texture = d.texture; p.colorAttachments[0].loadAction = MTLLoadActionClear;
                p.colorAttachments[0].clearColor = MTLClearColorMake (f / 12.0, 0.5, 0.2, 1); p.colorAttachments[0].storeAction = MTLStoreActionStore;
                id<MTLCommandBuffer> b = [q commandBuffer]; [[b renderCommandEncoderWithDescriptor: p] endEncoding]; [b presentDrawable: d]; [b commit]; pump (0.03);
            }
            [host removeChildWindow: w]; [w close];
        }
        pump (0.05);
        if (n % 12 == 6) { printf ("  %d openings: %.1f MB, GPU objects %.1f MB\n", n, mb(), dev.currentAllocatedSize / 1048576.0); fflush (stdout); }
    }
    return 0;
}
