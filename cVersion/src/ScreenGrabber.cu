#include "ScreenGrabber.h"
#include <vector>
#include <cuda_runtime.h>
#include <cuda_d3d11_interop.h>

ScreenGrabber::ScreenGrabber() : m_cudaLinearMemory(nullptr), m_cudaGraphicsResource(nullptr) {}

ScreenGrabber::~ScreenGrabber() {
    if (m_cudaLinearMemory) cudaFree(m_cudaLinearMemory);
    if (m_cudaGraphicsResource) cudaGraphicsUnregisterResource((cudaGraphicsResource*)m_cudaGraphicsResource);
}

bool ScreenGrabber::Initialize(int width, int height) {
    m_width = width;
    m_height = height;
    
    if (!InitDXGI()) {
        std::cerr << "[ScreenGrabber] Failed to init DXGI" << std::endl;
        return false;
    }
    
    // Allocate CUDA memory to hold the captured frame
    // BGRA = 4 channels, 1 byte per channel
    cudaError_t err = cudaMalloc(&m_cudaLinearMemory, m_width * m_height * 4);
    if (err != cudaSuccess) {
        std::cerr << "cudaMalloc failed: " << cudaGetErrorString(err) << std::endl;
        return false;
    }
    
    return true;
}

bool ScreenGrabber::InitDXGI() {
    // Factory to enumerate adapters
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&factory))) return false;

    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 adapterDesc;
        adapter->GetDesc1(&adapterDesc);
        // Skip software adapter
        if (adapterDesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;

        // Try to create device on this adapter
        D3D_FEATURE_LEVEL featureLevels[] = {
            D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1,
        };
        D3D_FEATURE_LEVEL createdFeatureLevel;

        HRESULT hr = D3D11CreateDevice(
            adapter.Get(), 
            D3D_DRIVER_TYPE_UNKNOWN, // Must be UNKNOWN when adapter is specified
            nullptr, 
            0, // D3D11_CREATE_DEVICE_DEBUG 
            featureLevels, 
            2, 
            D3D11_SDK_VERSION, 
            &m_d3dDevice, 
            &createdFeatureLevel, 
            &m_d3dContext
        );

        if (FAILED(hr)) continue;

        // Enum Outputs (Monitors)
        ComPtr<IDXGIOutput> output;
        for (UINT j = 0; adapter->EnumOutputs(j, &output) != DXGI_ERROR_NOT_FOUND; ++j) {
            ComPtr<IDXGIOutput1> output1;
            if (SUCCEEDED(output.As(&output1))) {
                // Try DuplicateOutput
                hr = output1->DuplicateOutput(m_d3dDevice.Get(), &m_deskDupl);
                if (SUCCEEDED(hr)) {
                    // Success! Found a working adapter/output combo.
                    char desc[128];
                    wcstombs(desc, adapterDesc.Description, 128);
                    std::cout << "[ScreenGrabber] Using Adapter: " << desc << " | Output: " << j << std::endl;
                    
                    // Create a Staging Texture or Shared Texture for CUDA Interop
                    // To keep it simple and robust (especially for laptops), we will create a texture 
                    // that CUDA can register.
                    
                    D3D11_TEXTURE2D_DESC texDesc = {};
                    texDesc.Width = m_width;
                    texDesc.Height = m_height;
                    texDesc.MipLevels = 1;
                    texDesc.ArraySize = 1;
                    texDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                    texDesc.SampleDesc.Count = 1;
                    texDesc.Usage = D3D11_USAGE_DEFAULT;
                    texDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                    texDesc.CPUAccessFlags = 0;
                    texDesc.MiscFlags = 0; 

                    hr = m_d3dDevice->CreateTexture2D(&texDesc, nullptr, &m_sharedTexture);
                    if (FAILED(hr)) {
                        std::cerr << "Failed to create shared texture" << std::endl;
                        return false;
                    }

                    // Register with CUDA
                    cudaError_t cudaErr = cudaGraphicsD3D11RegisterResource((cudaGraphicsResource**)&m_cudaGraphicsResource, m_sharedTexture.Get(), cudaGraphicsRegisterFlagsNone);
                    if (cudaErr != cudaSuccess) {
                        std::cerr << "Failed to register CUDA resource: " << cudaGetErrorString(cudaErr) << std::endl;
                        // Note: If this fails (e.g. laptop hybrid GPU), we need a fallback (CPU copy).
                        // For now let's hope it works or user is on desktop.
                        return false;
                    }

                    return true;
                }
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
    
    // 0ms timeout for non-blocking
    HRESULT hr = m_deskDupl->AcquireNextFrame(0, &frameInfo, &desktopResource);
    
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
        return false; 
    }
    if (FAILED(hr)) {
        // Device lost or other error, should re-init
        return false;
    }

    // Get the texture from desktop
    ComPtr<ID3D11Texture2D> texDesktop;
    hr = desktopResource.As(&texDesktop);
    if (SUCCEEDED(hr)) {
        // Copy to our shared texture (which is CUDA registered)
        m_d3dContext->CopyResource(m_sharedTexture.Get(), texDesktop.Get());

        // Map CUDA resource
        cudaGraphicsMapResources(1, (cudaGraphicsResource**)&m_cudaGraphicsResource);
        cudaArray* cuArray;
        cudaGraphicsSubResourceGetMappedArray(&cuArray, (cudaGraphicsResource*)m_cudaGraphicsResource, 0, 0);

        // Copy from CUDA Array (Texture) to Linear Memory (for YOLO preprocessing)
        // Note: cuArray is efficient, but YOLO kernels often expect linear pointer.
        // We copy it to m_cudaLinearMemory
        cudaMemcpy2DFromArray(
            m_cudaLinearMemory, m_width * 4, 
            cuArray, 0, 0, 
            m_width * 4, m_height, 
            cudaMemcpyDeviceToDevice
        );

        cudaGraphicsUnmapResources(1, (cudaGraphicsResource**)&m_cudaGraphicsResource);
    }

    m_deskDupl->ReleaseFrame();
    return SUCCEEDED(hr);
}

cv::Mat ScreenGrabber::GetCpuFrame() {
    cv::Mat frame(m_height, m_width, CV_8UC4);
    cudaMemcpy(frame.data, m_cudaLinearMemory, m_width * m_height * 4, cudaMemcpyDeviceToHost);
    return frame;
}