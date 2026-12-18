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
        default:
            [presentCommandBuffer presentDrawable:drawable];
            [presentCommandBuffer commit];
            break;
    }
}
