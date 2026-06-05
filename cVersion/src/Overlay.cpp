#include "Overlay.h"
#include "Config.h"
#include "OverlayDetectionStyle.h"
#include <dwmapi.h>
#include <d3d11.h>
#include <tchar.h>
#include <algorithm>
#include <iostream>
#include <string>

// ImGui
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_dx11.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dwmapi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace {

ImU32 ToImU32(OverlayRgbaColor color) {
    return IM_COL32(color.r, color.g, color.b, color.a);
}

OverlayRgbaColor WithAlpha(OverlayRgbaColor color, std::uint8_t alpha) {
    color.a = alpha;
    return color;
}

void ExcludeOverlayFromCapture(HWND hwnd) {
    if (!hwnd) return;

    if (SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE)) {
        std::cout << "[Overlay] Window excluded from screen capture." << std::endl;
        return;
    }

    const DWORD error = GetLastError();
    std::cerr << "[Overlay] Failed to exclude overlay from screen capture. GetLastError="
              << error << std::endl;
}

} // namespace

Overlay::Overlay() 
    : m_hwnd(NULL), m_width(0), m_height(0),
      m_aimingActive(false), 
      m_trackingState(KalmanTracker::TrackingState::LOST),
      m_fps(0.0f) {}

Overlay::~Overlay() {
    Cleanup();
}

bool Overlay::Initialize(int screenWidth, int screenHeight) {
    m_width = screenWidth;
    m_height = screenHeight;

    // 1. Create Window Class
    WNDCLASSEX wc = { sizeof(WNDCLASSEX), CS_CLASSDC, WindowProc, 0L, 0L, GetModuleHandle(NULL), NULL, NULL, NULL, NULL, _T("AI_Aimbot_Overlay"), NULL };
    RegisterClassEx(&wc);

    // 2. Create Window (Transparent, Layered, Topmost)
    m_hwnd = CreateWindowEx(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW,
        _T("AI_Aimbot_Overlay"), _T("Overlay"),
        WS_POPUP, 
        0, 0, m_width, m_height, 
        NULL, NULL, wc.hInstance, this
    );

    if (!m_hwnd) return false;

    // Set transparency
    SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA);
    MARGINS margins = { -1 };
    DwmExtendFrameIntoClientArea(m_hwnd, &margins);
    ExcludeOverlayFromCapture(m_hwnd);

    // 3. Initialize DirectX 11
    if (!InitD3D()) {
        Cleanup();
        return false;
    }

    // 4. Initialize ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    // Style - Dark Theme with custom colors
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 8.0f;
    style.FrameRounding = 4.0f;
    style.GrabRounding = 4.0f;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.06f, 0.08f, 0.96f);
    style.Colors[ImGuiCol_TitleBg] = ImVec4(0.10f, 0.10f, 0.12f, 1.00f);
    style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.16f, 0.29f, 0.48f, 1.00f);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.14f, 0.14f, 0.16f, 1.00f);
    style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.22f, 0.22f, 0.26f, 1.00f);
    style.Colors[ImGuiCol_SliderGrab] = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
    style.Colors[ImGuiCol_SliderGrabActive] = ImVec4(0.46f, 0.79f, 1.00f, 1.00f);
    style.Colors[ImGuiCol_Button] = ImVec4(0.20f, 0.40f, 0.60f, 1.00f);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.06f, 0.53f, 0.98f, 1.00f);
    style.Colors[ImGuiCol_Header] = ImVec4(0.20f, 0.40f, 0.60f, 0.80f);
    style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.26f, 0.59f, 0.98f, 0.80f);
    style.Colors[ImGuiCol_HeaderActive] = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);

    ImGui_ImplWin32_Init(m_hwnd);
    ImGui_ImplDX11_Init(m_pd3dDevice, m_pd3dDeviceContext);

    ShowWindow(m_hwnd, SW_SHOW);
    UpdateWindow(m_hwnd);

    return true;
}

bool Overlay::InitD3D() {
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = m_hwnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, };
    
    if (D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &m_pSwapChain, &m_pd3dDevice, &featureLevel, &m_pd3dDeviceContext) != S_OK)
        return false;

    CreateRenderTarget();
    return true;
}

void Overlay::CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer;
    m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    m_pd3dDevice->CreateRenderTargetView(pBackBuffer, NULL, &m_mainRenderTargetView);
    pBackBuffer->Release();
}

void Overlay::CleanupRenderTarget() {
    if (m_mainRenderTargetView) { m_mainRenderTargetView->Release(); m_mainRenderTargetView = NULL; }
}

void Overlay::Cleanup() {
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupRenderTarget();
    if (m_pSwapChain) { m_pSwapChain->Release(); m_pSwapChain = NULL; }
    if (m_pd3dDeviceContext) { m_pd3dDeviceContext->Release(); m_pd3dDeviceContext = NULL; }
    if (m_pd3dDevice) { m_pd3dDevice->Release(); m_pd3dDevice = NULL; }
    if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = NULL; }
    UnregisterClass(_T("AI_Aimbot_Overlay"), GetModuleHandle(NULL));
}

void Overlay::Update(const std::vector<Detection>& detections,
                     const std::optional<std::pair<float, float>>& trackedTarget,
                     bool aimingActive,
                     KalmanTracker::TrackingState trackingState,
                     float fps,
                     const std::vector<TrackedTarget>& trackedTargets) {
    m_currentDetections = detections;
    m_trackedTargets = trackedTargets;
    m_trackedTarget = trackedTarget;
    m_aimingActive = aimingActive;
    m_trackingState = trackingState;
    m_fps = fps;
}

void Overlay::DrawESP() {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    const float cx = m_width / 2.0f;
    const float cy = m_height / 2.0f;
    
    // Draw Center Marker (Crosshair)
    if (Config.show_fov) {
        const float len = 12.0f;
        ImU32 crossColor = m_aimingActive ? IM_COL32(255, 50, 50, 200) : IM_COL32(255, 255, 255, 150);
        draw_list->AddLine(ImVec2(cx - len, cy), ImVec2(cx + len, cy), crossColor, 2.0f);
        draw_list->AddLine(ImVec2(cx, cy - len), ImVec2(cx, cy + len), crossColor, 2.0f);
        
        // Outer circle when aiming
        if (m_aimingActive) {
            draw_list->AddCircle(ImVec2(cx, cy), 20.0f, IM_COL32(255, 50, 50, 100), 32, 2.0f);
        }
    }

    // Draw Detection Range Box (centered square)
    if (Config.show_detect_range) {
        const float s = (float)std::max(16, Config.detect_range_px);
        const float half = s / 2.0f;
        const float x1 = std::max(0.0f, cx - half);
        const float y1 = std::max(0.0f, cy - half);
        const float x2 = std::min((float)m_width, cx + half);
        const float y2 = std::min((float)m_height, cy + half);
        draw_list->AddRect(ImVec2(x1, y1), ImVec2(x2, y2), IM_COL32(0, 180, 255, 160), 0.0f, 0, 2.0f);
    }

    // Find closest target for highlighting
    int closestIdx = -1;
    float minDistSq = FLT_MAX;
    for (size_t i = 0; i < m_currentDetections.size(); ++i) {
        const auto& det = m_currentDetections[i];
        if (det.confidence < Config.conf_thres) continue;
        cv::Point2f aimPt = det.getAimPoint(Config.aim_offset_y);
        float dx = aimPt.x - cx;
        float dy = aimPt.y - cy;
        float distSq = dx * dx + dy * dy;
        if (distSq < minDistSq) {
            minDistSq = distSq;
            closestIdx = static_cast<int>(i);
        }
    }

    // Draw Detections
    for (size_t i = 0; i < m_currentDetections.size(); ++i) {
        const auto& det = m_currentDetections[i];
        if (det.confidence < Config.conf_thres) continue;

        float x = static_cast<float>(det.box.x);
        float y = static_cast<float>(det.box.y);
        float w = static_cast<float>(det.box.width);
        float h = static_cast<float>(det.box.height);
        
        // Check if this is the closest target
        bool isClosest = (static_cast<int>(i) == closestIdx);
        
        // Color by class: di/enemy is yellow, wo/friendly is gray.
        ImU32 boxColor = ToImU32(overlayDetectionBoxColor(det.class_id));
        float thickness = overlayDetectionBoxThickness(isClosest);

        // Draw Box
        if (Config.show_box) {
            draw_list->AddRect(ImVec2(x, y), ImVec2(x+w, y+h), boxColor, 2.0f, 0, thickness);
            
            // Draw confidence label
            std::string label = std::to_string((int)(det.confidence * 100)) + "%";
            draw_list->AddText(ImVec2(x, y - 18), boxColor, label.c_str());
            
            // Aim point marker
            cv::Point2f aimPt = det.getAimPoint(Config.aim_offset_y);
            draw_list->AddCircleFilled(
                ImVec2(aimPt.x, aimPt.y),
                overlayDetectionAimPointRadius(isClosest),
                boxColor);
        }

        // Draw Line to target (only for closest)
        if (Config.show_line && isClosest) {
            cv::Point2f aimPt = det.getAimPoint(Config.aim_offset_y);
            draw_list->AddLine(ImVec2(cx, cy), ImVec2(aimPt.x, aimPt.y), IM_COL32(255, 255, 0, 180), 2.0f);
        }
    }

    // Draw stable tracker IDs.
    if (Config.show_tracking_info) {
        for (const auto& track : m_trackedTargets) {
            const auto& det = track.detection;
            if (det.box.width <= 1 || det.box.height <= 1) continue;

            const float x = static_cast<float>(det.box.x);
            const float y = static_cast<float>(det.box.y);
            const float w = static_cast<float>(det.box.width);
            const float h = static_cast<float>(det.box.height);
            const ImU32 color = track.lost
                ? IM_COL32(0, 255, 255, 170)
                : IM_COL32(0, 255, 255, 255);

            if (track.active) {
                const OverlayRgbaColor trackClassColor = overlayDetectionBoxColor(det.class_id);
                draw_list->AddRect(
                    ImVec2(x, y),
                    ImVec2(x + w, y + h),
                    ToImU32(track.lost ? WithAlpha(trackClassColor, 180) : trackClassColor),
                    2.0f,
                    0,
                    3.0f);
                draw_list->AddCircle(
                    ImVec2(track.aimPoint.x, track.aimPoint.y),
                    10.0f,
                    IM_COL32(0, 255, 255, 255),
                    16,
                    2.0f);
            }

            std::string label = "ID " + std::to_string(track.trackId);
            if (track.active) {
                label += " active";
            }
            if (track.lowConfidenceUpdate) {
                label += " low";
            } else if (track.lost) {
                label += " lost";
            }

            draw_list->AddText(ImVec2(x, std::max(0.0f, y - 36.0f)), color, label.c_str());
        }
    }

    // Draw current tracked aim point (cyan marker)
    if (m_trackedTarget && Config.show_tracking_info) {
        float tx = m_trackedTarget->first;
        float ty = m_trackedTarget->second;
        
        // Tracking line
        draw_list->AddLine(ImVec2(cx, cy), ImVec2(tx, ty), IM_COL32(0, 255, 255, 200), 2.0f);
        
        // Tracking point marker
        if (m_trackingState == KalmanTracker::TrackingState::PREDICTING) {
            // Predicting state: hollow circle
            draw_list->AddCircle(ImVec2(tx, ty), 12.0f, IM_COL32(0, 255, 255, 255), 16, 2.0f);
            draw_list->AddText(ImVec2(tx + 15, ty - 8), IM_COL32(0, 255, 255, 255), "PRED");
        } else if (m_trackingState == KalmanTracker::TrackingState::TRACKING) {
            // Tracking state: filled circle
            draw_list->AddCircleFilled(ImVec2(tx, ty), 8.0f, IM_COL32(0, 255, 255, 255));
        }
    }

    // Draw status info
    if (Config.show_tracking_info) {
        // Top-left status info
        float infoY = 10.0f;
        
        // Aiming status
        const char* aimStatus = m_aimingActive ? "AIMING" : "STANDBY";
        ImU32 aimColor = m_aimingActive ? IM_COL32(255, 50, 50, 255) : IM_COL32(0, 255, 0, 255);
        draw_list->AddText(ImVec2(10, infoY), aimColor, aimStatus);
        infoY += 20;
        
        // Tracking status
        const char* trackStatus = "LOST";
        ImU32 trackColor = IM_COL32(128, 128, 128, 255);
        switch (m_trackingState) {
            case KalmanTracker::TrackingState::TRACKING:
                trackStatus = "Track: TRACKING";
                trackColor = IM_COL32(0, 255, 0, 255);
                break;
            case KalmanTracker::TrackingState::PREDICTING:
                trackStatus = "Track: PREDICTING";
                trackColor = IM_COL32(0, 255, 255, 255);
                break;
            case KalmanTracker::TrackingState::LOST:
                trackStatus = "Track: LOST";
                trackColor = IM_COL32(128, 128, 128, 255);
                break;
        }
        draw_list->AddText(ImVec2(10, infoY), trackColor, trackStatus);
        infoY += 20;
        
        // Target count
        std::string targetCount = "Targets: " + std::to_string(m_currentDetections.size());
        draw_list->AddText(ImVec2(10, infoY), IM_COL32(255, 255, 255, 255), targetCount.c_str());
        infoY += 20;
        
        // FPS
        if (Config.show_fps) {
            char fpsText[32];
            snprintf(fpsText, sizeof(fpsText), "FPS: %.1f", m_fps);
            draw_list->AddText(ImVec2(10, infoY), IM_COL32(0, 255, 255, 255), fpsText);
        }
    }
}

void Overlay::Render() {
    // Start Frame
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    // Draw ESP
    DrawESP();

    // Rendering
    ImGui::Render();
    const float clear_color_with_alpha[4] = { 0.0f, 0.0f, 0.0f, 0.0f }; // Transparent!
    m_pd3dDeviceContext->OMSetRenderTargets(1, &m_mainRenderTargetView, NULL);
    m_pd3dDeviceContext->ClearRenderTargetView(m_mainRenderTargetView, clear_color_with_alpha);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    m_pSwapChain->Present(Config.vsync_enabled ? 1 : 0, 0);
}

// Win32 Message Handler
LRESULT CALLBACK Overlay::WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, uMsg, wParam, lParam))
        return true;

    Overlay* pThis = (Overlay*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    if (uMsg == WM_NCCREATE) {
        CREATESTRUCT* pCreate = (CREATESTRUCT*)lParam;
        pThis = (Overlay*)pCreate->lpCreateParams;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)pThis);
    }

    switch (uMsg) {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}
