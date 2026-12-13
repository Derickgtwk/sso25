# SSO-25: clicks on the Mac panel when the DAW shows the plugin remotely (issue #90, Logic 12).
# (included by cmake/sso25_yup_patches.cmake, which defines sso25_patch; sso25_yup_src is the YUP
# checkout).
#
# Logic and GarageBand on Apple silicon load Audio Units in Apple's hosting service, a separate
# process, and show their view inside the DAW's window remotely. On macOS 26 the mouse events that
# reach YUP's panel window that way have no position, and SDL drops them: the panel showed and
# followed the DAW, but ignored clicks. Plugin panel windows already pass their events through
# YUP's replacement of sendEvent: (installHostKeyEventForwarding, for keys); a mouse event without
# a valid position there now gets the pointer's position: cmake/sso25_remote_mouse_mac.inl.
# Reproduced and checked by tests/mac_au_gui_click.mm (.github/workflows/mac-au-click.yml,
# out-of-process-logic on macOS 26).
if (APPLE)
    sso25_patch ("${sso25_yup_src}/modules/yup_gui/native/yup_WindowingUtilities_sdl.cpp" "SSO25_REMOTE_MOUSE"
        "void installHostKeyEventForwarding (SDL_Window* window)\n{"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_remote_mouse_mac.inl\" // SSO25_REMOTE_MOUSE\n\nvoid installHostKeyEventForwarding (SDL_Window* window)\n{"
        "        originalSendEvent (self, selector, event);\n    };"
        "        originalSendEvent (self, selector, sso25_remote_mouse::withPointerPosition ((NSWindow*) self, event));\n    };")
endif()
