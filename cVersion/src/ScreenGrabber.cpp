#include "ScreenGrabber.h"

ScreenGrabber::ScreenGrabber()
    : m_screenW(0), m_screenH(0), 
      m_captureW(0), m_captureH(0),
      m_captureOffsetX(0), m_captureOffsetY(0) {}

ScreenGrabber::~ScreenGrabber() = default;

bool ScreenGrabber::Initialize(int screenW, int screenH, int captureW, int captureH) {
    m_screenW = screenW;
    m_screenH = screenH;
    
    // If capture size not specified or equals screen size, use full screen
    if (captureW <= 0 || captureW >= screenW) captureW = screenW;
    if (captureH <= 0 || captureH >= screenH) captureH = screenH;
    
    m_captureW = captureW;
    m_captureH = captureH;
    
    // Calculate offset to center the capture region
    m_captureOffsetX = (screenW - captureW) / 2;
    m_captureOffsetY = (screenH - captureH) / 2;
    
    std::cout << "[ScreenGrabber] Screen: " << screenW << "x" << screenH << std::endl;
    std::cout << "[ScreenGrabber] Capture region: " << captureW << "x" << captureH 
              << " at offset (" << m_captureOffsetX << ", " << m_captureOffsetY << ")" << std::endl;
    
    // Allocate CPU frame buffer for capture region only
    m_cpuFrame = cv::Mat(m_captureH, m_captureW, CV_8UC4);
    
    // Full frame buffer for DXGI capture
    m_fullFrame = cv::Mat(m_screenH, m_screenW, CV_8UC4);

    if (!InitDXGI()) {
        std::cerr << "[ScreenGrabber] Failed to init DXGI" << std::endl;
        return false;
    }

    // Create a CPU-readable staging texture (full screen size, required by DXGI)
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = m_screenW;
    desc.Height = m_screenH;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = 0;
    desc.MiscFlags = 0;

    if (FAILED(m_d3dDevice->CreateTexture2D(&desc, nullptr, &m_stagingTexture))) {
        std::cerr << "[ScreenGrabber] Failed to create staging texture" << std::endl;
        return false;
    }

    return true;
}

bool ScreenGrabber::InitDXGI() {
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&factory))) return false;

    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 adapterDesc;
        adapter->GetDesc1(&adapterDesc);
        if (adapterDesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;

        D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1 };
        D3D_FEATURE_LEVEL createdFeatureLevel;

        HRESULT hr = D3D11CreateDevice(
            adapter.Get(),
            D3D_DRIVER_TYPE_UNKNOWN,
            nullptr,
            0,
            featureLevels,
            2,
            D3D11_SDK_VERSION,
            &m_d3dDevice,
            &createdFeatureLevel,
            &m_d3dContext);

        if (FAILED(hr)) continue;

        ComPtr<IDXGIOutput> output;
        for (UINT j = 0; adapter->EnumOutputs(j, &output) != DXGI_ERROR_NOT_FOUND; ++j) {
            ComPtr<IDXGIOutput1> output1;
            if (FAILED(output.As(&output1))) continue;

            hr = output1->DuplicateOutput(m_d3dDevice.Get(), &m_deskDupl);
            if (SUCCEEDED(hr)) {
                char desc[128] = {};
                wcstombs(desc, adapterDesc.Description, 127);
                std::cout << "[ScreenGrabber] Using Adapter: " << desc << " | Output: " << j << std::endl;
                return true;
            }
        }
    }

    std::cerr << "[ScreenGrabber] No supported display output found. Try Borderless Window mode." << std::endl;
    return false;
}

bool ScreenGrabber::Capture() {
    if (!m_deskDupl) return false;

    DXGI_OUTDUPL_FRAME_INFO frameInfo;
    ComPtr<IDXGIResource> desktopResource;

    HRESULT hr = m_deskDupl->AcquireNextFrame(0, &frameInfo, &desktopResource);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
        return false;
    }
    if (FAILED(hr)) {
        return false;
    }

    ComPtr<ID3D11Texture2D> texDesktop;
    hr = desktopResource.As(&texDesktop);
    if (SUCCEEDED(hr)) {
        // Copy GPU texture -> CPU staging (full screen)
        m_d3dContext->CopyResource(m_stagingTexture.Get(), texDesktop.Get());

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        if (SUCCEEDED(m_d3dContext->Map(m_stagingTexture.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
            const uint8_t* src = (const uint8_t*)mapped.pData;
            const int srcPitch = (int)mapped.RowPitch;

            // Only copy the center region to m_cpuFrame
            for (int y = 0; y < m_captureH; ++y) {
                const uint8_t* srcRow = src + (size_t)(y + m_captureOffsetY) * srcPitch 
                                           + (size_t)m_captureOffsetX * 4;
                memcpy(m_cpuFrame.ptr(y), srcRow, (size_t)m_captureW * 4);
            }

            m_d3dContext->Unmap(m_stagingTexture.Get(), 0);
        }
    }

    m_deskDupl->ReleaseFrame();
    return SUCCEEDED(hr);
}

const cv::Mat& ScreenGrabber::GetCpuFrame() const {
    return m_cpuFrame;
}
