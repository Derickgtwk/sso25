// Included by the SSO-25 build in YUP's yup_graphics/native/yup_GraphicsContext_d3d.cpp (inside
// namespace yup). The plugin window's swap chain, on Windows 7 too.
//
// YUP asked for IDXGIFactory2 (DXGI 1.2, Windows 8) and stopped the whole process (abort(), the DAW
// closes with no message) without it. Windows 7 has it only with the Platform Update, KB2670838;
// without that update the swap chain is now made the older way, which draws the same picture.
//
// SSO25_D3D=warp7 draws as on such a Windows 7 on any Windows (WARP, Direct3D 11.0, the older swap
// chain), for the tests.

// The factory that made the device: Windows 7 does not allow one made by CreateDXGIFactory with a
// device that came from CreateDXGIFactory1 (cmake/sso25_d3d_device.inl).
static ComPtr<IDXGIFactory> sso25_factory_of(ID3D11Device* device)
{
  ComPtr<IDXGIDevice> dxgiDevice;
  ComPtr<IDXGIAdapter> adapter;
  ComPtr<IDXGIFactory> factory;
  HRESULT hr = device->QueryInterface(__uuidof (IDXGIDevice), reinterpret_cast<void**> (dxgiDevice.GetAddressOf()));
  if (SUCCEEDED (hr))
    hr = dxgiDevice->GetAdapter(adapter.GetAddressOf());
  if (SUCCEEDED (hr))
    hr = adapter->GetParent(__uuidof (IDXGIFactory), reinterpret_cast<void**> (factory.GetAddressOf()));
  if (FAILED (hr))
  {
    sso25_diag_log("D3D: no DXGI factory (hr=0x%08X %s): the plugin window stays empty",
                   (unsigned) hr, std::system_category().message(hr).c_str());
    return nullptr;
  }
  return factory;
}

static HRESULT sso25_make_swap_chain(IDXGIFactory* factory, ID3D11Device* device, HWND window,
                                     const DXGI_SWAP_CHAIN_DESC1& wanted, ComPtr<IDXGISwapChain>& swapchain)
{
  const char* forced = std::getenv("SSO25_D3D");
  const bool asWindows7 = forced != nullptr && std::strcmp(forced, "warp7") == 0;

  ComPtr<IDXGIFactory2> factory2;
  if (! asWindows7 && SUCCEEDED (factory->QueryInterface(__uuidof (IDXGIFactory2), reinterpret_cast<void**> (factory2.GetAddressOf()))))
  {
    ComPtr<IDXGISwapChain1> made;
    const HRESULT hr = factory2->CreateSwapChainForHwnd(device, window, &wanted, nullptr, nullptr, made.GetAddressOf());
    if (SUCCEEDED (hr))
      swapchain = made;
    return hr;
  }

  DXGI_SWAP_CHAIN_DESC desc {};
  desc.BufferDesc.Width = wanted.Width;
  desc.BufferDesc.Height = wanted.Height;
  desc.BufferDesc.Format = wanted.Format;
  desc.SampleDesc = wanted.SampleDesc;
  desc.BufferUsage = wanted.BufferUsage;
  desc.BufferCount = wanted.BufferCount;
  desc.OutputWindow = window;
  desc.Windowed = TRUE;
  desc.SwapEffect = wanted.SwapEffect;
  const HRESULT hr = factory->CreateSwapChain(device, &desc, swapchain.ReleaseAndGetAddressOf());

  static std::atomic_bool told { false };
  if (SUCCEEDED (hr) && ! told.exchange(true))
    sso25_diag_log("D3D: no DXGI 1.2 (Windows 7 without the update KB2670838), using the older swap chain");
  return hr;
}
