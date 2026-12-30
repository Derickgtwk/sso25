# SSO-25: fixes to YUP's CLAP and VST3 wrappers for problems reported by users of 0.8.1
# (included by cmake/sso25_yup_patches.cmake, which defines sso25_patch; sso25_yup_src is the YUP
# checkout).


# CLAP had no plugin window: YUP's CLAP wrapper sized the editor inside it but never itself, so the
# window it put in the DAW's window stayed 0 x 0 (1 x 1 on screen) unless the host happened to call
# set_size. The wrapper now takes the editor's size when it is made, as the VST3 wrapper does.
sso25_patch ("${sso25_clapw}" "SSO25_CLAP_EDITOR_SIZE"
    "        processorEditor->setSize (processorEditor->getConstrainedSize (processorEditor->getInitialSize()).to<float>());\n        addAndMakeVisible (*processorEditor);\n"
    "        processorEditor->setSize (processorEditor->getConstrainedSize (processorEditor->getInitialSize()).to<float>());\n        setSize (processorEditor->getBounds().getSize()); // SSO25_CLAP_EDITOR_SIZE\n        addAndMakeVisible (*processorEditor);\n")

# Crash of the whole DAW (reported in Ableton Live): a host may hand over an output bus it has
# switched off (the Great and Pedal Line outputs, when nothing is routed from them) without
# buffers. Both wrappers read the channels of every bus into one list without looking, and read
# through the null pointer. Buses and channels without buffers are now left out of that list;
# SSO-25 already skips them in its own per-bus outputs.
sso25_patch ("${sso25_vst3w}" "SSO25_NULL_BUSES"
    "                    for (int32 ch = 0; ch < data.outputs[busIdx].numChannels; ++ch)\n                        outputChannelsDouble.push_back (reinterpret_cast<double*> (data.outputs[busIdx].channelBuffers64[mapOutputChannel (data, busIdx, ch)]));\n"
    "                    for (int32 ch = 0; data.outputs[busIdx].channelBuffers64 != nullptr && ch < data.outputs[busIdx].numChannels; ++ch) // SSO25_NULL_BUSES\n                        if (auto* channel = data.outputs[busIdx].channelBuffers64[mapOutputChannel (data, busIdx, ch)])\n                            outputChannelsDouble.push_back (reinterpret_cast<double*> (channel));\n"
    "                    for (int32 ch = 0; ch < data.outputs[busIdx].numChannels; ++ch)\n                        outputChannelsFloat.push_back (reinterpret_cast<float*> (data.outputs[busIdx].channelBuffers32[mapOutputChannel (data, busIdx, ch)]));\n"
    "                    for (int32 ch = 0; data.outputs[busIdx].channelBuffers32 != nullptr && ch < data.outputs[busIdx].numChannels; ++ch)\n                        if (auto* channel = data.outputs[busIdx].channelBuffers32[mapOutputChannel (data, busIdx, ch)])\n                            outputChannelsFloat.push_back (reinterpret_cast<float*> (channel));\n")

sso25_patch ("${sso25_clapw}" "SSO25_NULL_BUSES"
    "                for (uint32_t ch = 0; ch < process->audio_outputs[busIdx].channel_count; ++ch)\n                    wrapper->outputChannelsDouble.push_back (process->audio_outputs[busIdx].data64[ch]);\n"
    "                for (uint32_t ch = 0; process->audio_outputs[busIdx].data64 != nullptr && ch < process->audio_outputs[busIdx].channel_count; ++ch) // SSO25_NULL_BUSES\n                    if (auto* channel = process->audio_outputs[busIdx].data64[ch])\n                        wrapper->outputChannelsDouble.push_back (channel);\n"
    "                for (uint32_t ch = 0; ch < process->audio_outputs[busIdx].channel_count; ++ch)\n                    wrapper->outputChannelsFloat.push_back (process->audio_outputs[busIdx].data32[ch]);\n"
    "                for (uint32_t ch = 0; process->audio_outputs[busIdx].data32 != nullptr && ch < process->audio_outputs[busIdx].channel_count; ++ch)\n                    if (auto* channel = process->audio_outputs[busIdx].data32[ch])\n                        wrapper->outputChannelsFloat.push_back (channel);\n")

# Crash of the whole DAW on a MIDI system exclusive event without data (VST3): the wrapper handed
# the host's pointer to the MIDI buffer without looking, which read the first byte through it.
# Found with the Vst3Host hostfuzz test. Empty SysEx events are now skipped.
sso25_patch ("${sso25_vst3w}" "SSO25_EMPTY_SYSEX"
    "                        if (e.data.type == Vst::DataEvent::kMidiSysEx)\n                            midiBuffer.addEvent"
    "                        if (e.data.type == Vst::DataEvent::kMidiSysEx && e.data.bytes != nullptr && e.data.size > 0) // SSO25_EMPTY_SYSEX\n                            midiBuffer.addEvent")

# The Great and pedal outputs start switched off (owner, 2026-12-11), as on most multi-output
# instruments: the DAW makes one stereo channel, and the others when the user switches them on. A
# host may still hand over buffers for a switched-off output; SSO-25 then gets no channels for it
# (so Line keeps those manuals on the main output, nothing goes silent) and the buffers are cleared.
sso25_patch ("${sso25_vst3w}" "SSO25_INACTIVE_BUSES"
    "    AudioBusBufferView<FloatType> buildVST3OutputBusView (const Vst::ProcessData& data, int32 busIdx)\n    {\n        const auto& outBus = data.outputs[busIdx];\n"
    "    AudioBusBufferView<FloatType> buildVST3OutputBusView (const Vst::ProcessData& data, int32 busIdx)\n    {\n        const auto& outBus = data.outputs[busIdx];\n\n        // SSO25_INACTIVE_BUSES\n        if (busIdx > 0 && busIdx < static_cast<int32> (audioOutputs.size()) && ! audioOutputs[static_cast<size_t> (busIdx)]->isActive())\n        {\n            for (int32 ch = 0; outBus.numChannels > 0 && ch < outBus.numChannels; ++ch)\n            {\n                if constexpr (std::is_same_v<FloatType, double>)\n                {\n                    if (outBus.channelBuffers64 != nullptr && outBus.channelBuffers64[ch] != nullptr)\n                        std::memset (outBus.channelBuffers64[ch], 0, sizeof (double) * static_cast<size_t> (data.numSamples));\n                }\n                else if (outBus.channelBuffers32 != nullptr && outBus.channelBuffers32[ch] != nullptr)\n                    std::memset (outBus.channelBuffers32[ch], 0, sizeof (float) * static_cast<size_t> (data.numSamples));\n            }\n            return { nullptr, static_cast<int> (outBus.numChannels), processor->getBusLayout().getAudioBusRole (busIdx, false) };\n        }\n")
# Hang (or crash) of the whole DAW when a host lets go of the plugin window after the plugin itself:
# the VST3 window kept a plain pointer to the plugin, and when the host released the window last it
# ended the controls' gestures and took the editor apart through that pointer, on freed memory
# (Vst3Zoo editor-careless and teardown-orders reproduce it; VST3 asks hosts to release the window
# first, but some release it late). The editor of every open window is now taken apart while the
# plugin is still there: when the controller is disconnected or terminated, or the plugin destroyed.
sso25_patch ("${sso25_vst3w}" "SSO25_VIEW_OUTLIVES"
    "        : Vst::EditorView (controller, size)\n        , processor (processor)\n    {\n"
    "        : Vst::EditorView (controller, size)\n        , processor (processor)\n    {\n        liveViews().push_back (this); // SSO25_VIEW_OUTLIVES\n"
    "    ~AudioPluginEditorViewVST3()\n    {\n"
    "    // The windows still open, and the editors of those showing a plugin that is about to go away.\n    static std::vector<AudioPluginEditorViewVST3*>& liveViews()\n    {\n        static std::vector<AudioPluginEditorViewVST3*> views;\n        return views;\n    }\n\n    static void dropEditorsOf (AudioProcessor* goingAway)\n    {\n        if (goingAway == nullptr)\n            return;\n        for (auto* view : std::vector<AudioPluginEditorViewVST3*> (liveViews()))\n            if (view->processor == goingAway)\n                view->dropEditor();\n    }\n\n    void dropEditor()\n    {\n        if (editor != nullptr)\n        {\n            endActiveParameterGestures (processor);\n            setVisible (false);\n            removeFromDesktop();\n\n            editor->removeComponentListener (this);\n            editor->setHostContext (nullptr);\n            resizableCorner.reset();\n            removeChildComponent (editor.get());\n            editor.reset();\n        }\n        processor = nullptr;\n    }\n\n    ~AudioPluginEditorViewVST3()\n    {\n        auto& views = liveViews();\n        views.erase (std::remove (views.begin(), views.end(), this), views.end());\n"
    "        removeProcessorListener();\n        processor = nullptr;\n"
    "        removeProcessorListener();\n        AudioPluginEditorViewVST3::dropEditorsOf (processor);\n        processor = nullptr;\n"
    "        endActiveParameterGestures (processor.get());\n        processor.reset();\n"
    "        AudioPluginEditorViewVST3::dropEditorsOf (processor.get());\n        endActiveParameterGestures (processor.get());\n        processor.reset();\n")

# The whole DAW quits (Linux) when a host destroys its own window before closing the plugin's
# (CLAP gui.destroy, or VST3 removed(), after the parent X window is gone; Vst3Zoo editor-parent-gone
# and ClapZoo gui-parent-gone): X11 destroys the plugin's window with its parent, SDL keeps using a
# window that no longer exists (events, focus, hiding, destroying), and Xlib's default error handler
# ends the process. Once a plugin window is embedded in a host window, X errors on the plugin's own
# X connection are ignored, as JUCE plugins do; errors on the host's connections still go to the
# handler that was there before.
sso25_patch ("${sso25_sdlw}" "SSO25_X11_PARENT_GONE"
    "SDLComponentNative::SDLComponentNative (Component& component,"
    "#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_window_helpers.inl\"\n\nSDLComponentNative::SDLComponentNative (Component& component,"
    "    // Start the rendering\n    startRendering();\n"
    "#if YUP_LINUX\n    if (parentWindow != nullptr)\n        sso25FilterPluginX11Errors (window); // SSO25_X11_PARENT_GONE\n#endif\n\n    // Start the rendering\n    startRendering();\n")
# CLAP window that could not be resized (user report on 0.8.2): the host resized the plugin window
# (set_size while its frame was dragged, or after the plugin asked with request_resize), and the
# plugin asked straight back for an older size, so the window jumped back or shrank to 1 x 1. Only the
# plugin sizes a window embedded in a host window; the size events the window system sends for it
# afterwards are echoes of those changes, often of an older one (X11 and Windows deliver them late,
# the first one is for the 1 x 1 the window is created at). They put that old size back on the editor,
# which then told the host. An embedded window now keeps the size the plugin gave it (ClapZoo
# gui-resize).
sso25_patch ("${sso25_sdlw}" "SSO25_EMBEDDED_RESIZE_ECHO"
    "    if (context == nullptr)\n        return;\n\n    component.internalResized (width, height);\n"
    "    if (context == nullptr)\n        return;\n\n    // SSO25_EMBEDDED_RESIZE_ECHO: only the plugin sizes an embedded window, this is an echo of its own change\n    if (parentAttachment != nullptr)\n    {\n        repaint();\n        return;\n    }\n\n    component.internalResized (width, height);\n"
    # the size SDL reports lags behind the last one asked for: after asking A then B then A again
    # quickly, it may still say A and the last change was skipped (the window stayed one step behind)
    "    if (auto currentSize = getSize(); currentSize != newSize)\n    {\n        YUP_MODULE_DBG (GUI_WINDOWING, \"SDL: setSize \""
    "    if (auto currentSize = getSize(); currentSize != newSize || parentAttachment != nullptr)\n    {\n        YUP_MODULE_DBG (GUI_WINDOWING, \"SDL: setSize \"")

# Linux: with the pointer over the panel, the DAW's own keys did nothing (the space bar did not play) in a DAW whose
# window has the keyboard itself: X11 gives a key to the window under the pointer, and SDL listens to all of them. What
# nothing in the panel uses now goes on to the DAW (sso25_window_helpers.inl; ClapZoo gui-daw-keys).
sso25_patch ("${sso25_gui}/component/yup_Component.cpp" "SSO25_X11_KEYS"
    "bool Component::internalKeyDown (const KeyPress& keys, const Point<float>& position)\n{\n    return dispatchKey (keys, position, true);\n}"
    "[[maybe_unused]] static bool sso25KeyTaken = false; // SSO25_X11_KEYS: something in the window used the key just pressed\n\nbool Component::internalKeyDown (const KeyPress& keys, const Point<float>& position)\n{\n    return sso25KeyTaken = dispatchKey (keys, position, true);\n}")
sso25_patch ("${sso25_sdlw}" "SSO25_X11_KEYS"
    "                processEvent ([this, keyPress] { handleKeyDown (keyPress, getCursorPosition()); });\n"
    "            {\n                sso25KeyTaken = false; // SSO25_X11_KEYS\n                processEvent ([this, keyPress] { handleKeyDown (keyPress, getCursorPosition()); });\n#if YUP_LINUX\n                sso25KeyDone (event->key, sso25KeyTaken);\n#endif\n            }\n"
    "                processEvent ([this, keyPress] { handleKeyUp (keyPress, getCursorPosition()); });\n"
    "            {\n                processEvent ([this, keyPress] { handleKeyUp (keyPress, getCursorPosition()); });\n#if YUP_LINUX\n                sso25KeyDone (event->key, false);\n#endif\n            }\n"
    "        parentAttachment = std::make_unique<NativeParentAttachment> (parent, window);\n"
    "        parentAttachment = std::make_unique<NativeParentAttachment> (parent, window);\n#if YUP_LINUX\n        SDL_SetX11EventHook (sso25SeeX11Event, nullptr);\n#endif\n")

# Mac: with the plugin's window in front, the DAW's own keys did nothing (the space bar did not play): the panel is a
# window of its own, glued over the DAW's, so after a click on it the keys come to it, and all of them ended there. A key
# that nothing in the panel uses now goes on to the DAW, up the views that hold the plugin, as from any plugin that is a
# plain view in the DAW's window (tests/mac_au_gui_click.mm, au-keys). Ableton Live sends such a key to the program's main
# window, and the click had made the panel that window: the key came back, was sent again, and Live closed. A panel over a
# DAW's window is now never the main one, and a key the DAW gives back is left there. REAPER takes its keys in the program,
# before any window gets them, and only while a window of its own has the keyboard: there it has it for that moment.
sso25_patch ("${sso25_sdlutil}" "SSO25_HOST_KEYS"
    "class NativeParentAttachment final : private Timer\n{"
    "[[maybe_unused]] static bool sso25KeyUsed = false;   // SSO25_HOST_KEYS: the panel did something with the key just pressed\n#if YUP_MAC\nstatic char sso25HostPlace;                           // the view of the DAW that a plugin window is glued over, kept with the window\n#endif\n\nclass NativeParentAttachment final : private Timer\n{"
    "        [hostView addSubview:placeholder];\n"
    "        [hostView addSubview:placeholder];\n        objc_setAssociatedObject (getNSWindow(), &sso25HostPlace, placeholder, OBJC_ASSOCIATION_RETAIN_NONATOMIC);\n"
    "        if (NSWindow* nsWindow = getNSWindow())\n        {\n            [nsWindow orderOut:nil];\n"
    "        if (NSWindow* nsWindow = getNSWindow())\n        {\n            objc_setAssociatedObject (nsWindow, &sso25HostPlace, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);\n            [nsWindow orderOut:nil];\n"
    "        if (isKeyEvent || type == NSEventTypeFlagsChanged)\n        {\n            Cocoa_HandleKeyEvent (SDL_GetVideoDevice(), event);\n\n            if (isKeyEvent)\n                return;\n        }\n"
    "        if (isKeyEvent || type == NSEventTypeFlagsChanged)\n        {\n            static int withTheDaw = -1;   // the key the DAW has in hand now\n            const int thisKey = isKeyEvent ? [event keyCode] * 2 + (type == NSEventTypeKeyDown ? 1 : 0) : -1;\n            if (isKeyEvent && thisKey == withTheDaw)\n                return;\n\n            sso25KeyUsed = false;\n            Cocoa_HandleKeyEvent (SDL_GetVideoDevice(), event);\n\n            if (isKeyEvent)\n            {\n                static const bool inReaper = [[[NSProcessInfo processInfo] processName] isEqualToString:@\"REAPER\"];\n                static bool passedOn[256] {};   // the keys whose press went to the DAW: letting go of them goes there too\n                NSView* place = objc_getAssociatedObject (self, &sso25HostPlace);\n                bool& passed = passedOn[[event keyCode] & 255];\n                if (place != nil && [place window] != nil && (type == NSEventTypeKeyDown ? ! sso25KeyUsed : passed))\n                {\n                    NSEvent* forHost = [NSEvent keyEventWithType:type location:[event locationInWindow] modifierFlags:[event modifierFlags] timestamp:[event timestamp]\n                                                    windowNumber:[[place window] windowNumber] context:nil characters:[event characters]\n                                     charactersIgnoringModifiers:[event charactersIgnoringModifiers] isARepeat:[event isARepeat] keyCode:[event keyCode]];\n                    const ScopedValueSetter<int> given (withTheDaw, thisKey);\n                    passed = type == NSEventTypeKeyDown;\n                    if (inReaper)\n                    {\n                        [[place window] makeKeyWindow];\n                        [NSApp sendEvent:forHost];\n                        if ([[place window] isKeyWindow])   // not when the key opened or closed a window of the DAW\n                            [self makeKeyWindow];\n                    }\n                    else if (passed)\n                        [place keyDown:forHost];\n                    else\n                        [place keyUp:forHost];\n                }\n                return;\n            }\n        }\n"
    "    class_replaceMethod (sdlWindowClass, @selector (sendEvent:), reinterpret_cast<IMP> (sendEvent), \"v@:@\");\n"
    "    class_replaceMethod (sdlWindowClass, @selector (sendEvent:), reinterpret_cast<IMP> (sendEvent), \"v@:@\");\n\n    // the DAW's own window stays the program's main one while the panel has the keyboard\n    using CanBecomeMainFn = BOOL (*) (id, SEL);\n    const Method mainMethod = class_getInstanceMethod (sdlWindowClass, @selector (canBecomeMainWindow));\n    static const auto originalCanBecomeMain = reinterpret_cast<CanBecomeMainFn> (method_getImplementation (mainMethod));\n    const CanBecomeMainFn canBecomeMain = [] (id self, SEL selector) -> BOOL\n    {\n        return objc_getAssociatedObject (self, &sso25HostPlace) == nil && originalCanBecomeMain (self, selector);\n    };\n    class_replaceMethod (sdlWindowClass, @selector (canBecomeMainWindow), reinterpret_cast<IMP> (canBecomeMain), method_getTypeEncoding (mainMethod));\n")
sso25_patch ("${sso25_sdlw}" "SSO25_HOST_KEYS"
    "    updateKeyModifiers (keys.getModifiers());\n\n    if (Desktop::hasInputFilters() && Desktop::getInstance()->filterKeyDown (component, keys, position))\n        return;\n"
    "    updateKeyModifiers (keys.getModifiers());\n    sso25KeyUsed = true; // SSO25_HOST_KEYS\n\n    if (Desktop::hasInputFilters() && Desktop::getInstance()->filterKeyDown (component, keys, position))\n        return;\n"
    "    if (lastComponentFocused != nullptr)\n        lastComponentFocused->internalKeyDown (keys, position); // TODO: remove position\n    else\n        component.internalKeyDown (keys, position);\n"
    "    sso25KeyUsed = lastComponentFocused != nullptr ? lastComponentFocused->internalKeyDown (keys, position) // TODO: remove position\n                                                   : component.internalKeyDown (keys, position);\n")

# Mac, FL Studio 2026, AU: the panel stood small in the corner of a large black window that covered the DAW. Making the
# window lets the system deliver the events that wait (SDL_PumpEvents), and FL gives the plugin's view its size in one of
# them: the view and the panel took it, the window, which was not ready yet, kept the size from before. It now takes the
# new one as soon as it is there (tests/mac_au_gui_click.mm, au-size).
sso25_patch ("${sso25_yup_src}/modules/yup_gui/component/yup_Component.cpp" "SSO25_SIZE_WHILE_MADE"
    "    native = ComponentNative::createFor (*this, nativeOptions, parent);\n"
    "    const auto sizeBefore = boundsInParent.getSize();\n    native = ComponentNative::createFor (*this, nativeOptions, parent);\n\n    // SSO25_SIZE_WHILE_MADE: the host changed the size while the window was being made (getSize() tells the window's)\n    if (parent != nullptr && native != nullptr && boundsInParent.getSize() != sizeBefore)\n        native->setSize (boundsInParent.getSize().to<int>());\n")

# ... and that size was not the panel's: FL gives the view the 561x410 its own window starts with, and only when it hears
# of the view's size again does it take that for its window, which then stayed small, with the panel shrunk in it. In FL
# the view now keeps the panel's size while the window is being made, and FL's window follows it (au-size-opening).
sso25_patch ("${sso25_yup_src}/modules/yup_audio_plugin_client/au/yup_audio_plugin_client_AU.mm" "SSO25_OPENING_SIZE"
    "        if (editorComponent == nullptr)\n            return size;\n\n        const auto constrained ="
    "        if (editorComponent == nullptr)\n            return size;\n\n        if (makingWindow) // SSO25_OPENING_SIZE\n            return [view frame].size;\n\n        const auto constrained ="
    "        editorComponent->addToDesktop (options, (__bridge void*) view);\n"
    "        {\n            const ScopedValueSetter<bool> scoped (makingWindow, AudioProcessor::getHostType().isFLStudio());\n            editorComponent->addToDesktop (options, (__bridge void*) view);\n        }\n\n"
    "    bool resizingEditorToBounds = false;\n    bool resizingViewToEditor = false;\n"
    "    bool resizingEditorToBounds = false;\n    bool resizingViewToEditor = false;\n    bool makingWindow = false;   // in FL Studio: the view keeps the panel's size until its window is there\n")

# The mark SDL reads for the Linux embedded window position fix in sso25_patch_sdl() below.
sso25_patch ("${sso25_sdlw}" "SSO25_X11_EMBEDDED_POS"
    "        parentAttachment = std::make_unique<NativeParentAttachment> (parent, window);\n"
    "        SDL_SetBooleanProperty (SDL_GetWindowProperties (window), \"sso25.embedded\", true); // SSO25_X11_EMBEDDED_POS\n        parentAttachment = std::make_unique<NativeParentAttachment> (parent, window);\n")

# Linux: a click made while the mouse is on its way to somewhere else landed there, on another control or on none, and
# the panel's corner stayed behind when it was dragged quickly (Ardour, MuseScore). YUP took a press for where the pointer
# is when it hears of it, and with a busy DAW, or a window manager that holds the click for a moment, that is later. X11
# sends the place with the press and SDL keeps it in the event: it is now taken from there (ClapZoo gui-press-and-go).
# The Mac and Windows keep the pointer's place: there SDL hears no movements over a window that has not the keyboard.
if (UNIX AND NOT APPLE)
    sso25_patch ("${sso25_sdlw}" "SSO25_PRESS_PLACE"
        "            auto cursorPosition = getCursorPosition();\n#endif\n            auto mouseButton = toMouseButton (event->button.button);\n"
        "            // SSO25_PRESS_PLACE: where the button went down or up, not where the pointer has got to since\n            auto cursorPosition = event->button.windowID == SDL_GetWindowID (window)\n                                    ? Point<float> { event->button.x, event->button.y } / windowUnitsPerPoint + unboundedMouseOffset\n                                    : getCursorPosition();\n#endif\n            auto mouseButton = toMouseButton (event->button.button);\n")
endif()

# ... and SDL, hiding or destroying a window X11 no longer has, took the failed size query for a
# window still on screen and waited for ever for the X server to say it was hidden.
# SDL is only fetched when the plugin targets are made (yup_audio_plugin), after this file:
# CMakeLists.txt calls sso25_patch_sdl() then.
function (sso25_patch_sdl)
    # Mac: in Logic and GarageBand (Apple's hosting service shows the panel remotely) a right click, or Ctrl and a click,
    # moved the tab instead of opening its menu. Such an event comes with the right type but with button number 0, the
    # left one's, which is all SDL looks at, and without the Ctrl key (tests/mac_au_gui_click.mm, au-menu-out-of-process).
    if (APPLE)
        sso25_patch ("${CMAKE_BINARY_DIR}/externals/SDL3/src/video/cocoa/SDL_cocoawindow.m" "SSO25_REMOTE_BUTTON"
            "static void Cocoa_SendMouseButtonClicks(SDL_Mouse *mouse, NSEvent *theEvent, SDL_Window *window, Uint8 button, bool down)\n{"
            "// SSO25_REMOTE_BUTTON: an event shown remotely may have the button number of another button than its type's\nstatic NSInteger SSO25_ButtonNumber(NSEvent *theEvent)\n{\n    switch ([theEvent type]) {\n    case NSEventTypeLeftMouseDown:\n    case NSEventTypeLeftMouseUp:\n        return 0;\n    case NSEventTypeRightMouseDown:\n    case NSEventTypeRightMouseUp:\n        return 1;\n    default:\n        return [theEvent buttonNumber];\n    }\n}\n\nstatic void Cocoa_SendMouseButtonClicks(SDL_Mouse *mouse, NSEvent *theEvent, SDL_Window *window, Uint8 button, bool down)\n{"
            "    switch ([theEvent buttonNumber]) {\n"
            "    switch (SSO25_ButtonNumber(theEvent)) {\n"
            "        if (([theEvent modifierFlags] & NSEventModifierFlagControl) &&\n"
            "        if ((([theEvent modifierFlags] | [NSEvent modifierFlags]) & NSEventModifierFlagControl) && // SSO25_REMOTE_BUTTON\n")
    endif()
    if (NOT UNIX OR APPLE)
        return()
    endif()
    set (sso25_sdl_x11w "${CMAKE_BINARY_DIR}/externals/SDL3/src/video/x11/SDL_x11window.c")
    if (NOT EXISTS "${sso25_sdl_x11w}")
        message (FATAL_ERROR "SSO-25: SDL's X11 window code not found at ${sso25_sdl_x11w}")
    endif()
    sso25_patch ("${sso25_sdl_x11w}" "SSO25_X11_PARENT_GONE"
        "    X11_XGetWindowAttributes(videodata->display, data->xwindow, &attr);\n    if (attr.map_state != IsUnmapped) {"
        "    if (!X11_XGetWindowAttributes(videodata->display, data->xwindow, &attr)) { // SSO25_X11_PARENT_GONE\n        return false; // the window is gone (its parent was destroyed)\n    }\n    if (attr.map_state != IsUnmapped) {")
    # Linux: the plugin window sat away from the top left corner of the DAW's window (in Xvfb, 1279,799
    # inside it: mostly out of sight, and the resize corner unreachable). SDL keeps window positions
    # relative to the screen, and on showing or resizing a fixed-size window it moves the X window
    # back to that position; for a window embedded in a host window, X takes it as relative to the
    # host's window. A window YUP embeds in a host window (marked "sso25.embedded", see below) is now
    # never moved by SDL: it stays where it was put, at the host window's top left corner (ClapZoo
    # gui-resize, Vst3Zoo editor-resize). Top-level windows (standalone, menus) are not touched.
    sso25_patch ("${sso25_sdl_x11w}" "SSO25_X11_EMBEDDED_POS"
        "void X11_UpdateWindowPosition(SDL_Window *window, bool use_current_position)\n{"
        "// SSO25_X11_EMBEDDED_POS: a window inside another application's window (a plugin in a DAW), marked by YUP\nstatic bool SSO25_IsEmbedded(SDL_Window *window)\n{\n    return SDL_GetBooleanProperty(SDL_GetWindowProperties(window), \"sso25.embedded\", false);\n}\n\nvoid X11_UpdateWindowPosition(SDL_Window *window, bool use_current_position)\n{"
        "    } else {\n        data->pending_operation |= X11_PENDING_OP_MOVE;\n        X11_XMoveWindow(display, data->xwindow, data->expected.x, data->expected.y);\n    }"
        "    } else if (!SSO25_IsEmbedded(window)) {\n        data->pending_operation |= X11_PENDING_OP_MOVE;\n        X11_XMoveWindow(display, data->xwindow, data->expected.x, data->expected.y);\n    }"
        "            X11_XMoveWindow(display, data->xwindow, dest_x, dest_y);\n            X11_XRaiseWindow(display, data->xwindow);"
        "            if (!SSO25_IsEmbedded(window)) {\n                X11_XMoveWindow(display, data->xwindow, dest_x, dest_y);\n            }\n            X11_XRaiseWindow(display, data->xwindow);"
        "        data->pending_position = false;\n        X11_XMoveWindow(display, data->xwindow, x, y);"
        "        data->pending_position = false;\n        if (!SSO25_IsEmbedded(window)) {\n            X11_XMoveWindow(display, data->xwindow, x, y);\n        }")
    # Linux: Ardour froze for good when the plugin window opened (and any host whose window takes over the
    # showing of the windows inside it, as GTK's socket does). SDL asked X to show the window and waited
    # to hear that it was shown, but there X asks the host to show it, and the host was waiting for the
    # plugin. An embedded window no longer waits: the news comes later, as any other event (ClapZoo
    # gui-gtk-socket, Vst3Zoo editor-gtk-socket).
    sso25_patch ("${sso25_sdl_x11w}" "SSO25_X11_EMBEDDED_SHOW"
        "        if (!(window->flags & SDL_WINDOW_EXTERNAL) && X11_IsDisplayOk(display)) {\n            X11_XIfEvent(display, &event, &isMapNotify, (XPointer)&data->xwindow);"
        "        if (!(window->flags & SDL_WINDOW_EXTERNAL) && !SSO25_IsEmbedded(window) && X11_IsDisplayOk(display)) { // SSO25_X11_EMBEDDED_SHOW\n            X11_XIfEvent(display, &event, &isMapNotify, (XPointer)&data->xwindow);")
    # Linux: a quick tap (a touchpad's, a remote desktop's) moved a tab down and up again, or opened a
    # menu and closed it. SDL hears each click twice, from the mouse itself and from the X pointer it
    # moves, and takes the second for a repeat only while the button is still down. A window manager holds
    # the pointer's copy for a moment (click to focus): a short tap was over by then, and its copy was a
    # second tap. Now a press counts only from the X pointer, and a release from whichever comes first (the
    # wheel stays with the mouse, as SDL has it): ClapZoo gui-quick-tap. The mouse's press is left before its
    # serial is kept, which would drop the X pointer's own as a repeat.
    sso25_patch ("${CMAKE_BINARY_DIR}/externals/SDL3/src/video/x11/SDL_x11xinput2.c" "SSO25_X11_ONE_TAP"
        "        // Store the button serial to filter out redundant core button events.\n"
        "        // SSO25_X11_ONE_TAP: a mouse's own press is left to the pointer it moves, which sends it too\n        if (down && !pen && !pointer_emulated && xev->deviceid == xev->sourceid) {\n            int wheel_x = 0, wheel_y = 0;\n            const int mapped = button <= xinput2_pointer_button_map_size ? xinput2_pointer_button_map[button - 1] : button;\n            if (!X11_IsWheelEvent(mapped, &wheel_x, &wheel_y)) {\n                break;\n            }\n        }\n\n        // Store the button serial to filter out redundant core button events.\n")
    # Linux: with that, a drag begun by the click that also gives its window the keyboard could miss its end.
    # SDL lets go of the X pointer whenever the keyboard comes, also when it had not taken it, and X then
    # ends the drag's own hold on it: the release went to whatever was under the pointer. SDL now lets go
    # only of a pointer it took (ClapZoo gui-daw-window under a window manager, gui-drag-outside).
    sso25_patch ("${sso25_sdl_x11w}" "SSO25_X11_KEEP_DRAG"
        "    data->mouse_grabbed = false;\n    data->pending_grab = false;\n\n    display = data->videodata->display;\n"
        "    const bool was_grabbed = data->mouse_grabbed; // SSO25_X11_KEEP_DRAG\n    data->mouse_grabbed = false;\n    data->pending_grab = false;\n\n    display = data->videodata->display;\n"
        "    } else {\n        X11_XUngrabPointer(display, CurrentTime);\n\n        X11_Xinput2UngrabTouch(_this, window);"
        "    } else {\n        if (was_grabbed || !data->xinput2_mouse_enabled) {\n            X11_XUngrabPointer(display, CurrentTime);\n        }\n\n        X11_Xinput2UngrabTouch(_this, window);")
endfunction()

# Linux, CLAP: with two or more SSO-25 in a project, deleting the first one froze the others
# (window not redrawn, program changes, MIDI learn and presets not applied): the plugin's message
# thread only runs from a host timer, which only the first instance had, through its own host; the
# host drops that timer with that instance (and the last instance then unregistered a timer it never
# had). As the VST3 wrapper already does with the host's run loop, the timer now moves to the next
# instance when its owner goes. Found with ClapZoo first-instance-deleted.
sso25_patch ("${sso25_clapw}" "SSO25_CLAP_TIMER_OWNER"
    "std::atomic_int AudioPluginProcessorCLAP::instancesCount = 0;\n"
    "std::atomic_int AudioPluginProcessorCLAP::instancesCount = 0;\n\n// The instances alive; the first one holds the host timer the message thread runs from (Linux)\nstatic std::vector<AudioPluginProcessorCLAP*>& sso25ClapTimerInstances() // SSO25_CLAP_TIMER_OWNER\n{\n    static std::vector<AudioPluginProcessorCLAP*> instances;\n    return instances;\n}\n"
    "    if (instancesCount.fetch_add (1) == 0)\n        registerTimer (hostMessageTimerIntervalMs, &guiTimerId);\n"
    "    instancesCount.fetch_add (1);\n    guiTimerId = CLAP_INVALID_ID;\n    sso25ClapTimerInstances().push_back (this);\n    if (sso25ClapTimerInstances().size() == 1)\n        registerTimer (hostMessageTimerIntervalMs, &guiTimerId);\n"
    "    if (instancesCount.fetch_sub (1) == 1)\n        unregisterTimer (guiTimerId);\n"
    "    instancesCount.fetch_sub (1);\n    {\n        auto& instances = sso25ClapTimerInstances();\n        if (const auto it = std::find (instances.begin(), instances.end(), this); it != instances.end())\n        {\n            const bool ownsTimer = it == instances.begin();\n            if (ownsTimer && guiTimerId != CLAP_INVALID_ID)\n                unregisterTimer (guiTimerId);\n            guiTimerId = CLAP_INVALID_ID;\n            instances.erase (it);\n            if (ownsTimer && ! instances.empty())\n                instances.front()->registerTimer (hostMessageTimerIntervalMs, &instances.front()->guiTimerId);\n        }\n    }\n")

# A DAW hang on a damaged project or preset (found by Vst3Host hostfuzz, 2026-12-12): a "<?" inside
# the XML with no "?>" after it (one corrupted byte turns "<PARAM" into "<?ARAM") made YUP's XML
# reader report the error but not stop, so it read the same place forever. It now stops there, as
# it already does for an unterminated comment, and the state is refused as damaged.
sso25_patch ("${sso25_yup_src}/modules/yup_core/xml/yup_XmlDocument.cpp" "SSO25_XML_PI_STOP"
    "                    setLastError (\"unterminated processing instruction\", false);\n                    break;\n"
    "                    setLastError (\"unterminated processing instruction\", false);\n                    outOfData = true; // SSO25_XML_PI_STOP\n                    break;\n")

# The factory presets never showed up in Logic, GarageBand and the other hosts of the Audio Unit: a host
# first asks whether there is a list (Apple's base class then calls GetPresets without a place to put it),
# and YUP answered with an error. A host that asked for the list right away got objects that are not the
# AUPreset records the property is made of, with names already released, and crashed reading them. The
# list now holds AUPreset records that keep their names, and is there when asked for (AuZoo
# au-factory-presets).
sso25_patch ("${sso25_auw}" "SSO25_AU_PRESET_LIST"
    "        if (processor == nullptr || outData == nullptr)\n        {\n            YUP_MODULE_DBG (PLUGIN_CLIENT_AU, \"GetPresets failed: processor=\" << describePointer (processor.get()) << \", outData=\" << describePointer (outData));\n            return kAudioUnitErr_InvalidPropertyValue;\n        }\n\n        const int numPresets = processor->getNumPresets();\n        NSMutableArray* presetsArray = [[NSMutableArray alloc] initWithCapacity:numPresets];\n"
    "        if (processor == nullptr)\n            return kAudioUnitErr_InvalidPropertyValue;\n\n        const int numPresets = processor->getNumPresets();\n        if (outData == nullptr) // only asks whether there is a list, SSO25_AU_PRESET_LIST\n            return numPresets > 0 ? noErr : kAudioUnitErr_PropertyNotInUse;\n\n        // each record in the list is a copy of its own, with its own hold on the name\n        CFArrayCallBacks records {};\n        records.retain = [] (CFAllocatorRef, const void* value) -> const void*\n        {\n            auto* copy = new AUPreset (*static_cast<const AUPreset*> (value));\n            CFRetain (copy->presetName);\n            return copy;\n        };\n        records.release = [] (CFAllocatorRef, const void* value)\n        {\n            auto* record = static_cast<const AUPreset*> (value);\n            CFRelease (record->presetName);\n            delete record;\n        };\n        auto presetsArray = CFArrayCreateMutable (nullptr, numPresets, &records);\n"
    "            [presetsArray addObject:[NSValue valueWithBytes:&preset objCType:@encode (AUPreset)]];\n"
    "            CFArrayAppendValue (presetsArray, &preset);\n"
    "        *outData = (__bridge_retained CFArrayRef) presetsArray;\n"
    "        *outData = presetsArray;\n"
    # the chosen one is the host's present preset, also when the organ was already on it
    "        processor->setCurrentPreset (static_cast<int> (inNewFactoryPreset.presetNumber));\n"
    "        processor->setCurrentPreset (static_cast<int> (inNewFactoryPreset.presetNumber));\n        updatePresentPreset();\n")

# The names of the Audio Unit's controls were handed over as new strings without saying so: the host has to
# be told that they are its own to release, or every reading of the list left 187 of them in memory.
# And the host's reset (REAPER's "flush FX on stop", for one) did nothing in the Audio Unit: it now reaches
# the organ, which lets go of every key, as in VST3 and CLAP (AuZoo au-reset).
sso25_patch ("${sso25_auw}" "SSO25_AU_RESET"
    "                               | kAudioUnitParameterFlag_HasCFNameString\n"
    "                               | kAudioUnitParameterFlag_HasCFNameString\n                               | kAudioUnitParameterFlag_CFNameRelease\n"
    "        AudioPluginAUBase::Cleanup();\n    }\n"
    "        AudioPluginAUBase::Cleanup();\n    }\n\n    OSStatus Reset (AudioUnitScope inScope, AudioUnitElement inElement) override // SSO25_AU_RESET\n    {\n        if (processor != nullptr)\n            processor->flush();\n\n        return AudioPluginAUBase::Reset (inScope, inElement);\n    }\n")

# A damaged project (a file cut short, a disk error): Apple's code reads the list of values in it without looking at
# where it ends, so it read, and played with, whatever came after it in the DAW's memory, or crashed the DAW (thread
# checker on the Mac, 2026-12-24). A list that is not whole is now left out: the organ's own state has the same values.
sso25_patch ("${sso25_auw}" "SSO25_AU_STATE_CHECK"
    "    OSStatus RestoreState (CFPropertyListRef inData) override\n    {\n"
    "    // SSO25_AU_STATE_CHECK: Apple's list of parameter values (\"data\": scope, element, how many, then 8 bytes for each)\n    // is whole, or not there\n    static bool parameterListIsWhole (CFDictionaryRef state)\n    {\n        const auto list = CFDictionaryGetValue (state, CFSTR (\"data\"));\n        if (list == nullptr || CFGetTypeID (list) != CFDataGetTypeID())\n            return true;\n\n        const auto* bytes = CFDataGetBytePtr (static_cast<CFDataRef> (list));\n        auto left = static_cast<uint64> (CFDataGetLength (static_cast<CFDataRef> (list)));\n\n        while (left > 0)\n        {\n            if (left < 12)\n                return false;\n\n            const auto size = 12 + 8 * static_cast<uint64> (ByteOrder::bigEndianInt (bytes + 8));\n            if (size > left)\n                return false;\n\n            bytes += size;\n            left -= size;\n        }\n\n        return true;\n    }\n\n    OSStatus RestoreState (CFPropertyListRef inData) override\n    {\n"
    "            baseResult = AudioPluginAUBase::RestoreState (inData);\n"
    "            if (parameterListIsWhole (static_cast<CFDictionaryRef> (inData)))\n            {\n                baseResult = AudioPluginAUBase::RestoreState (inData);\n            }\n            else // the organ's own state, below, has every value too\n            {\n                auto withoutList = CFDictionaryCreateMutableCopy (nullptr, 0, static_cast<CFDictionaryRef> (inData));\n                CFDictionaryRemoveValue (withoutList, CFSTR (\"data\"));\n                baseResult = AudioPluginAUBase::RestoreState (withoutList);\n                CFRelease (withoutList);\n            }\n")

# The same checker, on a host with a song position far outside what a whole number holds.
sso25_patch ("${sso25_auw}" "SSO25_AU_SONG_POSITION"
    "            result.setTimeInSamples (static_cast<int64_t> (currentSampleInTimeline));\n"
    "            // SSO25_AU_SONG_POSITION: a position no song has, or \"not a number\", is not turned into a whole number\n            if (std::abs (currentSampleInTimeline) < 9.0e18)\n                result.setTimeInSamples (static_cast<int64_t> (currentSampleInTimeline));\n")

# VST3, a DAW that keeps to the rules of VST 3.7 (Cubase, Nuendo) may give a plugin only the song information it asks
# for. YUP's wrapper offers the question (IProcessContextRequirements) and answers it with "nothing", so the tempo and
# the position could be left out and the repeats would not follow the song (Vst3Zoo song-info-as-asked). The wrapper
# now asks for all there is, as JUCE's does.
sso25_patch ("${sso25_vst3w}" "SSO25_SONG_INFO_ASKED"
    "        setControllerClass (YupPlugin_Controller_UID);\n"
    "        setControllerClass (YupPlugin_Controller_UID);\n\n        // SSO25_SONG_INFO_ASKED\n        using Needs = Vst::IProcessContextRequirements;\n        processContextRequirements.flags = Needs::kNeedSystemTime | Needs::kNeedContinousTimeSamples | Needs::kNeedProjectTimeMusic\n                                         | Needs::kNeedBarPositionMusic | Needs::kNeedCycleMusic | Needs::kNeedSamplesToNextClock\n                                         | Needs::kNeedTempo | Needs::kNeedTimeSignature | Needs::kNeedChord | Needs::kNeedFrameRate\n                                         | Needs::kNeedTransportState;\n")

# VST3 MIDI program changes: the format has no event for them. The DAW asks which unit (IUnitInfo) the MIDI input's
# channel plays and moves the parameter that chooses from that unit's program list. YUP's wrapper has one unit, with the
# presets as its list, but answered "no unit" for the MIDI input and for every output but the first
# (Vst3Zoo program-change). Every bus and channel now belongs to that one unit, as in JUCE's wrapper.
sso25_patch ("${sso25_vst3w}" "SSO25_UNIT_BY_BUS"
    "        if (type == Vst::kAudio && dir == Vst::kInput && busIndex == 0)\n        {\n            unitId = Vst::kRootUnitId;\n            return kResultOk;\n        }\n\n        if (type == Vst::kAudio && dir == Vst::kOutput && busIndex == 0)\n        {\n            unitId = Vst::kRootUnitId;\n            return kResultOk;\n        }\n\n        return kResultFalse;\n"
    "        ignoreUnused (type, dir, busIndex, channel); // SSO25_UNIT_BY_BUS: there is one unit\n        unitId = Vst::kRootUnitId;\n        return kResultOk;\n")

# VST3 silence flags: a DAW may leave out of the mix, and stop processing, an output flagged as silent (Cubase and Nuendo
# do). The flags are the plugin's to write, and YUP's wrapper left them as the DAW handed them over: still set from the
# block before, a playing organ would be taken for silent (Vst3Zoo silence-flags). An output in use is now never flagged,
# and one that is switched off, which the wrapper clears, always is.
sso25_patch ("${sso25_vst3w}" "SSO25_SILENCE_FLAGS"
    "        // --- Process Audio ---\n        if (data.numSamples > 0 && data.outputs != nullptr)\n        {\n"
    "        // --- Process Audio ---\n        if (data.numSamples > 0 && data.outputs != nullptr)\n        {\n            // SSO25_SILENCE_FLAGS\n            for (int32 busIdx = 0; busIdx < data.numOutputs; ++busIdx)\n            {\n                const bool cleared = busIdx > 0 && busIdx < static_cast<int32> (audioOutputs.size()) && ! audioOutputs[static_cast<size_t> (busIdx)]->isActive();\n                const auto channels = jlimit (static_cast<int32> (0), static_cast<int32> (63), data.outputs[busIdx].numChannels);\n                data.outputs[busIdx].silenceFlags = cleared ? (static_cast<uint64> (1) << channels) - 1 : 0;\n            }\n\n")

# VST3 states: the wrapper read a state from where the DAW had left the stream and gave up at the first read that did not
# say "ok". A stream left at its end after writing gave nothing, and one whose reads never say "ok" (JUCE's wrapper has a
# note on WaveLab) only its first 4 KB, a quarter of the organ's state: both opened with the default sound
# (Vst3Zoo state-streams). A read that fills the buffer is now followed by another whatever it says, and a stream that
# gives nothing is read once more from its start.
sso25_patch ("${sso25_vst3w}" "SSO25_STATE_STREAMS"
    "    // Some hosts report failure on the read that reaches the end of the stream, keep its bytes\n    for (;;)\n"
    "    // Some hosts report failure on the read that reaches the end of the stream, keep its bytes\n    for (bool fromStart = false;;) // SSO25_STATE_STREAMS\n"
    "        if (result != kResultOk || bytesRead <= 0)\n            break;\n    }\n\n    return data;\n"
    "        if (bytesRead <= 0 && data.isEmpty() && ! fromStart)\n        {\n            fromStart = true;\n            if (stream.seek (0, IBStream::kIBSeekSet, nullptr) == kResultOk)\n                continue;\n        }\n\n        const bool more = result == kResultOk || (bytesRead >= static_cast<int32> (sizeof (buffer)) && data.getSize() < (1u << 24));\n        if (! more || bytesRead <= 0)\n            break;\n    }\n\n    return data;\n")

# Audio Unit: what the player changes that is no parameter (a learned MIDI control, the tube, the speaker, the window's
# size) was never told to the DAW: YUP's AU wrapper left that kind of change out, though its VST3 and CLAP wrappers pass
# it on. The unit now says that its saved state (ClassInfo) is another, as JUCE's does.
sso25_patch ("${sso25_auw}" "SSO25_AU_STATE_CHANGED"
    "        notifyPreset = 1 << 4\n    };\n"
    "        notifyPreset = 1 << 4,\n        notifyState = 1 << 5 // SSO25_AU_STATE_CHANGED\n    };\n"
    "        flags |= details.programChanged ? notifyPreset : 0u;\n"
    "        flags |= details.programChanged ? notifyPreset : 0u;\n        flags |= details.nonParameterStateChanged ? notifyState : 0u;\n"
    "        if ((flags & notifyPreset) != 0)\n            updatePresentPreset();\n"
    "        if ((flags & notifyPreset) != 0)\n            updatePresentPreset();\n\n        if ((flags & notifyState) != 0)\n            PropertyChanged (kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0);\n")

# The softest keys. MIDI has 127 velocities and takes 0 for a key let go; VST3 and CLAP send a fraction, and both
# wrappers cut it to a whole number: a key pressed softer than 1/127, as MIDI 2.0 keyboards can, was let go instead of
# pressed. In CLAP even 0 is a key pressed (events.h: "should not be interpreted as a NOTE_OFF"). SSO-25 plays every
# key at the same strength, so nothing else changes (Vst3Zoo and ClapZoo soft-keys).
sso25_patch ("${sso25_vst3w}" "SSO25_SOFT_KEYS"
    "                                                                  static_cast<uint8> (e.noteOn.velocity * 127.0f)),\n"
    "                                                                  static_cast<uint8> (e.noteOn.velocity > 0.0f ? jlimit (1, 127, static_cast<int> (jmin (e.noteOn.velocity, 1.0f) * 127.0f)) : 0)), // SSO25_SOFT_KEYS\n")
sso25_patch ("${sso25_clapw}" "SSO25_SOFT_KEYS"
    "            return MidiMessage::noteOn (clampMidiChannel (noteEvent->channel),\n                                        noteEvent->key,\n                                        static_cast<uint8> (clampMidiValue (noteEvent->velocity * 127.0)));\n"
    "            return MidiMessage::noteOn (clampMidiChannel (noteEvent->channel),\n                                        noteEvent->key,\n                                        static_cast<uint8> (jmax (1, clampMidiValue (noteEvent->velocity * 127.0)))); // SSO25_SOFT_KEYS\n")

# Windows with its screen at 125, 150 % ... (most laptops), in Bitwig Studio, VST3 and CLAP: the panel opened too small, and
# smaller again every time its window was opened (1864, 1244, 828, 552, 368 pixels wide at 150 %), also in the saved
# song. While the window is being made the panel already counts as "on the desktop", but has no window to take the scale
# from: YUP then said 1. A size asked for in that moment was 1.5 times too small, the host followed it, handed it back
# once the window had its real scale, and the organ keeps the size of its panel. Until there is a window, the scale is
# the one the host gave (ClapZoo gui-opening-scale).
sso25_patch ("${sso25_wrappers}/common/yup_AudioPluginUtilities.h" "SSO25_OPENING_SCALE"
    "        if (editor.isOnDesktop())\n            return editor.getScaleDpi();\n"
    "        if (editor.isOnDesktop() && editor.getNativeComponent() != nullptr) // SSO25_OPENING_SCALE\n            return editor.getScaleDpi();\n")

# A screen at 125, 150 or 175 % (most laptops): thin dark lines stayed on the panel where the edges of a closed menu had
# been. The parts of the window that are painted again were rounded to whole points, which at 150 % end in the middle of a
# pixel of the screen: such an edge is painted half over what was there before, and half of the menu's dark edge stayed.
# They are now rounded to whole pixels of the screen (ClapZoo gui-menu-traces).
sso25_patch ("${sso25_yup_src}/modules/yup_gui/component/yup_Component.cpp" "SSO25_SCREEN_PIXELS"
    "/** Returns the rectangles of @a region that lie inside @a localBounds mapped through @a toTopLevel,\n"
    "/** SSO25_SCREEN_PIXELS: the smallest area of whole pixels of the screen around one given in points. */\nRectangle<float> wholeScreenPixels (const Rectangle<float>& area, float scale)\n{\n    const auto left = std::floor (area.getX() * scale + 0.001f);\n    const auto top = std::floor (area.getY() * scale + 0.001f);\n    const auto right = std::ceil (area.getRight() * scale - 0.001f);\n    const auto bottom = std::ceil (area.getBottom() * scale - 0.001f);\n\n    return { left / scale, top / scale, (right - left) / scale, (bottom - top) / scale };\n}\n\n/** Returns the rectangles of @a region that lie inside @a localBounds mapped through @a toTopLevel,\n"
    "RectangleList<float> intersectRepaintRegion (const RectangleList<float>& region, const Rectangle<float>& localBounds, const AffineTransform& toTopLevel)\n"
    "RectangleList<float> intersectRepaintRegion (const RectangleList<float>& region, const Rectangle<float>& localBounds, const AffineTransform& toTopLevel, float scale)\n"
    "        const auto clipped = clipBounds.intersection (rect).smallestIntContainer();\n"
    "        const auto inside = clipBounds.intersection (rect);\n\n        if (inside.isEmpty())\n            continue;\n\n        const auto clipped = wholeScreenPixels (inside, scale);\n"
    "    auto boundsToRedraw = intersectRepaintRegion (repaintRegions, getPaintBounds(), toTopLevel);\n"
    "    auto boundsToRedraw = intersectRepaintRegion (repaintRegions, getPaintBounds(), toTopLevel, g.getContextScale());\n"
    "        auto region = intersectRepaintRegion (repaintRegions, canvasBounds, toTopLevel);\n"
    "        auto region = intersectRepaintRegion (repaintRegions, canvasBounds, toTopLevel, g.getContextScale());\n")
sso25_patch ("${sso25_yup_src}/modules/yup_gui/native/yup_WindowingUtilities_sdl.cpp" "SSO25_SCREEN_PIXELS"
    "static RectangleList<float> makeRepaintRegion (const RectangleList<float>& dirtyAreas,\n                                               const Rectangle<float>& contentBounds,\n                                               ComponentNative::RepaintMode mode)\n{\n"
    "static RectangleList<float> makeRepaintRegion (const RectangleList<float>& dirtyAreas,\n                                               const Rectangle<float>& contentBounds,\n                                               ComponentNative::RepaintMode mode,\n                                               float scale) // SSO25_SCREEN_PIXELS\n{\n    const auto wholePixels = [scale] (const Rectangle<float>& area) -> Rectangle<float>\n    {\n        const auto left = std::floor (area.getX() * scale + 0.001f);\n        const auto top = std::floor (area.getY() * scale + 0.001f);\n        const auto right = std::ceil (area.getRight() * scale - 0.001f);\n        const auto bottom = std::ceil (area.getBottom() * scale - 0.001f);\n\n        return { left / scale, top / scale, (right - left) / scale, (bottom - top) / scale };\n    };\n\n"
    "            const auto clipped = rect.intersection (contentBounds).enlarged (0.5f).smallestIntContainer();\n"
    "            const auto clipped = wholePixels (rect.intersection (contentBounds).enlarged (0.5f));\n"
    "    region.addWithoutMerge (dirtyAreas.getBoundingBox().enlarged (0.5f).smallestIntContainer());\n"
    "    region.addWithoutMerge (wholePixels (dirtyAreas.getBoundingBox().enlarged (0.5f)));\n")
sso25_patch ("${sso25_yup_src}/modules/yup_gui/native/yup_Windowing_sdl.cpp" "SSO25_SCREEN_PIXELS"
    "                const auto repaintRegion = makeRepaintRegion (repaintAreas, localBounds, repaintMode);\n"
    "                const auto repaintRegion = makeRepaintRegion (repaintAreas, localBounds, repaintMode, dpiScale); // SSO25_SCREEN_PIXELS\n")

# Windows: a plugin does not say how the DAW's windows are scaled. SDL, when the plugin's window was made, told Windows
# that the whole program scales its own windows (per monitor). In a DAW that leaves this to Windows, the windows it made
# after that were drawn for another scale than the ones it already had. Only the Standalone, a program of its own, says it
# now (ClapZoo gui-scaling-of-the-daw).
sso25_patch ("${sso25_gui}/native/yup_Initialisation_sdl.cpp" "SSO25_SCALING_OF_THE_DAW"
    "    // Initialise SDL\n    SDL_SetMainReady();\n"
    "#if YUP_WINDOWS\n    if (! YUPApplicationBase::isStandaloneApp())\n        SDL_SetHint (\"SDL_WINDOWS_DPI_AWARENESS\", \"unchanged\"); // SSO25_SCALING_OF_THE_DAW: a word SDL does not know, so it says nothing to Windows\n#endif\n\n    // Initialise SDL\n    SDL_SetMainReady();\n")

# Windows: the messages that wait for the DAW stay with the DAW. Making the plugin's window asked SDL for its events, and
# SDL hands out every message waiting in the thread, the DAW's own too: a click or a "show the window" that was still in
# the queue was done in the middle of the DAW opening the plugin (issues #168 and #169, not confirmed as their cause). The
# DAW's loop delivers the plugin window's messages as well, so in a DAW SDL takes none (ClapZoo gui-daw-messages).
sso25_patch ("${sso25_gui}/native/yup_Initialisation_sdl.cpp" "SSO25_DAW_MESSAGES"
    "    // Initialise SDL\n    SDL_SetMainReady();\n"
    "#if YUP_WINDOWS\n    if (! YUPApplicationBase::isStandaloneApp())\n        SDL_SetHint (SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, \"0\"); // SSO25_DAW_MESSAGES\n#endif\n\n    // Initialise SDL\n    SDL_SetMainReady();\n")
