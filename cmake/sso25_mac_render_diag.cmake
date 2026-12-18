# SSO-25: Mac panel drawing diagnostics, off by default (-DSSO25_MAC_RENDER_DIAG=ON, used by
# .github/workflows/mac-au-click.yml). Report after 0.8.4: in Logic the clicks on the panel reach
# the plugin (the sound changes) but the panel on screen does not change. Once a second the panel's
# render thread writes to the system log how many frames it drew and how the window stands
# (visible, occluded, on screen); the Metal context says when the layer handed out no drawable and
# how long it waited for one. Read in the job with
#   log show --last 10m --predicate 'eventMessage CONTAINS "SSO25DIAG"'
option (SSO25_MAC_RENDER_DIAG "Mac: log panel drawing to the system log (diagnostics)" OFF)

if (APPLE AND SSO25_MAC_RENDER_DIAG)
    sso25_patch ("${sso25_yup_src}/modules/yup_gui/native/yup_Windowing_sdl.cpp" "SSO25_MAC_RENDER_DIAG"
        "namespace yup\n{"
        "#include <os/log.h> // SSO25_MAC_RENDER_DIAG\n\nnamespace yup\n{"
        "        pacedByPresent = didPaint && presentWaitsForVsync;\n"
        "        pacedByPresent = didPaint && presentWaitsForVsync;\n\n#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_mac_render_diag_run.inl\" // SSO25_MAC_RENDER_DIAG\n")
    sso25_patch ("${sso25_yup_src}/modules/yup_graphics/native/yup_GraphicsContext_metal.cpp" "SSO25_MAC_RENDER_DIAG"
        "        currentFrameSurface = [swapchain nextDrawable];\n"
        "        const double sso25WaitStart = CACurrentMediaTime(); // SSO25_MAC_RENDER_DIAG\n        currentFrameSurface = [swapchain nextDrawable];\n        {\n            const double waited = (CACurrentMediaTime() - sso25WaitStart) * 1000.0;\n            static int sso25Lines = 0;\n            if ((currentFrameSurface == nil || waited > 50.0) && sso25Lines++ < 200)\n                os_log (OS_LOG_DEFAULT, \"SSO25DIAG metal: nextDrawable %{public}s after %.0f ms\", currentFrameSurface == nil ? \"nil\" : \"ok\", waited);\n        }\n")
    sso25_patch ("${sso25_yup_src}/modules/yup_graphics/native/yup_GraphicsContext_metal.cpp" "SSO25_MAC_RENDER_DIAG_INCLUDE"
        "#import <simd/simd.h>"
        "#import <simd/simd.h>\n#include <os/log.h> // SSO25_MAC_RENDER_DIAG_INCLUDE\n#include <QuartzCore/QuartzCore.h>")
    # experiment: how the frame is handed to the screen (cmake/sso25_mac_present_experiment.inl)
    sso25_patch ("${sso25_yup_src}/modules/yup_graphics/native/yup_GraphicsContext_metal.cpp" "SSO25_MAC_PRESENT_EXPERIMENT"
        "        [presentCommandBuffer presentDrawable:currentFrameSurface];\n        [presentCommandBuffer commit];\n"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_mac_present_experiment.inl\" // SSO25_MAC_PRESENT_EXPERIMENT\n"
        "        nsView.layer = swapchain;\n"
        "        nsView.layer = swapchain;\n        {\n            int m = 0;\n            if (FILE* f = fopen (\"/tmp/sso25_present_mode\", \"r\")) { if (fscanf (f, \"%d\", &m) != 1) m = 0; fclose (f); }\n            else m = -1;\n            sso25PresentMode = m < 0 ? 0 : m;\n            if (m == 2) swapchain.presentsWithTransaction = YES;\n            os_log (OS_LOG_DEFAULT, \"SSO25DIAG metal: present mode %d (file %{public}s)\", sso25PresentMode, m < 0 ? \"unreadable\" : \"read\");\n        }\n"
        "    CAMetalLayer* swapchain = nil;\n"
        "    CAMetalLayer* swapchain = nil;\n    int sso25PresentMode = 0;\n    bool sso25LayerMoved = false;\n")
    # the AU editor view's life in the host (or Apple's hosting service): window changes, attach, detach, end
    sso25_patch ("${sso25_yup_src}/modules/yup_audio_plugin_client/au/yup_audio_plugin_client_AU.mm" "SSO25_MAC_RENDER_DIAG"
        "// Objective-C editor view\n"
        "// Objective-C editor view\n#include <os/log.h> // SSO25_MAC_RENDER_DIAG\n"
        "    void viewDidMoveToWindow()\n    {\n"
        "    void viewDidMoveToWindow()\n    {\n        os_log (OS_LOG_DEFAULT, \"SSO25DIAG au view %p moved to window #%ld (%{public}s)\", (__bridge void*) view, (long) [[view window] windowNumber], [view window] != nil ? [NSStringFromClass ([[view window] class]) UTF8String] : \"none\");\n"
        "    ~AudioPluginEditorViewAU() override\n    {\n"
        "    ~AudioPluginEditorViewAU() override\n    {\n        os_log (OS_LOG_DEFAULT, \"SSO25DIAG au view %p destroyed\", (__bridge void*) view);\n"
        "        editorComponent->addToDesktop (options, (__bridge void*) view);\n"
        "        editorComponent->addToDesktop (options, (__bridge void*) view);\n        os_log (OS_LOG_DEFAULT, \"SSO25DIAG au view %p editor attached\", (__bridge void*) view);\n"
        "        editorComponent->removeFromDesktop();\n"
        "        editorComponent->removeFromDesktop();\n        os_log (OS_LOG_DEFAULT, \"SSO25DIAG au view %p editor detached\", (__bridge void*) view);\n")
endif()
