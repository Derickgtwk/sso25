// Build tool, Windows only: compiles the shaders the panel needs on a computer without Microsoft's
// shader compiler (Windows 7 without the update KB4019990) and writes them as a C++ header.
//
//   sso25_shader_pack <sso25_shader_pack.h>
//
// It is rive's own shader code (the patched d3d/pipeline_manager.cpp) asked for every shader that rive
// can ask for in its "only ubershaders" mode on a plain Direct3D 11.0 card (cmake/sso25_d3d_device.inl
// sets both when the compiler is missing), so the set is complete by construction. rive's list of them:
// ForEachUbershaderPermutation.
#include <windows.h>
#include <cstdio>
#include <future>
#include <map>
#include <string>
#include <vector>

#include "source/math/mat2d.cpp"
#include "source/renderer/gpu.cpp"
#include "source/renderer/d3d/pipeline_manager.cpp"

int main(int argc, char** argv)
{
  using namespace rive::gpu;
  if (argc != 2)
    return 2;

  D3DCapabilities plain;
  plain.allowsUAVSlot0WithColorOutput = false; // as RenderContextD3DImpl::MakeContext
  PlatformFeatures platform;                   // as RenderContextD3DImpl's constructor
  platform.supportsPipelineDynamicState = true;
  platform.supportsAtomicMode = true;

  struct Shader
  {
    DrawType drawType;
    ShaderFeatures features;
    ShaderMiscFlags flags;
    const char* target;
  };
  std::map<uint64_t, Shader> shaders;
  std::map<uint64_t, std::string> keys;
  bool good = true;
  const auto add = [&](const Shader& s)
  {
    const std::string key = d3d_utils::sso25_shader_key(s.drawType, s.features, InterlockMode::atomics, s.flags, plain, s.target);
    const uint64_t hash = d3d_utils::sso25_shader_hash(key);
    const auto known = keys.emplace(hash, key).first;
    good = good && known->second == key; // two shaders with one hash
    shaders.emplace(hash, s);
  };
  ForEachUbershaderPermutation(InterlockMode::atomics, platform,
                               [&](DrawType drawType, ShaderFeatures features, ShaderMiscFlags flags)
                               {
                                 add({drawType, features & kVertexShaderFeaturesMask, ShaderMiscFlags::none, "vs_5_0"});
                                 add({drawType, features, flags, "ps_5_0"});
                                 return true;
                               });
  if (!good || shaders.empty())
  {
    fprintf(stderr, "sso25_shader_pack: the shader list is not usable\n");
    return 1;
  }

  std::vector<std::pair<uint64_t, std::future<ComPtr<ID3DBlob>>>> jobs;
  for (const auto& [hash, s] : shaders)
    jobs.emplace_back(hash, std::async(std::launch::async, [s = s, &plain]
                                       {
                                         return d3d_utils::compile_shader_to_blob_uncached(
                                             s.drawType, s.features, InterlockMode::atomics, s.flags, plain, s.target);
                                       }));

  std::string index, code;
  const size_t start = 12 + 16 * jobs.size();
  const auto put = [](std::string& to, const auto value) { to.append(reinterpret_cast<const char*>(&value), sizeof value); };
  for (auto& [hash, job] : jobs)
  {
    const auto blob = job.get();
    if (blob == nullptr || blob->GetBufferSize() == 0)
      return 1;
    put(index, hash);
    put(index, static_cast<uint32_t>(start + code.size()));
    put(index, static_cast<uint32_t>(blob->GetBufferSize()));
    code.append(static_cast<const char*>(blob->GetBufferPointer()), blob->GetBufferSize());
  }
  std::string pack = "SSO25SP1";
  put(pack, static_cast<uint32_t>(jobs.size()));
  pack += index + code;

  FILE* out = fopen(argv[1], "wb");
  if (out == nullptr)
    return 1;
  fprintf(out, "// Written by cmake/sso25_shader_pack.cpp: %u shaders\nstatic const unsigned char sso25ShaderPackData[] = {", static_cast<unsigned>(jobs.size()));
  for (size_t i = 0; i < pack.size(); ++i)
    fprintf(out, "%s%u,", i % 32 == 0 ? "\n" : "", static_cast<unsigned>(static_cast<unsigned char>(pack[i])));
  fprintf(out, "\n};\n");
  if (fclose(out) != 0)
    return 1;
  printf("sso25_shader_pack: %u shaders, %u KB\n", static_cast<unsigned>(jobs.size()), static_cast<unsigned>(pack.size() / 1024));
  return 0;
}
