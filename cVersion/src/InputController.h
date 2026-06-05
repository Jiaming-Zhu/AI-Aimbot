#pragma once

#include <windows.h>
#include <cmath>

/**
 * Input Controller
 * Handles mouse movement and key detection
 */
class InputController {
public:
    /**
     * Move mouse relatively
     * @param dx X direction movement
     * @param dy Y direction movement
     */
    static void moveMouse(float dx, float dy) {
        int idx = static_cast<int>(std::round(dx));
        int idy = static_cast<int>(std::round(dy));
        moveMousePixels(idx, idy);
    }

    static void moveMousePixels(int dx, int dy) {
        if (dx != 0 || dy != 0) {
            mouse_event(MOUSEEVENTF_MOVE, dx, dy, 0, 0);
        }
    }

    static void setLeftButton(bool down) {
        mouse_event(down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    }

    /**
     * Move mouse with speed limit
     * @param dx X direction movement
     * @param dy Y direction movement
     * @param maxMove Maximum single move distance
     */
    static void moveMouseClamped(float dx, float dy, float maxMove) {
        float distance = std::sqrt(dx * dx + dy * dy);
        
        if (distance > maxMove && distance > 0.0f) {
            float scale = maxMove / distance;
            dx *= scale;
            dy *= scale;
        }
        
        moveMouse(dx, dy);
    }

    /**
     * Check if a key is pressed
     * @param vkCode Virtual key code
     * @return Whether the key is pressed
     */
    static bool isKeyPressed(int vkCode) {
        return (GetAsyncKeyState(vkCode) & 0x8000) != 0;
    }

    /**
     * Check if Mouse5 (Forward button) is pressed
     * VK_XBUTTON2 = 0x06
     */
    static bool isMouse5Pressed() {
        return isKeyPressed(0x06);
    }

    /**
     * Check if Mouse4 (Back button) is pressed
     * VK_XBUTTON1 = 0x05
     */
    static bool isMouse4Pressed() {
        return isKeyPressed(0x05);
    }

    /**
     * Check if left mouse button is pressed
     */
    static bool isLeftMousePressed() {
        return isKeyPressed(VK_LBUTTON);
    }

    /**
     * Check if right mouse button is pressed
     */
    static bool isRightMousePressed() {
        return isKeyPressed(VK_RBUTTON);
    }

    /**
     * Check if the specified window is foreground
     * @param hwnd Window handle
     * @return Whether it is foreground
     */
    static bool isWindowForeground(HWND hwnd) {
        return GetForegroundWindow() == hwnd;
    }

    /**
     * Get foreground window handle
     */
    static HWND getForegroundWindowHandle() {
        return GetForegroundWindow();
    }

    /**
     * Get current mouse screen position
     */
    static POINT getMousePosition() {
        POINT pt;
        GetCursorPos(&pt);
        return pt;
    }

    /**
     * Set mouse absolute position
     * @param x Screen X coordinate
     * @param y Screen Y coordinate
     */
    static void setMousePosition(int x, int y) {
        SetCursorPos(x, y);
    }
};
