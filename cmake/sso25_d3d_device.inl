// Included by the SSO-25 build at the end of YUP's yup_rhi/native/yup_GpuDevice_d3d.cpp (inside
// namespace yup, after GpuDeviceD3D). It replaces YUP's yup_constructDirect3DGpuDevice.
//
// YUP asked Windows for a Direct3D 11.1 device on the first graphics card and nothing else, and
// stopped the whole process (abort(), the DAW closes with no message) when that failed. A card or
// driver that only offers Direct3D 11.0 (many graphics cards and laptops from before about 2013,
// some remote desktop and virtual machine drivers) therefore crashed the DAW as soon as the plugin
// window opened. rive draws on 11.0 as well (it checks what the device can do), so now:
//   1. the graphics card, Direct3D 11.1 or 11.0;
//   2. if the card gives neither, WARP, Windows' own software renderer (slower, but it draws);
//   3. if even that fails, no device: the plugin window stays empty and the DAW keeps running.
// Every step goes to the SSO-25 log (cmake/sso25_diag_log.h).
//
// SSO25_D3D=warp starts at step 2, SSO25_D3D=warp11_0 also asks only for Direct3D 11.0 (the CI
// draws the plugin window that way, as on a card without 11.1), SSO25_D3D=warp7 also makes the swap
// chain as on a Windows 7 without its updates (cmake/sso25_d3d_swapchain.inl).
//
// Before all that, the shader compiler, D3DCOMPILER_47.dll. Windows 8.1 and later have it; Windows 7
// gets it with the update KB4019990. It is loaded late (/DELAYLOAD, CMakeLists.txt), so without it the
// plugin still loads and plays, and the window says what is missing instead of the DAW not finding
// the plugin. SSO25_D3D=nocompiler acts as if it were missing, for the tests.

static const char* sso25_feature_level_name(D3D_FEATURE_LEVEL level)
{
  switch (level)
  {
    case D3D_FEATURE_LEVEL_11_1: return "11.1";
    case D3D_FEATURE_LEVEL_11_0: return "11.0";
    default: return "older than 11.0";
  }
}

std::unique_ptr<GpuDevice> yup_constructDirect3DGpuDevice (GpuDevice::Options fiddleOptions)
{
  const char* forced = std::getenv("SSO25_D3D");
  static const HMODULE compiler = LoadLibraryW(L"D3DCOMPILER_47.dll"); // stays loaded, the late loading finds it
  if (compiler == nullptr || (forced != nullptr && std::strcmp(forced, "nocompiler") == 0))
  {
    sso25_diag_log("D3D: no D3DCOMPILER_47.dll (on Windows 7 it comes with the update KB4019990): the plugin window stays empty");
    return nullptr;
  }

  rive::gpu::D3DContextOptions contextOptions;
  if (fiddleOptions.disableRasterOrdering)
  {
    contextOptions.disableRasterizerOrderedViews = true;
    contextOptions.disableTypedUAVLoadStore = true;
  }

  const bool forceWarp = forced != nullptr && std::strncmp(forced, "warp", 4) == 0;
  const bool only11_0 = forced != nullptr && (std::strcmp(forced, "warp11_0") == 0 || std::strcmp(forced, "warp7") == 0);

  D3D_FEATURE_LEVEL levels11_1[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
  D3D_FEATURE_LEVEL levels11_0[] = { D3D_FEATURE_LEVEL_11_0 };
  D3D_FEATURE_LEVEL* levels = only11_0 ? levels11_0 : levels11_1;
  const UINT numLevels = only11_0 ? 1u : 2u;

  ComPtr<ID3D11Device> gpu;
  ComPtr<ID3D11DeviceContext> gpuContext;
  D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_9_1;
  const char* how = "graphics card";

  auto create = [&](IDXGIAdapter* adapter, D3D_DRIVER_TYPE type) -> HRESULT
  {
    HRESULT hr = D3D11CreateDevice(adapter, type, nullptr, 0, levels, numLevels, D3D11_SDK_VERSION,
                                   gpu.ReleaseAndGetAddressOf(), &got, gpuContext.ReleaseAndGetAddressOf());
    if (hr == E_INVALIDARG && ! only11_0) // a Direct3D runtime that does not know 11.1
      hr = D3D11CreateDevice(adapter, type, nullptr, 0, levels11_0, 1, D3D11_SDK_VERSION,
                             gpu.ReleaseAndGetAddressOf(), &got, gpuContext.ReleaseAndGetAddressOf());
    return hr;
  };

  if (! forceWarp)
  {
    ComPtr<IDXGIFactory1> factory;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC desc {};
    HRESULT hr = CreateDXGIFactory1(__uuidof (IDXGIFactory1), reinterpret_cast<void**> (factory.ReleaseAndGetAddressOf()));
    if (SUCCEEDED (hr))
      hr = factory->EnumAdapters(0, adapter.ReleaseAndGetAddressOf());
    if (SUCCEEDED (hr))
    {
      adapter->GetDesc(&desc);
      contextOptions.isIntel = desc.VendorId == 0x163C || desc.VendorId == 0x8086 || desc.VendorId == 0x8087;
      sso25_diag_log("D3D: graphics card \"%s\" (vendor %04X, device %04X, %u MB)", sso25_utf8(desc.Description).c_str(),
                     desc.VendorId, desc.DeviceId, (unsigned) (desc.DedicatedVideoMemory >> 20));
      hr = create(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN);
    }
    if (FAILED (hr) || ! gpu || ! gpuContext)
    {
      sso25_diag_log("D3D: no Direct3D 11.1/11.0 device on the graphics card (hr=0x%08X %s), trying WARP",
                     (unsigned) hr, std::system_category().message(hr).c_str());
      gpu.Reset();
      gpuContext.Reset();
    }
  }

  if (! gpu)
  {
    how = "WARP (software)";
    contextOptions.isIntel = false;
    const HRESULT hr = create(nullptr, D3D_DRIVER_TYPE_WARP);
    if (FAILED (hr) || ! gpu || ! gpuContext)
    {
      sso25_diag_log("D3D: WARP failed too (hr=0x%08X %s): the plugin window stays empty",
                     (unsigned) hr, std::system_category().message(hr).c_str());
      return nullptr;
    }
  }

  D3D11_FEATURE_DATA_D3D11_OPTIONS2 options2 {};
  const bool rov = got >= D3D_FEATURE_LEVEL_11_1
                && SUCCEEDED (gpu->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2, &options2, sizeof options2))
                && options2.ROVsSupported;
  sso25_diag_log("D3D: device ready on %s, Direct3D %s, raster ordered views %s", how,
                 sso25_feature_level_name(got), rov ? "yes" : "no");

  return std::make_unique<GpuDeviceD3D> (std::move (gpu), std::move (gpuContext), contextOptions, fiddleOptions);
}
