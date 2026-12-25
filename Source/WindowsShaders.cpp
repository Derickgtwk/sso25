// Windows: the panel's shaders, compiled when the plugin is built (cmake/sso25_shader_pack.cpp writes
// sso25_shader_pack.h), for a Windows 7 that does not have Microsoft's shader compiler. Linked straight
// into each plugin file (CMakeLists.txt); cmake/rive_d3d_shader_cache.inl looks shaders up in it.
#if defined(_WIN32)
#include "sso25_shader_pack.h"

extern "C" const unsigned char* sso25_shader_pack;

namespace
{
const struct SetShaderPack
{
    SetShaderPack() { sso25_shader_pack = sso25ShaderPackData; }
} setShaderPack;
}
#endif
