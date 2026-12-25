// SSO-25 on macOS 10.14 Mojave and 10.15 Catalina: the panel's Metal shaders and questions to the graphics
// card on systems older than macOS 11 (included by rive's and YUP's Metal code, cmake/sso25_old_macs.cmake).
//
// rive and YUP bring shaders compiled for macOS 11, which older systems refuse. There the same shaders are
// compiled from their source by the Mac itself, as rive already does with most of its shaders, in the Metal
// language of that system. A Mac with macOS 11 or later goes on exactly as before.
//
// SSO25_METAL=old draws as on such a system on any Mac, for the tests.
#pragma once

#import <Metal/Metal.h>
#include <cstdlib>
#include <cstring>

inline bool sso25_old_metal_test()
{
  static const bool on = []
  {
    const char* v = std::getenv("SSO25_METAL");
    return v != nullptr && std::strcmp(v, "old") == 0;
  }();
  return on;
}

inline bool sso25_old_metal()
{
  if (@available(macOS 11.0, *))
    return sso25_old_metal_test();
  return true;
}

inline MTLLanguageVersion sso25_metal_language()
{
  if (@available(macOS 11.0, *))
    if (!sso25_old_metal_test())
      return MTLLanguageVersion2_3;
  return MTLLanguageVersion2_1; // Mojave's
}

// [gpu supportsFamily:], which came with Catalina. The numbers are MTLGPUFamily's, a type Mojave lacks.
constexpr NSInteger kSso25FamilyApple1 = 1001, kSso25FamilyApple2 = 1002, kSso25FamilyApple3 = 1003,
                    kSso25FamilyMac2 = 2002, kSso25FamilyCommon2 = 3002;

inline bool sso25_gpu_family(id<MTLDevice> gpu, NSInteger family)
{
  if (@available(macOS 10.15, *))
    if (!sso25_old_metal_test())
      return [gpu supportsFamily:(MTLGPUFamily)family];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
  return family == kSso25FamilyMac2 && [gpu supportsFeatureSet:MTLFeatureSet_macOS_GPUFamily2_v1];
#pragma clang diagnostic pop
}

// The part of its textures a pass draws on, to save work: from Catalina on. Without it, the whole texture.
inline void sso25_pass_size(MTLRenderPassDescriptor* pass, NSUInteger width, NSUInteger height)
{
  if (@available(macOS 10.15, *))
    if (!sso25_old_metal_test())
    {
      pass.renderTargetWidth = width;
      pass.renderTargetHeight = height;
    }
}

// Names of compressed picture formats that macOS 10 lacks. Only names: the panel uses none of them.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunguarded-availability-new"
constexpr MTLPixelFormat kSso25Etc2Rgb8 = MTLPixelFormatETC2_RGB8, kSso25EacRgba8 = MTLPixelFormatEAC_RGBA8,
                         kSso25Astc4x4 = MTLPixelFormatASTC_4x4_LDR, kSso25Astc6x6 = MTLPixelFormatASTC_6x6_LDR,
                         kSso25Astc8x8 = MTLPixelFormatASTC_8x8_LDR;
#pragma clang diagnostic pop

inline id<MTLLibrary> sso25_compile_metal(id<MTLDevice> gpu, NSString* source, NSError** error)
{
  MTLCompileOptions* options = [MTLCompileOptions new];
  options.languageVersion = sso25_metal_language();
  NSError* problem = nil;
  id<MTLLibrary> library = [gpu newLibraryWithSource:source options:options error:&problem];
  if (library == nil)
    NSLog(@"SSO-25: a panel shader did not compile: %@", problem);
  if (error != nullptr)
    *error = library == nil ? problem : nil; // warnings come as an error too
  return library;
}
