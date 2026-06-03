#include <iostream>
#include <chrono>
#include <thread>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include "ScreenGrabber.h"
#include "Detector.h"
#include "InputController.h"
#include "Overlay.h"
#include "Config.h"
#include <opencv2/opencv.hpp>

// Helper to set window input pass-through
void SetInputPassThrough(HWND hwnd, bool enabled) {
    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    if (enabled) {
        style |= WS_EX_TRANSPARENT;
        style |= WS_EX_LAYERED; // Ensure layered
    } else {
        style &= ~WS_EX_TRANSPARENT;
    }
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, style);
}

int main() {
    std::cout << "Starting C++ AI Aimbot (ImGui Version)..." << std::endl;

    // 1. Init Screen Capture
    ScreenGrabber grabber;
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    
    if (!grabber.Initialize(screenW, screenH)) {
        std::cerr << "Failed to init grabber." << std::endl;
        return -1;
    }

    // 2. Init Detector
    std::string modelPath = "../../models/yolo11s.engine";
    if (GetFileAttributesA(modelPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        modelPath = "models/yolo11s.engine";
    }
    
    Detector detector(modelPath);
    if (!detector.Initialize()) {
        std::cerr << "Failed to init detector." << std::endl;
        return -1;
    }

    // 3. Init Overlay (DirectX 11 + ImGui)
    Overlay overlay;
    if (!overlay.Initialize(screenW, screenH)) {
        std::cerr << "Failed to init overlay." << std::endl;
        return -1;
    }

    // Initially show menu and block input pass-through so user can click
    bool isMenuVisible = true;
    SetInputPassThrough(overlay.GetHwnd(), false); // false = Not Transparent (Clickable)

    std::cout << "Initialization Complete." << std::endl;
    std::cout << "  [INSERT] : Toggle Menu" << std::endl;
    std::cout << "  [SIDE 1] : Aim" << std::endl;
    std::cout << "  [END]    : Exit" << std::endl;

    int centerX = screenW / 2;
    int centerY = screenH / 2;

    while (true) {
        // Window Message Loop
        MSG msg;
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT) return 0;
        }

        if (GetAsyncKeyState(VK_END)) break;

        // Toggle Menu
        static bool lastInsert = false;
        bool curInsert = GetAsyncKeyState(Config.toggle_menu_key) & 0x8000;
        if (curInsert && !lastInsert) {
            isMenuVisible = !isMenuVisible;
            SetInputPassThrough(overlay.GetHwnd(), !isMenuVisible);
            
            // Bring to front if menu is open
            if (isMenuVisible) {
                SetForegroundWindow(overlay.GetHwnd());
            }
        }
        lastInsert = curInsert;

        // Capture & Detect
        if (grabber.Capture()) {
            auto detections = detector.Detect(grabber.GetCudaFramePtr(), grabber.GetWidth(), grabber.GetHeight());
            
            // Update Overlay Data
            overlay.Update(detections);
            
            // Aim Logic
            bool isAiming = Config.aim_enabled && (InputController::IsKeyDown(Config.aim_key));
            
            if (isAiming && !detections.empty()) {
                float minDist = 99999.0f;
                Detection* bestTarget = nullptr;

                for (auto& det : detections) {
                    if (det.confidence < Config.conf_thres) continue;

                    float xCenter = det.box.x + det.box.width / 2.0f;
                    float yCenter = det.box.y + det.box.height / 2.0f; // Body center
                    float dist = std::sqrt(pow(xCenter - centerX, 2) + pow(yCenter - centerY, 2));
                    
                    if (dist < minDist && dist < Config.fov) {
                        minDist = dist;
                        bestTarget = &det;
                    }
                }

                if (bestTarget) {
                    float currentX = bestTarget->box.x + bestTarget->box.width / 2.0f;
                    float currentY = bestTarget->box.y + bestTarget->box.height * 0.2f; // Head offset
                    
                    float deltaX = (currentX - centerX) * Config.smooth;
                    float deltaY = (currentY - centerY) * Config.smooth;
                    
                    InputController::MoveMouse((int)deltaX, (int)deltaY);
                }
            }
        }

        // Render Overlay (ImGui Frame)
        overlay.Render();
        
        // Sleep slightly to yield if VSync is off, but Present(1,0) handles it
        // std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    return 0;
}