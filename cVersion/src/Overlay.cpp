#include "Overlay.h"
#include "Config.h"
#include "ConfigIO.h"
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

void Overlay::DrawMenu() {
    ImGui::SetNextWindowSize(ImVec2(420, 650), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("AI Aimbot Settings [P to Hide]", NULL, ImGuiWindowFlags_NoCollapse)) {
        
        // ============ Config Save/Load ============
        if (ImGui::Button("Save Config", ImVec2(120, 0))) {
            if (ConfigIO::Save()) {
                m_configStatus = "Config saved!";
                m_configStatusTime = std::chrono::steady_clock::now();
            } else {
                m_configStatus = "Save failed!";
                m_configStatusTime = std::chrono::steady_clock::now();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Load Config", ImVec2(120, 0))) {
            if (ConfigIO::Load()) {
                m_configStatus = "Config loaded!";
                m_configStatusTime = std::chrono::steady_clock::now();
            } else {
                m_configStatus = "Load failed!";
                m_configStatusTime = std::chrono::steady_clock::now();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset All", ImVec2(100, 0))) {
            Config = GlobalConfig();  // Reset to defaults
            m_configStatus = "Reset to defaults!";
            m_configStatusTime = std::chrono::steady_clock::now();
        }
        
        // Show status message for 2 seconds
        if (!m_configStatus.empty()) {
            auto elapsed = std::chrono::duration<float>(
                std::chrono::steady_clock::now() - m_configStatusTime).count();
            if (elapsed < 2.0f) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.5f, 1.0f), "%s", m_configStatus.c_str());
            } else {
                m_configStatus.clear();
            }
        }
        
        ImGui::Separator();
        
        // ============ Performance Info ============
        if (ImGui::CollapsingHeader("Performance", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("FPS: %.1f", m_fps);
            ImGui::Text("Frame Time: %.2f ms", m_fps > 0 ? 1000.0f / m_fps : 0.0f);
            ImGui::Text("Detections: %d", (int)m_currentDetections.size());
            
            // Tracking state
            const char* stateStr = "LOST";
            ImVec4 stateColor = ImVec4(0.5f, 0.5f, 0.5f, 1.0f);
            switch (m_trackingState) {
                case KalmanTracker::TrackingState::TRACKING:
                    stateStr = "TRACKING";
                    stateColor = ImVec4(0.0f, 1.0f, 0.0f, 1.0f);
                    break;
                case KalmanTracker::TrackingState::PREDICTING:
                    stateStr = "PREDICTING";
                    stateColor = ImVec4(1.0f, 1.0f, 0.0f, 1.0f);
                    break;
                case KalmanTracker::TrackingState::LOST:
                    stateStr = "LOST";
                    stateColor = ImVec4(0.5f, 0.5f, 0.5f, 1.0f);
                    break;
            }
            ImGui::TextColored(stateColor, "Tracking: %s", stateStr);
            ImGui::TextColored(m_aimingActive ? ImVec4(1.0f, 0.0f, 0.0f, 1.0f) : ImVec4(0.0f, 1.0f, 0.0f, 1.0f),
                             "Aiming: %s", m_aimingActive ? "ACTIVE" : "STANDBY");
        }
        
        ImGui::Separator();
        
        // ============ Aimbot Settings ============
        if (ImGui::CollapsingHeader("Aimbot Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Enable Aimbot [O]", &Config.aimbot_enabled);
            ImGui::Checkbox("Require Foreground Window", &Config.require_foreground);
            
            ImGui::Separator();
            ImGui::Text("Aim Point Offset (0=Top, 0.5=Center, 1=Bottom)");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Aim Offset Y", &Config.aim_offset_y, 0.05f, 0.1f, "%.3f");
            
            ImGui::Separator();
            ImGui::Text("Target Selection Mode:");
            const char* modes[] = { "Closest to Crosshair", "Highest Confidence", "Largest Box" };
            ImGui::Combo("##TargetMode", &Config.target_selection_mode, modes, IM_ARRAYSIZE(modes));
            
            ImGui::Separator();
            ImGui::Text("Hotkey: ");
            ImGui::SameLine();
            const char* hotkeyNames[] = { "Mouse5", "Mouse4", "Right Click", "Left Click" };
            int hotkeyIdx = 0;
            if (Config.aimbot_hotkey == 0x06) hotkeyIdx = 0;
            else if (Config.aimbot_hotkey == 0x05) hotkeyIdx = 1;
            else if (Config.aimbot_hotkey == 0x02) hotkeyIdx = 2;
            else if (Config.aimbot_hotkey == 0x01) hotkeyIdx = 3;
            if (ImGui::Combo("##Hotkey", &hotkeyIdx, hotkeyNames, IM_ARRAYSIZE(hotkeyNames))) {
                int hotkeys[] = { 0x06, 0x05, 0x02, 0x01 };
                Config.aimbot_hotkey = hotkeys[hotkeyIdx];
            }
        }
        
        ImGui::Separator();
        
        // ============ PID Parameters ============
        if (ImGui::CollapsingHeader("PID Controller", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("Controls aiming responsiveness and smoothness");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Kp (Proportional)", &Config.pid_kp, 0.1f, 0.5f, "%.3f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Ki (Integral)", &Config.pid_ki, 0.01f, 0.1f, "%.4f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Kd (Derivative)", &Config.pid_kd, 0.01f, 0.1f, "%.4f");
            
            ImGui::Separator();
            ImGui::Text("Limits (Anti-windup)");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Max Integral", &Config.pid_max_integral, 10.0f, 50.0f, "%.1f");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Prevents integral term from growing too large");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Max Output", &Config.pid_max_output, 10.0f, 50.0f, "%.1f");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Maximum mouse movement per frame (pixels)");
            
            if (ImGui::Button("Reset PID to Default")) {
                Config.pid_kp = 1.75f;
                Config.pid_ki = 0.1f;
                Config.pid_kd = 0.0f;
                Config.pid_max_integral = 100.0f;
                Config.pid_max_output = 150.0f;
            }
        }
        
        ImGui::Separator();
        
        // ============ Kalman Filter Parameters ============
        if (ImGui::CollapsingHeader("Kalman Filter")) {
            ImGui::Text("Controls target tracking and prediction");
            
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Process Noise Q", &Config.kalman_process_noise, 0.01f, 0.1f, "%.4f");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Sensitivity: Higher = more responsive, lower = smoother");
            
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Measurement Noise R", &Config.kalman_measurement_noise, 0.1f, 1.0f, "%.3f");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Smoothness: Higher = smoother, lower = more responsive");
            
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Max Lost Time (s)", &Config.kalman_max_lost_time, 0.01f, 0.1f, "%.3f");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("How long to predict after losing target");
            
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Reset Threshold (px)", &Config.kalman_reset_threshold, 10.0f, 50.0f, "%.1f");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Distance threshold for detecting target switch");
            
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Max Speed (px/s)", &Config.kalman_max_speed, 100.0f, 500.0f, "%.1f");
            
            if (ImGui::Button("Reset Kalman to Default")) {
                Config.kalman_max_lost_time = 0.25f;
                Config.kalman_reset_threshold = 150.0f;
                Config.kalman_max_speed = 2000.0f;
                Config.kalman_process_noise = 0.05f;
                Config.kalman_measurement_noise = 1.0f;
            }
        }

        ImGui::Separator();

        // ============ Control Stability ============
        if (ImGui::CollapsingHeader("Control Stability", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* filterModes[] = { "Off", "One Euro", "Kalman" };
            int aimFilterMode = NormalizeAimFilterMode(Config.aim_filter_mode);
            if (ImGui::Combo("Aim Filter", &aimFilterMode, filterModes, IM_ARRAYSIZE(filterModes))) {
                Config.aim_filter_mode = NormalizeAimFilterMode(aimFilterMode);
                Config.one_euro_enabled = (Config.aim_filter_mode == AIM_FILTER_ONE_EURO);
                Config.robust_tracking_enabled = true;
            }
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Low Conf Update", &Config.tracker_low_conf_thres, 0.01f, 0.05f, "%.3f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Match Distance", &Config.tracker_match_distance, 5.0f, 20.0f, "%.1f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Lost Hold (s)", &Config.tracker_max_lost_time, 0.01f, 0.05f, "%.3f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Active Bonus", &Config.tracker_active_bonus, 0.05f, 0.10f, "%.3f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Switch Margin", &Config.tracker_switch_margin, 0.02f, 0.05f, "%.3f");
            ImGui::Checkbox("Strict Lock While Aiming", &Config.tracker_strict_lock);
            ImGui::Checkbox("Require Release To Reacquire", &Config.tracker_require_release_to_reacquire);

            ImGui::Separator();
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Min Cutoff", &Config.one_euro_min_cutoff, 0.1f, 0.5f, "%.3f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Beta", &Config.one_euro_beta, 0.01f, 0.05f, "%.4f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("D Cutoff", &Config.one_euro_d_cutoff, 0.1f, 0.5f, "%.3f");

            ImGui::Separator();
            ImGui::Checkbox("Bezier Motion", &Config.bezier_enabled);
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Bezier Duration (ms)", &Config.bezier_duration_ms, 1.0f, 5.0f, "%.1f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Curve Strength", &Config.bezier_curve_strength, 0.05f, 0.10f, "%.3f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Replan Threshold", &Config.bezier_replan_threshold, 1.0f, 5.0f, "%.1f");
            ImGui::Checkbox("Debug Control Output", &Config.debug_control_output);
        }
        
        ImGui::Separator();
        
        // ============ Detection Settings ============
        if (ImGui::CollapsingHeader("Detection Settings")) {
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("Confidence Threshold", &Config.conf_thres, 0.05f, 0.1f, "%.3f");
            ImGui::SetNextItemWidth(120);
            ImGui::InputFloat("IoU Threshold (NMS)", &Config.iou_thres, 0.05f, 0.1f, "%.3f");
            ImGui::Checkbox("Class-Agnostic NMS", &Config.agnostic_nms);
            
            ImGui::Separator();
            ImGui::Text("Class Filter (-1 = All classes)");
            ImGui::SetNextItemWidth(120);
            ImGui::InputInt("Target Class", &Config.target_class_filter);
        }
        
        ImGui::Separator();
        
        // ============ Visual Settings ============
        if (ImGui::CollapsingHeader("Visual Settings")) {
            ImGui::Checkbox("Show Detection Box", &Config.show_box);
            ImGui::Checkbox("Show Line to Target", &Config.show_line);
            ImGui::Checkbox("Show Center Marker", &Config.show_fov);
            ImGui::Checkbox("Show Detection Range", &Config.show_detect_range);
            ImGui::Checkbox("Show Tracking Info", &Config.show_tracking_info);
            
            if (Config.show_detect_range) {
                ImGui::SetNextItemWidth(120);
                ImGui::InputInt("Range Size (px)", &Config.detect_range_px, 64, 128);
            }
        }
        
        ImGui::End();
    }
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
        
        // Color settings
        ImU32 boxColor = isClosest ? IM_COL32(255, 50, 50, 255) : IM_COL32(0, 255, 0, 255);
        float thickness = isClosest ? 3.0f : 2.0f;

        // Draw Box
        if (Config.show_box) {
            draw_list->AddRect(ImVec2(x, y), ImVec2(x+w, y+h), boxColor, 2.0f, 0, thickness);
            
            // Draw confidence label
            std::string label = std::to_string((int)(det.confidence * 100)) + "%";
            draw_list->AddText(ImVec2(x, y - 18), boxColor, label.c_str());
            
            // Aim point marker
            cv::Point2f aimPt = det.getAimPoint(Config.aim_offset_y);
            draw_list->AddCircleFilled(ImVec2(aimPt.x, aimPt.y), isClosest ? 5.0f : 3.0f, boxColor);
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
                draw_list->AddRect(
                    ImVec2(x, y),
                    ImVec2(x + w, y + h),
                    track.lost ? IM_COL32(0, 180, 255, 180) : IM_COL32(0, 255, 255, 255),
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
