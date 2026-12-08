// SSO-25 patch of YUP's macOS file chooser (SSO25_FILE_CHOOSER), included by cmake/sso25_file_chooser.cmake.
// A Cubase user found a preset saved into Cubase's own "Auto Saves" folder, by a save window that had
// opened behind the plugin window: YUP gave the panel no folder when the suggested file did not exist
// yet, so macOS opened it where the host last saved, and the panel stayed at the normal window level.

static File sso25_existingDirFor (const File& f)
{
    if (f.isDirectory())
        return f;
    if (f != File() && f.getParentDirectory().isDirectory())
        return f.getParentDirectory();
    const auto docs = File::getSpecialLocation (File::userDocumentsDirectory);
    return docs.isDirectory() ? docs : File::getSpecialLocation (File::userHomeDirectory);
}

static void sso25_startPanelAt (NSSavePanel* panel, const File& f, bool withName)
{
    const auto dir = sso25_existingDirFor (f);
    [panel setDirectoryURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:dir.getFullPathName().toUTF8()] isDirectory:YES]];
    if (withName && ! f.isDirectory() && f.getFileName().isNotEmpty())
        [panel setNameFieldStringValue:[NSString stringWithUTF8String:f.getFileName().toUTF8()]];
}

// above every window of the host (plugin windows often float above the normal level)
static void sso25_raisePanel (NSSavePanel* panel)
{
    NSWindowLevel level = NSModalPanelWindowLevel;
    for (NSWindow* w in [NSApp windows])
        if (w != panel && [w isVisible] && [w level] > level)
            level = [w level];
    [panel setLevel:level];
}

static void sso25_bringToFront (NSSavePanel* panel)
{
    [panel makeKeyAndOrderFront:nil];
}
