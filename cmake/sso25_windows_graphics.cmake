# SSO-25: Windows graphics, after the 0.8.2 report of Ableton Live 12 on Windows 10 closing when the
# plugin loads (included by CMakeLists.txt after sso25_host_fixes.cmake, which defines sso25_patch;
# sso25_yup_src is the YUP checkout).
#
# rive (YUP's renderer) and YUP end the whole process with abort() on Direct3D errors, and inside a
# DAW nobody sees the line they print first. Two changes:
#  - the Direct3D device: YUP took only a Direct3D 11.1 device on the first graphics card and
#    aborted without one; now 11.1 or 11.0, then WARP (Windows' software renderer), then no device
#    (empty window) instead of a crash: cmake/sso25_d3d_device.inl;
#  - a log, %LOCALAPPDATA%\SSO-25\SSO-25-log.txt (cmake/sso25_diag_log.h): the graphics card, the
#    Direct3D level, every Direct3D error before rive aborts, shader compiler errors, and from the
#    plugin itself the host, the format, the sample rate and the window opening and closing. A
#    user whose DAW closes can send it.

set (sso25_diag_h "${CMAKE_CURRENT_LIST_DIR}/sso25_diag_log.h")

sso25_patch ("${sso25_yup_src}/thirdparty/rive/include/rive/renderer/d3d/d3d.hpp" "SSO25_DIAG_LOG"
    "#include <system_error>\n"
    "#include <system_error>\n#include \"${sso25_diag_h}\" // SSO25_DIAG_LOG\n"
    "#define VERIFY_OK(CODE)  "
    "#define VERIFY_OK(CODE)                                                        \\\n  {                                                                            \\\n    HRESULT hr = (CODE);                                                       \\\n    if (hr != S_OK)                                                            \\\n    {                                                                          \\\n      sso25_diag_log(\"D3D: fatal error 0x%08X (%s) in %s, line %i: %s\",      \\\n                     static_cast<unsigned>(hr),                                \\\n                     std::system_category().message(hr).c_str(), __FILE__,     \\\n                     static_cast<int>(__LINE__), #CODE);                       \\\n      abort();                                                                 \\\n    }                                                                          \\\n  }\n#define SSO25_RIVE_VERIFY_OK_UNUSED(CODE)  ")

sso25_patch ("${sso25_yup_src}/thirdparty/rive/source/renderer/d3d/pipeline_manager.cpp" "SSO25_DIAG_LOG"
    "    fprintf(stderr, \"Errors or warnings compiling shader.\\n\");\n"
    "    sso25_diag_log(\"D3D: shader compiler (%s): %.900s\", target, reinterpret_cast<char*>(errors->GetBufferPointer())); // SSO25_DIAG_LOG\n"
    "    fprintf(stderr, \"Failed to compile shader.\\n\");\n"
    "    sso25_diag_log(\"D3D: fatal: a shader did not compile (%s, hr=0x%08X)\", target, static_cast<unsigned>(hr));\n")

sso25_patch ("${sso25_yup_src}/modules/yup_rhi/native/yup_GpuDevice_d3d.cpp" "SSO25_D3D_FALLBACK"
    "#include <dxgi1_2.h>\n"
    "#include <dxgi1_2.h>\n#include <cstdlib>\n#include <cstring>\n#include \"${sso25_diag_h}\" // SSO25_D3D_FALLBACK\n"
    "std::unique_ptr<GpuDevice> yup_constructDirect3DGpuDevice (GpuDevice::Options fiddleOptions)\n{"
    "std::unique_ptr<GpuDevice> yup_constructDirect3DGpuDevice_yupOriginal (GpuDevice::Options fiddleOptions)\n{"
    "} // namespace yup\n#endif"
    "#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_d3d_device.inl\"\n} // namespace yup\n#endif")

# The window's swap chain and Present errors (YUP prints them and carries on) go to the log too.
sso25_patch ("${sso25_yup_src}/modules/yup_graphics/native/yup_GraphicsContext_d3d.cpp" "SSO25_DIAG_LOG"
    "#include <dxgi1_2.h>\n"
    "#include <dxgi1_2.h>\n#include \"${sso25_diag_h}\" // SSO25_DIAG_LOG\n"
    "fprintf (stderr, \"D3D: "
    "sso25_diag_log (\"D3D: ")
