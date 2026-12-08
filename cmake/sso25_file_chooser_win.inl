// SSO-25 patch of YUP's Windows file chooser (SSO25_FILE_CHOOSER), included by cmake/sso25_file_chooser.cmake.
// YUP gave the dialog no folder when the suggested file did not exist yet (Windows then opens where
// the host last saved) and no owner window (so it could open behind the DAW and the plugin window).

static File sso25_existingDirFor (const File& f)
{
    if (f.isDirectory())
        return f;
    if (f != File() && f.getParentDirectory().isDirectory())
        return f.getParentDirectory();
    const auto docs = File::getSpecialLocation (File::userDocumentsDirectory);
    return docs.isDirectory() ? docs : File::getSpecialLocation (File::userHomeDirectory);
}

// the window the user clicked in (the DAW's or the plugin's), taken on the message thread before the
// dialog thread starts: the dialog is then modal to it and always in front of it
static HWND sso25_ownerWindow()
{
    HWND w = GetActiveWindow();
    if (w == nullptr)
        w = GetForegroundWindow();
    if (w == nullptr)
        return nullptr;
    DWORD pid = 0;
    GetWindowThreadProcessId (w, &pid);
    if (pid != GetCurrentProcessId())
        return nullptr;
    HWND root = GetAncestor (w, GA_ROOT);
    return root != nullptr ? root : w;
}

// "*.fxp" -> "fxp": a name typed without extension gets it in the dialog, which then warns about overwriting
static String sso25_defaultExtension (const String& filters)
{
    auto first = StringArray::fromTokens (filters, ";,", String())[0].trim();
    if (first.startsWith ("*."))
        first = first.substring (2);
    return first.containsAnyOf ("*?") ? String() : first;
}
