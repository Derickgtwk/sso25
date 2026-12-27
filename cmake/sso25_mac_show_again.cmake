# SSO-25: the Mac sometimes never shows the last picture of a burst. The panel was painted and the graphics card
# finished, but macOS dropped the frame (once in about 60 openings on the test machines, 2026-12-27: the console
# stayed without its wood and metal). Nothing on the panel moves by itself since the preset display left the
# console, so the picture before it stayed until something changed. When the window goes quiet, the same picture is
# handed over again, 0.15 s after the last change and once more 1 s after it: a repaint of a single point.
if (APPLE)
    sso25_patch ("${sso25_gui}/native/yup_Windowing_sdl.h" "SSO25_LAST_PICTURE"
        "    bool firstDisplay = true;\n"
        "    bool firstDisplay = true;\n    int sso25ShownAgain = 2;        // SSO25_LAST_PICTURE: times the last picture was handed over again (render thread)\n    double sso25LastChangeMs = 0.0; // when the last picture that changed was painted\n")
    sso25_patch ("${sso25_sdlw}" "SSO25_LAST_PICTURE"
        "        framePaintedSincePointerCheck = true;\n"
        "        framePaintedSincePointerCheck = true;\n\n        // SSO25_LAST_PICTURE\n        if (repaintAreas.getNumRectangles() != 1 || repaintAreas.getRectangle (0).getWidth() > 1.0f || repaintAreas.getRectangle (0).getHeight() > 1.0f)\n        {\n            sso25ShownAgain = 0;\n            sso25LastChangeMs = yup::Time::getMillisecondCounterHiRes();\n        }\n"
        "    if (isIdleFrame())\n    {\n"
        "    if (isIdleFrame())\n    {\n        if (currentGraphicsApi == GpuPlatform::Metal && sso25ShownAgain < 2\n            && yup::Time::getMillisecondCounterHiRes() - sso25LastChangeMs > (sso25ShownAgain == 0 ? 150.0 : 1000.0))\n        {\n            ++sso25ShownAgain;\n            repaint (Rectangle<float> (0.0f, 0.0f, 1.0f, 1.0f));\n        }\n\n")
endif()
