# SSO-25 on Intel Macs with macOS 10.14 Mojave and 10.15 Catalina (included by cmake/sso25_yup_patches.cmake,
# which defines sso25_patch). YUP is made for macOS 11 and later; what it used without asking:
#  - Metal shaders compiled for macOS 11, and newer questions to the graphics card: cmake/sso25_old_metal.h;
#  - file types in the open and save windows: cmake/sso25_file_chooser.cmake;
#  - the newer kinds of notification.
# On macOS 11 and later nothing changes.

set (sso25_old_metal_h "#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_old_metal.h\" // SSO25_OLD_METAL\n")
set (sso25_rive_metal "${sso25_yup_src}/thirdparty/rive/source/renderer/metal")

sso25_patch ("${sso25_rive_metal}/render_context_metal_impl.mm" "SSO25_OLD_METAL"
    "#include \"background_shader_compiler.h\"\n"
    "#include \"background_shader_compiler.h\"\n${sso25_old_metal_h}#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_old_metal_rive.inl\"\n"
    "[m_gpu supportsFamily:MTLGPUFamilyApple2]" "sso25_gpu_family(m_gpu, kSso25FamilyApple2)"
    "[m_gpu supportsFamily:MTLGPUFamilyApple3]" "sso25_gpu_family(m_gpu, kSso25FamilyApple3)"
    "[m_gpu supportsFamily:MTLGPUFamilyMac2]" "sso25_gpu_family(m_gpu, kSso25FamilyMac2)"
    "[m_gpu supportsFamily:MTLGPUFamilyCommon2]" "sso25_gpu_family(m_gpu, kSso25FamilyCommon2)"
    "[m_gpu\n                                          supportsFamily:MTLGPUFamilyApple1]" "sso25_gpu_family(m_gpu, kSso25FamilyApple1)"
    "[m_gpu\n      supportsFamily:MTLGPUFamilyApple1]" "sso25_gpu_family(m_gpu, kSso25FamilyApple1)"
    "m_gpu.rasterOrderGroupsSupported" "sso25_raster_order(m_gpu)"
    "MTLPixelFormatASTC_4x4_LDR + idx" "kSso25Astc4x4 + idx"
    "pixelFormat = MTLPixelFormatEAC_RGBA8;" "pixelFormat = kSso25EacRgba8;"
    "gradPass.renderTargetWidth = kGradTextureWidth;\n    gradPass.renderTargetHeight = desc.gradDataHeight;"
    "sso25_pass_size(gradPass, kGradTextureWidth, desc.gradDataHeight);"
    "tessPass.renderTargetWidth = kTessTextureWidth;\n    tessPass.renderTargetHeight = desc.tessDataHeight;"
    "sso25_pass_size(tessPass, kTessTextureWidth, desc.tessDataHeight);"
    "atlasPass.renderTargetWidth = desc.featherAtlasContentWidth;\n    atlasPass.renderTargetHeight = desc.featherAtlasContentHeight;"
    "sso25_pass_size(atlasPass, desc.featherAtlasContentWidth, desc.featherAtlasContentHeight);"
    "  pass.renderTargetWidth = desc.renderTargetUpdateBounds.right;\n  pass.renderTargetHeight = desc.renderTargetUpdateBounds.bottom;"
    "  sso25_pass_size(pass, desc.renderTargetUpdateBounds.right, desc.renderTargetUpdateBounds.bottom);"
    # a name macOS 10 lacks; asked for only on Apple's graphics chips
    "MTLStorageModeMemoryless" "MTLStorageMode(3 /* memoryless */)"
    "  m_plsPrecompiledLibrary = [m_gpu newLibraryWithData:metallibData error:&err];"
    "  m_plsPrecompiledLibrary = sso25_old_metal() ? sso25_rive_library(m_gpu, Sso25Shaders::colorRamp, nil, &err)\n                                              : [m_gpu newLibraryWithData:metallibData error:&err];"
    "std::make_unique<TessellatePipeline>(\n      m_gpu, m_plsPrecompiledLibrary);"
    "std::make_unique<TessellatePipeline>(\n      m_gpu, sso25_rive_library(m_gpu, Sso25Shaders::tessellate, m_plsPrecompiledLibrary));"
    "    m_featherAtlasFillPipeline = std::make_unique<FeatherAtlasPipeline>(\n        m_gpu,\n        m_plsPrecompiledLibrary,"
    "    id<MTLLibrary> atlasLibrary = sso25_rive_library(m_gpu, Sso25Shaders::atlas, m_plsPrecompiledLibrary);\n    m_featherAtlasFillPipeline = std::make_unique<FeatherAtlasPipeline>(\n        m_gpu,\n        atlasLibrary,"
    "    m_featherAtlasStrokePipeline = std::make_unique<FeatherAtlasPipeline>(\n        m_gpu,\n        m_plsPrecompiledLibrary,"
    "    m_featherAtlasStrokePipeline = std::make_unique<FeatherAtlasPipeline>(\n        m_gpu,\n        atlasLibrary,")

sso25_patch ("${sso25_rive_metal}/background_shader_compiler.mm" "SSO25_OLD_METAL"
    "#include \"background_shader_compiler.h\"\n"
    "#include \"background_shader_compiler.h\"\n${sso25_old_metal_h}"
    "compileOptions.languageVersion = MTLLanguageVersion2_3;" "compileOptions.languageVersion = sso25_metal_language();"
    # "iOS 14, *" is true on every macOS, and macOS 10 does not have it
    "    if (@available(iOS 14, *))" "    if (@available(macOS 11, iOS 14, *))"
    # a warning of the compiler comes as an error, with a library that works
    "    if (err != nil || job.compiledLibrary == nil)" "    if (job.compiledLibrary == nil)")

sso25_patch ("${sso25_yup_src}/thirdparty/rive/source/renderer/ore/metal/ore_context_metal.mm" "SSO25_OLD_METAL"
    "#import <Metal/Metal.h>\n" "#import <Metal/Metal.h>\n${sso25_old_metal_h}"
    "[device supportsFamily:MTLGPUFamilyApple1]" "sso25_gpu_family(device, kSso25FamilyApple1)"
    "return MTLPixelFormatETC2_RGB8;" "return kSso25Etc2Rgb8;"
    "return MTLPixelFormatEAC_RGBA8;" "return kSso25EacRgba8;"
    "return MTLPixelFormatASTC_4x4_LDR;" "return kSso25Astc4x4;"
    "return MTLPixelFormatASTC_6x6_LDR;" "return kSso25Astc6x6;"
    "return MTLPixelFormatASTC_8x8_LDR;" "return kSso25Astc8x8;")

# how long the graphics card took, from Catalina on: without it the frame just has no such time
sso25_patch ("${sso25_yup_src}/modules/yup_rhi/native/yup_GpuDevice_metal.cpp" "SSO25_OLD_MACS"
    "                const auto start = completed.GPUStartTime;\n                const auto end = completed.GPUEndTime;\n"
    "                CFTimeInterval start = 0.0, end = 0.0; // SSO25_OLD_MACS\n                if (@available (macOS 10.15, *))\n                {\n                    start = completed.GPUStartTime;\n                    end = completed.GPUEndTime;\n                }\n")

file (READ "${sso25_yup_src}/modules/yup_graphics/native/yup_RenderShader.metal" sso25_blit_source)
sso25_patch ("${sso25_yup_src}/modules/yup_graphics/native/yup_GraphicsContext_metal.cpp" "SSO25_OLD_METAL"
    "#import <simd/simd.h>\n" "#import <simd/simd.h>\n${sso25_old_metal_h}"
    "        auto* plsPrecompiledLibrary = [gpu newLibraryWithData:metallibData error:&error];\n"
    "        static const char* const sso25Source = R\"msl(${sso25_blit_source})msl\";\n        auto* plsPrecompiledLibrary = sso25_old_metal() ? sso25_compile_metal (gpu, @(sso25Source), &error)\n                                                        : [gpu newLibraryWithData:metallibData error:&error];\n")

sso25_patch ("${sso25_yup_src}/modules/yup_events/native/yup_ToastNotification_apple.mm" "SSO25_OLD_MACS"
    "        options |= UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList;\n"
    "        if (@available (macOS 11.0, iOS 14.0, *)) // SSO25_OLD_MACS\n            options |= UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList;\n        else\n            options |= (UNNotificationPresentationOptions) (1 << 2); // ...OptionAlert\n")
