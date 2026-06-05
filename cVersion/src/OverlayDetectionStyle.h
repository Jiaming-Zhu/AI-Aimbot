#pragma once

#include <cstdint>

struct OverlayRgbaColor {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
    std::uint8_t a;
};

inline bool operator==(OverlayRgbaColor lhs, OverlayRgbaColor rhs) {
    return lhs.r == rhs.r
        && lhs.g == rhs.g
        && lhs.b == rhs.b
        && lhs.a == rhs.a;
}

inline bool operator!=(OverlayRgbaColor lhs, OverlayRgbaColor rhs) {
    return !(lhs == rhs);
}

inline constexpr int kOverlayEnemyClassId = 0;    // di
inline constexpr int kOverlayFriendlyClassId = 1; // wo

inline constexpr OverlayRgbaColor kOverlayEnemyColor{255, 255, 0, 255};
inline constexpr OverlayRgbaColor kOverlayFriendlyColor{128, 128, 128, 255};
inline constexpr OverlayRgbaColor kOverlayUnknownColor{0, 255, 0, 255};

inline OverlayRgbaColor overlayDetectionBoxColor(int classId) {
    if (classId == kOverlayEnemyClassId) {
        return kOverlayEnemyColor;
    }

    if (classId == kOverlayFriendlyClassId) {
        return kOverlayFriendlyColor;
    }

    return kOverlayUnknownColor;
}

inline float overlayDetectionBoxThickness(bool closestTarget) {
    return closestTarget ? 3.0f : 2.0f;
}

inline float overlayDetectionAimPointRadius(bool closestTarget) {
    return closestTarget ? 5.0f : 3.0f;
}
