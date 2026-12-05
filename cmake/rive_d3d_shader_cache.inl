// Included by the SSO-25 build at the end of rive's d3d/pipeline_manager.cpp (inside its namespace).
//
// rive compiles its Direct3D shaders with D3DCompile, again for every GPU device, and YUP makes a
// device for every window: each opening of the plugin window paid for the compiles, and the
// first one after starting the DAW the most. The compiled shaders are kept for the whole process,
// and on disk in %LOCALAPPDATA%\SSO-25\ShaderCache, so they are compiled once per computer.
// The cache key is the complete shader source and target, so a different rive never reuses them.

static std::filesystem::path sso25_shader_cache_dir()
{
  const wchar_t* base = _wgetenv(L"LOCALAPPDATA");
  if (base == nullptr || *base == 0)
    return {};
  return std::filesystem::path(base) / L"SSO-25" / L"ShaderCache";
}

static bool sso25_shader_log()
{
  static const bool on = std::getenv("SSO25_SHADER_LOG") != nullptr;
  return on;
}

static ComPtr<ID3DBlob> sso25_read_cached_blob(const std::filesystem::path& file, const std::string& key)
{
  std::ifstream in(file, std::ios::binary);
  if (!in)
    return nullptr;
  char magic[8] = {};
  uint64_t keyLen = 0, blobLen = 0;
  in.read(magic, 8);
  in.read(reinterpret_cast<char*>(&keyLen), sizeof keyLen);
  if (!in || std::memcmp(magic, "SSO25SC1", 8) != 0 || keyLen != key.size())
    return nullptr;
  std::string storedKey(keyLen, '\0');
  in.read(storedKey.data(), (std::streamsize)keyLen);
  in.read(reinterpret_cast<char*>(&blobLen), sizeof blobLen);
  if (!in || storedKey != key || blobLen == 0 || blobLen > (64u << 20))
    return nullptr;
  ComPtr<ID3DBlob> blob;
  if (FAILED(D3DCreateBlob((SIZE_T)blobLen, &blob)))
    return nullptr;
  in.read(static_cast<char*>(blob->GetBufferPointer()), (std::streamsize)blobLen);
  if (!in)
    return nullptr;
  return blob;
}

static void sso25_write_cached_blob(const std::filesystem::path& file, const std::string& key, ID3DBlob* blob)
{
  std::error_code ec;
  std::filesystem::create_directories(file.parent_path(), ec);
  // written next to it and renamed, so another DAW reading at the same time never sees half a file
  auto tmp = file;
  tmp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out)
      return;
    const uint64_t keyLen = key.size(), blobLen = blob->GetBufferSize();
    out.write("SSO25SC1", 8);
    out.write(reinterpret_cast<const char*>(&keyLen), sizeof keyLen);
    out.write(key.data(), (std::streamsize)keyLen);
    out.write(reinterpret_cast<const char*>(&blobLen), sizeof blobLen);
    out.write(static_cast<const char*>(blob->GetBufferPointer()), (std::streamsize)blobLen);
    if (!out)
    {
      out.close();
      std::filesystem::remove(tmp, ec);
      return;
    }
  }
  std::filesystem::rename(tmp, file, ec);
  if (ec)
    std::filesystem::remove(tmp, ec);
}

ComPtr<ID3DBlob> compile_shader_to_blob(
    DrawType drawType,
    ShaderFeatures shaderFeatures,
    InterlockMode interlockMode,
    ShaderMiscFlags shaderMiscFlags,
    const D3DCapabilities& d3dCapabilities,
    const char* target)
{
  // Never freed: the cache must outlive every device, also while the DLL unloads.
  static std::mutex* lock = new std::mutex();
  static auto* cache = new std::unordered_map<std::string, ComPtr<ID3DBlob>>();

  const auto t0 = std::chrono::steady_clock::now();
  const std::string key = std::string(target) + '\n' +
                          build_shader(drawType, shaderFeatures, interlockMode, shaderMiscFlags,
                                       d3dCapabilities, shader_type_define_from_target(target));
  {
    std::lock_guard<std::mutex> g(*lock);
    auto it = cache->find(key);
    if (it != cache->end())
      return it->second;
  }

  const char* from = "disk";
  std::filesystem::path file;
  if (auto dir = sso25_shader_cache_dir(); !dir.empty())
  {
    char name[32];
    snprintf(name, sizeof name, "%016llx.bin", (unsigned long long)std::hash<std::string>{}(key));
    file = dir / name;
  }

  ComPtr<ID3DBlob> blob = file.empty() ? nullptr : sso25_read_cached_blob(file, key);
  if (blob == nullptr)
  {
    from = "compiled";
    blob = compile_shader_to_blob_uncached(drawType, shaderFeatures, interlockMode,
                                           shaderMiscFlags, d3dCapabilities, target);
    if (blob != nullptr && !file.empty())
      sso25_write_cached_blob(file, key, blob.Get());
  }

  if (sso25_shader_log())
    fprintf(stderr, "SSO25 shader %s %s %.1f ms\n", target, from,
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());

  std::lock_guard<std::mutex> g(*lock);
  (*cache)[key] = blob;
  return blob;
}
