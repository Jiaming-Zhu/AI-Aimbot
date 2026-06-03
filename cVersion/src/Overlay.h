#pragma once
#include <windows.h>
#include <d3d11.h>
#include <vector>
#include <optional>
#include <string>
#include <chrono>
#include "Common.h"
#include "KalmanTracker.h"
#include "RobustTargetTracker.h"

// Forward declarations
struct ID3D11Device;
struct ID3D11DeviceContext;
struct IDXGISwapChain;
struct ID3D11RenderTargetView;

class Overlay {
public:
    Overlay();
    ~Overlay();

    bool Initialize(int screenWidth, int screenHeight);
    
    // Update detections and aimbot state
    void Update(const std::vector<Detection>& detections,
                const std::optional<std::pair<float, float>>& trackedTarget = std::nullopt,
                bool aimingActive = false,
                KalmanTracker::TrackingState trackingState = KalmanTracker::TrackingState::LOST,
                float fps = 0.0f,
                const std::vector<TrackedTarget>& trackedTargets = {});
    
    void Render();
    void Cleanup();
    
    // Window Message Handler (Static for callback)
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    HWND GetHwnd() const { return m_hwnd; }

private:
    bool InitD3D();
    void CreateRenderTarget();
    void CleanupRenderTarget();
    
    // GUI drawing
    void DrawMenu();
    void DrawESP();

    HWND m_hwnd;
    int m_width;
    int m_height;
    
    // Current frame data
    std::vector<Detection> m_currentDetections;
    std::vector<TrackedTarget> m_trackedTargets;
    std::optional<std::pair<float, float>> m_trackedTarget;
    bool m_aimingActive;
    KalmanTracker::TrackingState m_trackingState;
    float m_fps;
    
    // Config status message
    std::string m_configStatus;
    std::chrono::steady_clock::time_point m_configStatusTime;

    // D3D11 Objects
    ID3D11Device* m_pd3dDevice = nullptr;
    ID3D11DeviceContext* m_pd3dDeviceContext = nullptr;
    IDXGISwapChain* m_pSwapChain = nullptr;
    ID3D11RenderTargetView* m_mainRenderTargetView = nullptr;
};
