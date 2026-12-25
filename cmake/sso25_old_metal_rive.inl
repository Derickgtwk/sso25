// Included by the SSO-25 build in rive's metal/render_context_metal_impl.mm (cmake/sso25_old_macs.cmake).
// What an Intel Mac older than macOS 11 needs of rive_pls_macosx.metallib, from source: the three small
// groups below, put together as in rive's shaders/metal/*.metal. The rest of that file is for Apple's own
// graphics chips, which begin with macOS 11.
#include "generated/shaders/bezier_utils.glsl.hpp"
#include "generated/shaders/color_ramp.glsl.hpp"
#include "generated/shaders/common.glsl.hpp"
#include "generated/shaders/constants.glsl.hpp"
#include "generated/shaders/draw_path_common.glsl.hpp"
#include "generated/shaders/flush_uniforms.glsl.hpp"
#include "generated/shaders/metal.glsl.hpp"
#include "generated/shaders/render_atlas.glsl.hpp"
#include "generated/shaders/tessellate.glsl.hpp"

namespace rive::gpu
{
enum class Sso25Shaders
{
  colorRamp,  // color_ramp.metal
  tessellate, // tessellate.metal
  atlas       // the feather atlas part of draw.metal
};

static id<MTLLibrary> sso25_rive_library(id<MTLDevice> gpu, Sso25Shaders which, id<MTLLibrary> precompiled, NSError** error = nullptr)
{
  if (!sso25_old_metal())
    return precompiled;

  auto source = [NSMutableString stringWithString:@"#include <metal_stdlib>\n"];
  const auto add = [source](const char* text) { [source appendFormat:@"%s\n", text]; };
  const auto define = [source](const char* name) { [source appendFormat:@"#define %s 1\n", name]; };
  const auto undefine = [source](const char* name) { [source appendFormat:@"#undef %s\n", name]; };

  const bool atlas = which == Sso25Shaders::atlas;
  if (atlas)
    define(GLSL_ENABLE_INSTANCE_INDEX);
  define(GLSL_VERTEX);
  define(GLSL_FRAGMENT);
  add(glsl::metal);
  add(glsl::constants);
  if (atlas)
    define(GLSL_DRAW_IMAGE);
  add(glsl::flush_uniforms);
  add(glsl::common);
  switch (which)
  {
    case Sso25Shaders::colorRamp:
      add(glsl::color_ramp);
      break;
    case Sso25Shaders::tessellate:
      add(glsl::bezier_utils);
      add(glsl::tessellate);
      break;
    case Sso25Shaders::atlas:
      undefine(GLSL_DRAW_IMAGE);
      define(GLSL_DRAW_PATH);
      define(GLSL_DRAW_INTERIOR_TRIANGLES);
      define(GLSL_ENABLE_FEATHER);
      define(GLSL_FEATHER_ATLAS_BLIT);
      add(glsl::draw_path_common);
      define(GLSL_ATLAS_FEATHERED_FILL);
      define(GLSL_ATLAS_FEATHERED_STROKE);
      add(glsl::render_atlas);
      break;
  }
  return sso25_compile_metal(gpu, source, error);
}
} // namespace rive::gpu
