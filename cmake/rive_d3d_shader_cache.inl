// Included by the SSO-25 build at the end of rive's d3d/pipeline_manager.cpp (inside its namespace).
//
// rive compiles its Direct3D shaders with D3DCompile, again for every GPU device, and YUP makes a
// device for every window: each opening of the plugin window paid for the compiles, and the
// first one after starting the DAW the most. The compiled shaders are kept for the whole process,
// and on disk in %LOCALAPPDATA%\SSO-25\ShaderCache, so they are compiled once per computer.
// The cache key is the complete shader source and target, so a different rive never reuses them.
//
// A Windows 7 without the update KB4019990 has no D3DCompile at all. The plugin carries the shaders
// that such a computer needs, compiled when the plugin is built (cmake/sso25_shader_pack.cpp).

// The compiled shaders, set by Source/WindowsShaders.cpp in the plugin files:
//   "SSO25SP1", uint32 count, then for each shader uint64 key, uint32 offset, uint32 size
extern "C"
{
const unsigned char* sso25_shader_pack = nullptr;
}

static std::string sso25_shader_key(DrawType drawType, ShaderFeatures shaderFeatures, InterlockMode interlockMode,
                                    ShaderMiscFlags shaderMiscFlags, const D3DCapabilities& d3dCapabilities, const char* target)
{
  return std::string(target) + '\n' +
         build_shader(drawType, shaderFeatures, interlockMode, shaderMiscFlags, d3dCapabilities,
                      shader_type_define_from_target(target));
}

static uint64_t sso25_shader_hash(const std::string& key) // FNV-1a
{
  uint64_t h = 14695981039346656037ull;
  for (const char c : key)
    h = (h ^ (unsigned char)c) * 1099511628211ull;
  return h;
}

// D3DCreateBlob is in the shader compiler's library too
class Sso25Blob final : public ID3DBlob
{
public:
  explicit Sso25Blob(size_t size) : m_bytes(size) {}
  virtual ~Sso25Blob() = default;

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override
  {
    if (out == nullptr)
      return E_POINTER;
    if (iid != __uuidof(IUnknown) && iid != __uuidof(ID3DBlob))
    {
      *out = nullptr;
      return E_NOINTERFACE;
    }
    *out = static_cast<ID3DBlob*>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }
  ULONG STDMETHODCALLTYPE Release() override
  {
    const ULONG left = --m_refs;
    if (left == 0)
      delete this;
    return left;
  }
  LPVOID STDMETHODCALLTYPE GetBufferPointer() override { return m_bytes.data(); }
  SIZE_T STDMETHODCALLTYPE GetBufferSize() override { return m_bytes.size(); }

private:
  std::vector<unsigned char> m_bytes;
  std::atomic<ULONG> m_refs{1};
};

static ComPtr<ID3DBlob> sso25_new_blob(size_t size)
{
  ComPtr<ID3DBlob> blob;
  blob.Attach(new Sso25Blob(size));
  return blob;
}

static ComPtr<ID3DBlob> sso25_packed_blob(const std::string& key)
{
  const unsigned char* pack = sso25_shader_pack;
  if (pack == nullptr || std::memcmp(pack, "SSO25SP1", 8) != 0)
    return nullptr;
  const uint64_t wanted = sso25_shader_hash(key);
  uint32_t count = 0;
  std::memcpy(&count, pack + 8, sizeof count);
  for (uint32_t i = 0; i < count; ++i)
  {
    const unsigned char* entry = pack + 12 + 16 * i;
    uint64_t hash = 0;
    uint32_t offset = 0, size = 0;
    std::memcpy(&hash, entry, sizeof hash);
    std::memcpy(&offset, entry + 8, sizeof offset);
    std::memcpy(&size, entry + 12, sizeof size);
    if (hash != wanted)
      continue;
    auto blob = sso25_new_blob(size);
    std::memcpy(blob->GetBufferPointer(), pack + offset, size);
    return blob;
  }
  return nullptr;
}

static std::filesystem::path sso25_shader_cache_dir()
{
  const std::wstring folder = sso25_local_folder();
  return folder.empty() ? std::filesystem::path() : std::filesystem::path(folder) / L"ShaderCache";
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
  auto blob = sso25_new_blob((size_t)blobLen);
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
  const std::string key = sso25_shader_key(drawType, shaderFeatures, interlockMode, shaderMiscFlags,
                                           d3dCapabilities, target);
  {
    std::lock_guard<std::mutex> g(*lock);
    auto it = cache->find(key);
    if (it != cache->end())
      return it->second;
  }

  const char* from = "packed";
  ComPtr<ID3DBlob> blob = sso25_packed_blob(key);

  std::filesystem::path file;
  if (auto dir = sso25_shader_cache_dir(); blob == nullptr && !dir.empty())
  {
    char name[32];
    snprintf(name, sizeof name, "%016llx.bin", (unsigned long long)std::hash<std::string>{}(key));
    file = dir / name;
  }

  if (blob == nullptr && !file.empty())
  {
    from = "disk";
    blob = sso25_read_cached_blob(file, key);
  }
  if (blob == nullptr)
  {
    if (!sso25_has_shader_compiler())
    {
      // cannot happen: the pack has every shader the "only ubershaders" mode asks for
      sso25_diag_log("D3D: fatal: a shader is not in the plugin (%s, draw type %d, features %x, flags %x) and there is no compiler",
                     target, (int)drawType, (unsigned)shaderFeatures, (unsigned)shaderMiscFlags);
      abort();
    }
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
