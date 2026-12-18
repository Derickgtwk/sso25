// SSO-25 diagnostics only (-DSSO25_MAC_RENDER_DIAG=ON): ways of handing a Metal frame to the screen,
// tried one by one by tests/mac_au_gui_click.mm (it writes the mode to /tmp/sso25_present_mode before
// each panel opens). Included into the Metal context's end() in place of present + commit.
{
    const int mode = sso25PresentMode;
    id<CAMetalDrawable> drawable = currentFrameSurface;
    CAMetalLayer* layer = swapchain;
    switch (mode)
    {
        case 1:  // as now, then flush this thread's Core Animation transaction
            [presentCommandBuffer presentDrawable:drawable];
            [presentCommandBuffer commit];
            [CATransaction flush];
            break;
        case 2:  // present with a Core Animation transaction, committed from this thread
            [presentCommandBuffer commit];
            [presentCommandBuffer waitUntilScheduled];
            [CATransaction begin];
            [drawable present];
            [CATransaction commit];
            [CATransaction flush];
            break;
        case 3:  // as now, then a transaction committed on the main thread
        {
            [presentCommandBuffer presentDrawable:drawable];
            [presentCommandBuffer commit];
            dispatch_async (dispatch_get_main_queue(), ^{
                [CATransaction begin];
                [CATransaction setDisableActions:YES];
                [layer setNeedsLayout];
                [CATransaction commit];
            });
            break;
        }
        case 4:  // no display sync: each frame goes to the screen at once
            if (layer.displaySyncEnabled) layer.displaySyncEnabled = NO;
            [presentCommandBuffer presentDrawable:drawable];
            [presentCommandBuffer commit];
            break;
        case 6:  // as now, and once a second the layer is taken off its view and put back (main thread)
        {
            [presentCommandBuffer presentDrawable:drawable];
            [presentCommandBuffer commit];
            static int sso25Frames = 0;
            if (++sso25Frames % 30 == 0)
                dispatch_async (dispatch_get_main_queue(), ^{
                    if (NSView* v = (NSView*) layer.delegate; [v isKindOfClass:[NSView class]])
                    {
                        [v setLayer:nil];
                        [v setLayer:layer];
                        os_log (OS_LOG_DEFAULT, "SSO25DIAG metal: layer put back on its view");
                    }
                });
            break;
        }
        case 7:  // the Metal layer moved into the host's view tree (the placeholder under the panel window),
                 // the panel window left transparent for the clicks
        {
            [presentCommandBuffer presentDrawable:drawable];
            [presentCommandBuffer commit];
            if (! sso25LayerMoved)
            {
                sso25LayerMoved = true;
                dispatch_async (dispatch_get_main_queue(), ^{
                    NSWindow* panel = nil;
                    for (NSWindow* w in [NSApp windows])
                        if ([[w contentView] layer] == layer) panel = w;
                    NSView* content = [panel contentView];
                    NSWindow* host = [panel parentWindow];
                    if (panel == nil || host == nil)
                    {
                        static int sso25Tells = 0;
                        if (sso25Tells++ < 5) os_log (OS_LOG_DEFAULT, "SSO25DIAG metal: no host window to move the layer to (panel %d, delegate %{public}s)", (int) (panel != nil), [NSStringFromClass ([layer.delegate class]) UTF8String]);
                        sso25LayerMoved = false;
                        return;
                    }
                    // the placeholder: the host view with the panel window's frame on screen and no subviews
                    NSView* found = nil;
                    NSMutableArray* stack = [NSMutableArray arrayWithObject:[host contentView]];
                    while ([stack count] > 0 && found == nil)
                    {
                        NSView* v = [stack lastObject]; [stack removeLastObject];
                        const NSRect r = [host convertRectToScreen:[v convertRect:[v bounds] toView:nil]];
                        if ([[v subviews] count] == 0 && fabs (NSMinX (r) - NSMinX ([panel frame])) < 1 && fabs (NSMaxY (r) - NSMaxY ([panel frame])) < 1
                            && fabs (NSWidth (r) - NSWidth ([panel frame])) < 1)
                            found = v;
                        [stack addObjectsFromArray:[v subviews]];
                    }
                    if (found == nil) { os_log (OS_LOG_DEFAULT, "SSO25DIAG metal: placeholder not found"); return; }
                    [content setLayer:[CALayer layer]];
                    [found setWantsLayer:YES];
                    [found setLayer:layer];
                    [panel setOpaque:NO];
                    [panel setBackgroundColor:[NSColor clearColor]];
                    [panel setIgnoresMouseEvents:NO];
                    os_log (OS_LOG_DEFAULT, "SSO25DIAG metal: layer moved into the host view %{public}s (host window %{public}s)",
                            [NSStringFromClass ([found class]) UTF8String], [NSStringFromClass ([host class]) UTF8String]);
                });
            }
            break;
        }
        default:
            [presentCommandBuffer presentDrawable:drawable];
            [presentCommandBuffer commit];
            break;
    }
}
