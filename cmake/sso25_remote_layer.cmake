# SSO-25: the panel's picture on the Mac when the DAW shows the AU remotely (report after 0.8.4:
# in Logic the tabs changed the sound but the panel on screen never changed).
# (included by cmake/sso25_yup_patches.cmake, which defines sso25_patch; sso25_yup_src is the YUP
# checkout).
#
# Logic and GarageBand on Apple silicon load Audio Units in Apple's hosting service and show their
# view remotely. YUP draws the panel in its own window glued over a placeholder view; out of process
# on macOS 26 that window kept its first picture on screen. In the hosting service the panel's Metal
# layer now goes into the placeholder view, which the DAW shows: cmake/sso25_remote_layer_mac.inl.
# Checked by tests/mac_au_gui_click.mm (.github/workflows/mac-au-click.yml, au-draw-out-of-process-*).
if (APPLE)
    sso25_patch ("${sso25_yup_src}/modules/yup_gui/native/yup_WindowingUtilities_sdl.cpp" "SSO25_REMOTE_LAYER"
        "class NativeParentAttachment final : private Timer\n"
        "#if YUP_MAC\n#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_remote_layer_mac.inl\" // SSO25_REMOTE_LAYER\n#endif\n\nclass NativeParentAttachment final : private Timer\n"
        "        if (hostWindow == nil)\n            return;\n\n        const auto frame = [hostWindow convertRectToScreen:"
        "        if (hostWindow == nil)\n            return;\n\n        sso25_remote_layer::moveLayerIntoHostView (placeholder, nsWindow, hostWindow); // SSO25_REMOTE_LAYER\n\n        const auto frame = [hostWindow convertRectToScreen:")
endif()
