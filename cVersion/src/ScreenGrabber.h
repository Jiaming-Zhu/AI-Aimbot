#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <opencv2/opencv.hpp>
#include <iostream>

using Microsoft::WRL::ComPtr;

class ScreenGrabber {
public:
    ScreenGrabber();
    ~ScreenGrabber();

    // Initialize with capture region size (centered on screen)
    // If captureW/captureH are 0 or equal to screen size, captures full screen
    bool Initialize(int screenW, int screenH, int captureW = 0, int captureH = 0);
    bool Capture();

    const cv::Mat& GetCpuFrame() const;
    
    // Get capture region dimensions
    int GetCaptureWidth() const { return m_captureW; }
    int GetCaptureHeight() const { return m_captureH; }
    
    // Get screen dimensions
    int GetScreenWidth() const { return m_screenW; }
    int GetScreenHeight() const { return m_screenH; }
    
    // Get capture region offset (top-left corner)
    int GetCaptureOffsetX() const { return m_captureOffsetX; }
    int GetCaptureOffsetY() const { return m_captureOffsetY; }

private:
    bool InitDXGI();

    int m_screenW;
    int m_screenH;
    int m_captureW;
    int m_captureH;
    int m_captureOffsetX;
    int m_captureOffsetY;

    ComPtr<ID3D11Device> m_d3dDevice;
    ComPtr<ID3D11DeviceContext> m_d3dContext;
    ComPtr<IDXGIOutputDuplication> m_deskDupl;

    // Full screen staging texture (needed for DXGI capture)
    ComPtr<ID3D11Texture2D> m_stagingTexture;
    
    // CPU capture buffer (only the center region)
    cv::Mat m_cpuFrame;
    cv::Mat m_fullFrame;  // Temporary full frame if needed
};
