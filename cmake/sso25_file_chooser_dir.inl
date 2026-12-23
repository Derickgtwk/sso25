// SSO-25 patch of YUP's file choosers (SSO25_FILE_CHOOSER), included by the Windows and the macOS part.
// The folder a window opens in: the suggested one, the suggested file's (also when the file does not
// exist yet), or the user's documents. Never where the host last saved.

static File sso25_existingDirFor (const File& f)
{
    if (f.isDirectory())
        return f;
    if (f != File() && f.getParentDirectory().isDirectory())
        return f.getParentDirectory();
    const auto docs = File::getSpecialLocation (File::userDocumentsDirectory);
    return docs.isDirectory() ? docs : File::getSpecialLocation (File::userHomeDirectory);
}
