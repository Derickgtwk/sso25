# SSO-25: saving a preset must never pick a place by itself (a Cubase user on macOS found a preset
# written into Cubase's "Auto Saves" folder, by a save window hidden behind the plugin window).
# Patches YUP's file chooser so that the window opens in the folder SSO-25 asks for (also when the
# suggested file does not exist yet), with the name typed in, and in front of the host's windows.
# All platforms' files are patched on every build, so the Linux CI also checks the anchors.
#   in: sso25_yup_src (YUP source folder); sso25_patch from cmake/sso25_yup_patches.cmake

set (sso25_fc "${sso25_yup_src}/modules/yup_gui_dialogs")

# all platforms: keep a suggested file that exists (YUP turned it into its folder, losing the name)
sso25_patch ("${sso25_fc}/dialogs/yup_FileChooser.cpp" "SSO25_FILE_CHOOSER"
[=[    else if (startingFile.existsAsFile())
    {
        startingFile = startingFile.getParentDirectory();
    }
]=]
[=[    // SSO25_FILE_CHOOSER: a suggested file is kept, each platform opens its folder with the name typed in
]=])

# macOS
sso25_patch ("${sso25_fc}/native/yup_FileChooser_mac.mm" "SSO25_FILE_CHOOSER"
[=[//==============================================================================
void FileChooser::showPlatformDialog(]=]
"#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_file_chooser_mac.inl\" // SSO25_FILE_CHOOSER

//==============================================================================
void FileChooser::showPlatformDialog("
"static NSArray<UTType*>* createAllowedContentTypes("
"API_AVAILABLE (macos (11.0)) static NSArray<UTType*>* createAllowedContentTypes("
[=[        NSArray<UTType*>* allowedTypes = createAllowedContentTypes(filters);
        if (allowedTypes != nil)
        {
            [panel setAllowedContentTypes:allowedTypes];
            [panel setAllowsOtherFileTypes:NO];
        }
]=]
[=[        sso25_allowOnly (panel, filters);
]=]
[=[        NSArray<UTType*>* allowedTypes = createAllowedContentTypes(filters);
        if (allowedTypes != nil && canChooseFiles)
        {
            [panel setAllowedContentTypes:allowedTypes];
            [panel setAllowsOtherFileTypes:NO];
        }
]=]
[=[        if (canChooseFiles)
            sso25_allowOnly (panel, filters);
]=]
[=[        if (startingFile.exists())
        {
            if (startingFile.isDirectory())
            {
                [panel setDirectoryURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:startingFile.getFullPathName().toUTF8()]]];
            }
            else
            {
                [panel setDirectoryURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:startingFile.getParentDirectory().getFullPathName().toUTF8()]]];
                [panel setNameFieldStringValue:[NSString stringWithUTF8String:startingFile.getFileName().toUTF8()]];
            }
        }
]=]
[=[        sso25_startPanelAt (panel, startingFile, true);
]=]
[=[        if (startingFile.exists())
            [panel setDirectoryURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:startingFile.getFullPathName().toUTF8()]]];
]=]
[=[        sso25_startPanelAt (panel, startingFile, false);
]=]
[=[        [panel beginWithCompletionHandler:]=]
[=[        sso25_raisePanel (panel);
        [panel beginWithCompletionHandler:]=]
[=[        }];
    }
    else
]=]
[=[        }];
        sso25_bringToFront (panel);
    }
    else
]=]
[=[        }];
    }
}
]=]
[=[        }];
        sso25_bringToFront (panel);
    }
}
]=])

# Windows
sso25_patch ("${sso25_fc}/native/yup_FileChooser_windows.cpp" "SSO25_FILE_CHOOSER"
[=[class FileChooser::FileChooserImpl
{
public:]=]
"#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_file_chooser_win.inl\" // SSO25_FILE_CHOOSER

class FileChooser::FileChooserImpl
{
public:
    HWND sso25_owner = nullptr;
"
[=[                    pFileSave->SetFileTypeIndex (1);
                }
]=]
[=[                    pFileSave->SetFileTypeIndex (1);
                }
                if (const auto ext = sso25_defaultExtension (fileChooser.filters); ext.isNotEmpty())
                    pFileSave->SetDefaultExtension (ext.toWideCharPointer());
]=]
[=[                if (SHCreateItemFromParsingName_ && fileChooser.startingFile.exists())
                {
                    IShellItem* psi = nullptr;
                    File dirToUse = fileChooser.startingFile.isDirectory() ? fileChooser.startingFile : fileChooser.startingFile.getParentDirectory();
]=]
[=[                if (SHCreateItemFromParsingName_)
                {
                    IShellItem* psi = nullptr;
                    File dirToUse = sso25_existingDirFor (fileChooser.startingFile);
]=]
[=[                if (fileChooser.startingFile.existsAsFile())
                    pFileSave->SetFileName (]=]
[=[                if (! fileChooser.startingFile.isDirectory() && fileChooser.startingFile.getFileName().isNotEmpty())
                    pFileSave->SetFileName (]=]
[=[                if (SHCreateItemFromParsingName_ && fileChooser.startingFile.exists())
                {
                    IShellItem* psi = nullptr;
                    hr = SHCreateItemFromParsingName_ (fileChooser.startingFile.getFullPathName().toWideCharPointer(),]=]
[=[                if (SHCreateItemFromParsingName_)
                {
                    IShellItem* psi = nullptr;
                    hr = SHCreateItemFromParsingName_ (sso25_existingDirFor (fileChooser.startingFile).getFullPathName().toWideCharPointer(),]=]
[=[Show (NULL)]=]
[=[Show (sso25_owner)]=]
[=[    impl = std::make_unique<FileChooserImpl> (*this, std::move (callback), isSave, canChooseFiles, canChooseDirectories, allowsMultipleSelection, warnAboutOverwrite);
]=]
[=[    impl = std::make_unique<FileChooserImpl> (*this, std::move (callback), isSave, canChooseFiles, canChooseDirectories, allowsMultipleSelection, warnAboutOverwrite);
    impl->sso25_owner = sso25_ownerWindow();
]=])

# Linux (zenity): a suggested file whose folder is missing would open zenity in its working folder
sso25_patch ("${sso25_fc}/native/yup_FileChooser_linux.cpp" "SSO25_FILE_CHOOSER"
[=[    // A trailing separator makes zenity open inside a directory instead of selecting it in its parent
]=]
[=[    // SSO25_FILE_CHOOSER: never let zenity start in the host's working folder
    if (! startingFile.isDirectory() && ! startingFile.getParentDirectory().isDirectory())
        startingFile = File::getSpecialLocation (File::userHomeDirectory);

    // A trailing separator makes zenity open inside a directory instead of selecting it in its parent
]=])
