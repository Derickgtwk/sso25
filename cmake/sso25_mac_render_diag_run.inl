// SSO-25 (included into SDLComponentNative::run() by cmake/sso25_mac_render_diag.cmake, only with
// -DSSO25_MAC_RENDER_DIAG=ON): once a second, how many frames the panel drew and how its window stands.
#if YUP_MAC
{
    static thread_local int sso25Painted = 0, sso25Loops = 0, sso25Lines = 0;
    static thread_local double sso25Since = 0.0;
    ++sso25Loops;
    if (didPaint)
        ++sso25Painted;
    const double sso25Now = yup::Time::getMillisecondCounterHiRes();
    if (sso25Since == 0.0)
        sso25Since = sso25Now;
    if (sso25Now - sso25Since >= 1000.0 && sso25Lines < 300)
    {
        ++sso25Lines;
        NSWindow* w = (__bridge NSWindow*) getNativeWindowHandle (window);
        const NSRect f = w != nil ? [w frame] : NSZeroRect;
        CALayer* sso25Layer = w != nil ? [[w contentView] layer] : nil;
        os_log (OS_LOG_DEFAULT, "SSO25DIAG run: screen %{public}s, display sync %d", w != nil && [w screen] != nil ? [[[[w screen] deviceDescription][@"NSScreenNumber"] description] UTF8String] : "none",
                (int) ([sso25Layer isKindOfClass:[CAMetalLayer class]] && ((CAMetalLayer*) sso25Layer).displaySyncEnabled));
        os_log (OS_LOG_DEFAULT, "SSO25DIAG run: layer %{public}s %.0fx%.0f in window %d", sso25Layer != nil ? [NSStringFromClass ([sso25Layer class]) UTF8String] : "none",
                sso25Layer != nil ? sso25Layer.bounds.size.width : 0.0, sso25Layer != nil ? sso25Layer.bounds.size.height : 0.0, (int) (sso25Layer != nil && [[w contentView] window] == w));
        os_log (OS_LOG_DEFAULT, "SSO25DIAG run: painted %d of %d frames, visible %d onActiveSpace %d occlusionVisible %d window #%ld parent #%ld frame %.0f,%.0f %.0fx%.0f",
                sso25Painted, sso25Loops, (int) (w != nil && [w isVisible]), (int) (w != nil && [w isOnActiveSpace]),
                (int) (w != nil && ([w occlusionState] & NSWindowOcclusionStateVisible) != 0),
                (long) (w != nil ? [w windowNumber] : 0), (long) (w != nil ? [[w parentWindow] windowNumber] : 0),
                NSMinX (f), NSMinY (f), NSWidth (f), NSHeight (f));
        sso25Painted = 0;
        sso25Loops = 0;
        sso25Since = sso25Now;
    }
}
#endif
